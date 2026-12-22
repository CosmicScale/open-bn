/*
 * CPlayControl: starts and stops the players, and runs the player commands of playerExecCommand (player.inc).
 */

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <fcntl.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <sys/vfs.h>
#include <linux/rtc.h>
#include "lib/ccc.h"
#include "modules/player/PlayControl.h"

/* The commands of playerExecCommand (player.inc). */
enum {
	PLAYER_RESUME = 0,
	PLAYER_PLAY = 1,
	PLAYER_STOP = 2,
	PLAYER_PREV = 3,
	PLAYER_NEXT = 4,
	PLAYER_PAUSE = 5,
	PLAYER_FORWARD = 6,
	PLAYER_REWIND = 7,
	PLAYER_RIP_START = 10,
	PLAYER_RIP_CANCEL = 11,
	PLAYER_RIP_GET_STATE = 12,
	PLAYER_PD_CHECKOUT = 20,
	PLAYER_PD_CHECKIN = 21,
	PLAYER_CANCEL = 22,
	PLAYER_PD_GET_PROGRESS = 23,
	PLAYER_PD_GET_TRACKS = 24,
	PLAYER_SET_QUALITY = 25,
	PLAYER_GET_QUALITY = 26,
	PLAYER_PD_CHECK = 27,
	PLAYER_PD_GET_INFO = 28,
	PLAYER_READ_TRACK_INFO = 29,
	PLAYER_GET_TRACK_INFO = 30,
	PLAYER_PD_GET_RESULT = 31,
	PLAYER_GET_STATUS = 32,
	PLAYER_SET_ALBUM_PATH = 33,
	PLAYER_HDD_DELETE = 34,
	PLAYER_PD_DELETE = 35,
	PLAYER_PD_DELETE_ALL = 36,
	PLAYER_GET_LEVEL = 100,
	PLAYER_CD_GET_TOC = 101,
	PLAYER_CD_GET_TRACK = 102,
	PLAYER_CD_GET_TIME = 103,
	PLAYER_CD_GET_STATE = 104,
	PLAYER_CD_GET_PERCENT = 105,
	PLAYER_HDD_GET_LAST = 106,
	PLAYER_HDD_GET_TRACK = 107,
	PLAYER_HDD_GET_TIME = 108,
	PLAYER_HDD_GET_STATE = 109,
	PLAYER_HDD_GET_PERCENT = 110,
	PLAYER_SET_REPEAT_MODE = 111,
	PLAYER_SET_PLAY_MODE = 112,
	PLAYER_SET_FAVORITE = 113,
	PLAYER_CD_GET_TOC_TIME_114 = 114,
	PLAYER_SET_DIN_THRU = 115,
	PLAYER_CD_READ_TOC = 116,
	PLAYER_GET_AREA_STATE = 117,
	PLAYER_MAKE_AREA = 118,
	PLAYER_PD_END = 119,
	PLAYER_GET_PREFS = 120,
	PLAYER_SET_PREFS = 121,
	PLAYER_RESET = 122,
	PLAYER_HDD_GET_PLAY_TIME = 123,
	PLAYER_CONVERT_NAME = 124,
	PLAYER_RIP_START_ALL = 125,
	PLAYER_GET_WAVE = 126,
	PLAYER_CD_GET_TOC_TIME = 127,
	PLAYER_GET_INIT = 128,
	PLAYER_SET_DISPLAY_MODE = 129,
	PLAYER_GET_DISPLAY_MODE = 130,
	PLAYER_HOLD_COMPRESSION = 131,
	PLAYER_SET_PREFS_NOSAVE = 132,
	PLAYER_PD_GET_BUSY = 133,
	PLAYER_GET_UNIT_STATE = 134
};

/* The units of the player. */
enum {
	PLAYER_UNIT_CD = 0,
	PLAYER_UNIT_HDD = 1
};

/* An int argument of a command, which goes by address. */
#define ARG(n) (*(int *)argv[n])

#define BCD2DEC(x) (((x) >> 4) * 10 + ((x) & 0x0f))

static int bfreearea_ok_flag = 0;
static int forcebreakflag = 0;
static int callinit = 0; /* PLAYER_RESET has run */
static int prevtime[4] = { -1, -1, -1, -1 };

/* Sets the scheduling policy of the calling thread: SCHED_RR at priority 1, or SCHED_OTHER. */
static void ThreadPriority(int policy)
{
	struct sched_param param;

	if (policy == SCHED_RR)
		param.sched_priority = 1;
	else
		param.sched_priority = 0;
	pthread_setschedparam(pthread_self(), policy, &param);
}

/* Copies a 32-bit word with its bytes reversed. */
static void wordswap(unsigned int *dst, unsigned int *src)
{
	union {
		unsigned int word;
		unsigned char byte[4];
	} u;
	unsigned char c;

	u.word = *src;
	c = u.byte[0];
	u.byte[0] = u.byte[3];
	u.byte[3] = c;
	c = u.byte[2];
	u.byte[2] = u.byte[1];
	u.byte[1] = c;
	*dst = u.word;
}

CPlayControl::CPlayControl()
{
	m_cdvdstatFd = m_dspFd = -1;
}

CPlayControl::~CPlayControl()
{}

/*
 * Starts the level meters, the CD player and the hard disk player, copies the OpenMG key file to the hard disk if it is
 * newer, and reads the preferences. Returns 0, or below 0 for the part that failed.
 */
int CPlayControl::InitInstance(int dspFd)
{
	struct stat dst;
	struct stat src;
	char buf[512];
	FILE *in, *out;
	FILE *fp;
	int n;

	m_dspFd = dspFd;
	ThreadPriority(SCHED_RR);
	if (dspInit(m_dspFd, 128, 128) != 0)
		return -1;
	m_cdvdstatFd = open("/dev/ps2cdvdstat", O_RDONLY);
	if (m_cdvdstatFd < 0) {
		dspExit();
		return -2;
	}
	stats.open = 1;
	if (cdpStartThread(m_cdvdstatFd, 0) != 0) {
		close(m_cdvdstatFd);
		return -3;
	}
	forcebreakflag = 1;
	mkdir("/opt1/MusicCh", 0755);
	mkdir("/opt1/MusicCh/openmg", 0755);
	mkdir("/opt1/MusicCh/openmg/ocm", 0755);
	stat("/opt0/bn/openmg/ocm/LG_init.ocm", &src);
	if (stat("/opt1/MusicCh/openmg/ocm/LG_init.ocm", &dst) != 0 || src.st_ctime > dst.st_ctime) {
		in = fopen("/opt0/bn/openmg/ocm/LG_init.ocm", "rb");
		out = fopen("/opt1/MusicCh/openmg/ocm/LG_init.ocm", "wb");
		if (in == NULL || out == NULL) {
			cdpEndThread();
			close(m_cdvdstatFd);
			dspExit();
			return -6;
		}
		do {
			n = fread(buf, 1, sizeof(buf), in);
			fwrite(buf, 1, n, out);
		} while (n == sizeof(buf));
		fclose(in);
		fclose(out);
	}
	sync();
	if (hdpStartThread(0) != 0) {
		cdpEndThread();
		close(m_cdvdstatFd);
		dspExit();
		return -4;
	}
	ThreadPriority(SCHED_OTHER);
	fp = fopen("/opt1/MusicCh/.pref", "rb");
	if (fp != NULL) {
		fread(buf, 4, 3, fp);
		gHdpCommon.quality = ((int *)buf)[0];
		m_repeat = ((int *)buf)[1];
		m_shuffle = ((int *)buf)[2];
		fclose(fp);
	} else {
		gHdpCommon.quality = ((int *)buf)[0] = 0;
		m_repeat = ((int *)buf)[1] = 0;
		m_shuffle = ((int *)buf)[2] = 0;
		fp = fopen("/opt1/MusicCh/.pref", "wb");
		fwrite(buf, 4, 3, fp);
		fclose(fp);
	}
	gHdpCommon.playMode = m_shuffle ? 4 : 0;
	m_ripAll = 0;
	return 0;
}

int CPlayControl::ExitInstance()
{
	hdpEndThread();
	cdpEndThread();
	close(m_cdvdstatFd);
	dspExit();
	return 0;
}

int CPlayControl::MainLoop()
{
	return 0;
}

int CPlayControl::GetCdvdstatFd()
{
	return m_cdvdstatFd;
}

int CPlayControl::GetDspFd()
{
	return m_dspFd;
}

/*
 * Runs the player command *argv[0] with the arguments argv[1..argc-1], each the address of a cell. Before PLAYER_RESET
 * only a few commands run. Returns 0, or 1 when the command did not run.
 */
int CPlayControl::ExecCommand(int argc, void **argv)
{
	char path[1024];
	int pref[3];
	struct statfs fs;
	struct rtc_time tm;
	char utf8[1025];
	char sjis[1025];
	int command;
	int fd;
	float f;
	int percent, progress;
	FILE *fp;
	unsigned int *to, *from;
	int i;
	char *p;
	int track;
	int length, frames;
	int lba, min, sec, frame;
	int diff;
	int len;
	unsigned int *dst, *src;
	int j;
	int ret;
	static int total;
	static int time[4];
	static int times;
	static int prevtimes;
	static int keep = 0;

	command = ARG(0);
	if (gHdpCommon.omgState == 0 && command != PLAYER_RESET && command != PLAYER_CD_READ_TOC
	    && command != PLAYER_GET_PREFS && command != PLAYER_GET_INIT && command != PLAYER_SET_DIN_THRU)
		return 1;
	if (argc <= 0)
		return 0;
	hdpStatusCondWait();
	cdpStatusCondWait();

	switch (ARG(0)) {
	case PLAYER_RESUME:
		switch (ARG(1)) {
		case PLAYER_UNIT_CD:
			CdpCommand(CDP_CMD_RESUME, 0);
			break;
		case PLAYER_UNIT_HDD:
			JukeboxCommand(HDP_CMD_RESUME, 0);
			break;
		}
		break;
	case PLAYER_PLAY:
		switch (ARG(1)) {
		case PLAYER_UNIT_CD:
			CdpCommand(CDP_CMD_PLAY, ARG(2));
			break;
		case PLAYER_UNIT_HDD:
			JukeboxCommand(HDP_CMD_PLAY, ARG(2));
			break;
		}
		break;
	case PLAYER_STOP:
		switch (ARG(1)) {
		case PLAYER_UNIT_CD:
			CdpCommand(CDP_CMD_STOP, 0);
			break;
		case PLAYER_UNIT_HDD:
			JukeboxCommand(HDP_CMD_STOP, 0);
			break;
		}
		prevtime[0] = prevtime[1] = prevtime[2] = prevtime[3] = -1;
		break;
	case PLAYER_PREV:
		switch (ARG(1)) {
		case PLAYER_UNIT_CD:
			CdpCommand(CDP_CMD_PREV, 0);
			break;
		case PLAYER_UNIT_HDD:
			JukeboxCommand(HDP_CMD_PREV, 0);
			break;
		}
		break;
	case PLAYER_NEXT:
		switch (ARG(1)) {
		case PLAYER_UNIT_CD:
			CdpCommand(CDP_CMD_NEXT, 0);
			break;
		case PLAYER_UNIT_HDD:
			JukeboxCommand(HDP_CMD_NEXT, 0);
			break;
		}
		break;
	case PLAYER_PAUSE:
		switch (ARG(1)) {
		case PLAYER_UNIT_CD:
			CdpCommand(CDP_CMD_PAUSE, 0);
			break;
		case PLAYER_UNIT_HDD:
			JukeboxCommand(HDP_CMD_PAUSE, 0);
			break;
		}
		prevtime[1] = prevtime[2] = prevtime[3] = -1;
		break;
	case PLAYER_FORWARD:
		switch (ARG(1)) {
		case PLAYER_UNIT_CD:
			CdpCommand(CDP_CMD_FORWARD, 0);
			break;
		case PLAYER_UNIT_HDD:
			JukeboxCommand(HDP_CMD_FORWARD, 0);
			break;
		}
		break;
	case PLAYER_REWIND:
		switch (ARG(1)) {
		case PLAYER_UNIT_CD:
			CdpCommand(CDP_CMD_REWIND, 0);
			break;
		case PLAYER_UNIT_HDD:
			JukeboxCommand(HDP_CMD_REWIND, 0);
			break;
		}
		break;
	case PLAYER_GET_AREA_STATE:
		ARG(1) = gHdpCommon.area;
		break;
	case PLAYER_MAKE_AREA:
		while (gHdpCommon.area == 2)
			usleep(10000);
		if (gHdpCommon.area == 1) {
			gHdpCommon.result = 1;
			JukeboxCommand(HDP_CMD_MAKE_AREA, 0);
		}
		break;
	case PLAYER_RIP_START_ALL:
		gHdpCommon.result = 0;
		gHdpCommon.pdTotal = 0;
		gHdpCommon.pdDone = 0;
		m_ripAll = 1;
		/* fall through */
	case PLAYER_RIP_START:
		if (gHdpCommon.area == 1) {
			ARG(1) = 2;
			return 1;
		}
		statfs("/opt2", &fs);
		gHdpCommon.freeBlocks = fs.f_bfree;
		if (fs.f_bfree < stats.lead_out * 2588 / fs.f_bsize) {
			dbDeleteContents();
			statfs("/opt2", &fs);
			gHdpCommon.freeBlocks = fs.f_bfree;
			if (fs.f_bfree < stats.lead_out * 2588 / fs.f_bsize) {
				ARG(1) = 1;
				return 1;
			}
		}
		ARG(1) = 0;
		sprintf(path, "%s/%s", "/opt2/MusicCh/contents", stats.discid);
		mkdir(path, 0755);
		bzero(&tm, sizeof(tm));
		fd = open("/dev/rtc", O_RDONLY);
		if (fd > 0)
			ioctl(fd, RTC_RD_TIME, &tm);
		sprintf(path, "%s/%s/%04d%02d%02d%02d%02d%02d", "/opt2/MusicCh/contents", stats.discid,
		    tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
		close(fd);
		mkdir(path, 0755);
		RippingStart(0, path);
		m_ripAll = 0;
		break;
	case PLAYER_RIP_CANCEL:
		RippingCancel();
		m_ripAll = 0;
		break;
	case PLAYER_RIP_GET_STATE:
		RippingGetStat((int *)argv[1], (int *)argv[2], (int *)argv[3]);
		break;
	case PLAYER_PD_END:
		gHdpCommon.result = 0;
		JukeboxCommand(HDP_CMD_CHECKOUT_TEST, 0);
		break;
	case PLAYER_PD_CHECKOUT:
		gHdpCommon.result = 0;
		gHdpCommon.pdTotal = 0;
		gHdpCommon.pdDone = 0;
		gHdpCommon.pdStatus = 0;
		bfreearea_ok_flag = 0;
		JukeboxCommand(HDP_CMD_CHECKOUT, ARG(2));
		break;
	case PLAYER_PD_CHECKIN:
		gHdpCommon.result = 1;
		gHdpCommon.pdTrack = ARG(2) == 0 ? ARG(3) : 0;
		if (gHdpCommon.pdTrack != -1)
			JukeboxCommand(HDP_CMD_CHECKIN, ARG(2));
		break;
	case PLAYER_CANCEL:
		gHdpCommon.pdStatus = 1;
		break;
	case PLAYER_PD_GET_PROGRESS:
		if (gHdpCommon.pdTotal <= 0) {
			ARG(1) = 0;
			break;
		}
		if (gHdpCommon.pdDone < gHdpCommon.pdTotal) {
			f = (float)gHdpCommon.pdDone * 90.0f / (float)gHdpCommon.pdTotal;
			percent = (int)f;
			progress = (int)((f - percent) * 100.0f);
		} else if (gHdpCommon.result <= 0) {
			percent = 100;
			progress = gHdpCommon.pdDone > gHdpCommon.pdTotal ? -1 : 0;
		} else if (gHdpCommon.pdDone > gHdpCommon.pdTotal) {
			percent = 90;
			progress = -1;
		} else {
			percent = 90;
			progress = 0;
		}
		ARG(2) = progress;
		if (gHdpCommon.pdStep == 2)
			ARG(1) = percent / 2;
		else if (gHdpCommon.pdStep == 3)
			ARG(1) = percent / 2 + 50;
		else
			ARG(1) = percent;
		break;
	case PLAYER_PD_GET_TRACKS:
		gHdpCommon.pdStatus = -1;
		gHdpCommon.pdTracks = PDGetTracks(1);
		ARG(1) = gHdpCommon.pdTracks;
		break;
	case PLAYER_SET_QUALITY:
		gHdpCommon.quality = ARG(1);
		fp = fopen("/opt1/MusicCh/.pref", "wb");
		if (fp != NULL) {
			pref[0] = gHdpCommon.quality;
			pref[1] = m_repeat;
			pref[2] = m_shuffle;
			fwrite(pref, 4, 3, fp);
			fclose(fp);
		}
		break;
	case PLAYER_SET_PREFS:
		gHdpCommon.quality = ARG(1);
		m_repeat = ARG(2);
		m_shuffle = ARG(3);
		fp = fopen("/opt1/MusicCh/.pref", "wb");
		if (fp != NULL) {
			pref[0] = gHdpCommon.quality;
			pref[1] = m_repeat;
			pref[2] = m_shuffle;
			gHdpCommon.playMode = m_shuffle ? 4 : 0;
			fwrite(pref, 4, 3, fp);
			fclose(fp);
		}
		break;
	case PLAYER_SET_PREFS_NOSAVE:
		gHdpCommon.quality = ARG(1);
		m_repeat = ARG(2);
		m_shuffle = ARG(3);
		gHdpCommon.playMode = m_shuffle ? 4 : 0;
		break;
	case PLAYER_GET_PREFS:
		ARG(1) = gHdpCommon.quality;
		ARG(2) = m_repeat;
		ARG(3) = m_shuffle;
		break;
	case PLAYER_GET_QUALITY:
		ARG(1) = gHdpCommon.quality;
		break;
	case PLAYER_PD_CHECK:
		gHdpCommon.pdStatus = -1;
		JukeboxCommand(HDP_CMD_PD_READ, ARG(1));
		break;
	case PLAYER_PD_GET_INFO:
		ARG(1) = gHdpCommon.pdTracks;
		ARG(2) = gHdpCommon.pdInfo & 0xff;
		ARG(3) = gHdpCommon.pdInfo >> 15 & 1;
		break;
	case PLAYER_PD_GET_BUSY:
		ARG(1) = gHdpCommon.pdTrack;
		break;
	case PLAYER_READ_TRACK_INFO:
		gHdpCommon.pdStatus = -1;
		JukeboxCommand(HDP_CMD_TRACK_INFO, ARG(2));
		break;
	case PLAYER_GET_TRACK_INFO:
		if (gHdpCommon.result == 0) {
			ARG(1) = gHdpCommon.rightStatus.checkout_remaining_times;
			ARG(2) = gHdpCommon.audioInfo.bitrate;
			ARG(3) = gHdpCommon.fileSize;
		} else {
			ARG(1) = -1;
			ARG(2) = -1;
			ARG(3) = 0;
		}
		break;
	case PLAYER_PD_GET_RESULT:
		if (bfreearea_ok_flag == 1)
			ARG(1) = -1;
		else
			ARG(1) = gHdpCommon.result;
		break;
	case PLAYER_GET_STATUS:
		ARG(1) = gHdpCommon.pdStatus;
		break;
	case PLAYER_SET_ALBUM_PATH:
		if (strlen((char *)argv[1]) != 0) {
			from = (unsigned int *)argv[1];
			to = (unsigned int *)gHdpCommon.url;
			bzero(gHdpCommon.url, sizeof(gHdpCommon.url));
			for (i = 0; i < (int)strlen((char *)argv[1]) / 4; i++, from++, to++)
				wordswap(to, from);
			if ((p = index(gHdpCommon.url, ' ')) != NULL)
				*p = '\0';
			gHdpCommon.favorite = 0;
			JukeboxCommand(HDP_CMD_READ_TOC, 0);
		}
		break;
	case PLAYER_HDD_DELETE:
		JukeboxCommand(HDP_CMD_DELETE, ARG(2));
		break;
	case PLAYER_PD_DELETE:
		JukeboxCommand(HDP_CMD_PD_DELETE, ARG(2));
		break;
	case PLAYER_PD_DELETE_ALL:
		JukeboxCommand(HDP_CMD_PD_DELETE_ALL, 0);
		break;
	case PLAYER_GET_LEVEL:
		GetLevelL(ARG(1), (int *)argv[2]);
		GetLevelR(ARG(1), (int *)argv[3]);
		break;
	case PLAYER_CD_GET_TOC:
		ARG(1) = stats.track_count;
		ARG(2) = stats.toc_first;
		break;
	case PLAYER_CD_GET_TRACK:
		if (stats.pos[0] == 0xff || dspGetDspWriteStartFlag() < 0) {
			ARG(1) = -1;
		} else {
			track = BCD2DEC(stats.pos[0]);
			ARG(1) = track;
		}
		break;
	case PLAYER_CD_GET_TIME:
		ARG(1) = stats.pos[1];
		ARG(2) = stats.pos[2];
		ARG(3) = stats.pos[3];
		break;
	case PLAYER_CD_GET_STATE:
		ARG(1) = stats.thread_state;
		ARG(2) = stats.search;
		break;
	case PLAYER_CD_GET_PERCENT:
		length = stats.toc[BCD2DEC(stats.pos[0]) - 1].length;
		frames = (BCD2DEC(stats.pos[1]) * CD_SECS + BCD2DEC(stats.pos[2])) * CD_FRAMES + BCD2DEC(stats.pos[3]);
		if (length > 0)
			ARG(1) = frames * 100 / length;
		else
			ARG(1) = 0;
		break;
	case PLAYER_CD_GET_TOC_TIME_114:
	case PLAYER_CD_GET_TOC_TIME:
		if (ARG(1) < stats.track_count) {
			ARG(2) = BCD2DEC(stats.toc[ARG(1)].rel[1]);
			ARG(3) = BCD2DEC(stats.toc[ARG(1)].rel[2]);
			ARG(4) = BCD2DEC(stats.toc[ARG(1)].rel[3]);
		} else if (stats.lead_out == 0) {
			ARG(2) = BCD2DEC(stats.toc[ARG(1)].pos[1]);
			ARG(3) = BCD2DEC(stats.toc[ARG(1)].pos[2]);
			ARG(4) = BCD2DEC(stats.toc[ARG(1)].pos[3]);
		} else {
			lba = stats.lead_out - CD_MSF_OFFSET;
			min = lba / (CD_SECS * CD_FRAMES);
			ARG(2) = min;
			sec = (lba - min * (CD_SECS * CD_FRAMES)) / CD_FRAMES;
			ARG(3) = sec;
			frame = lba - (min * CD_SECS + sec) * CD_FRAMES;
			ARG(4) = frame;
		}
		break;
	case PLAYER_HDD_GET_LAST:
		ARG(1) = gHdpCommon.tocNum;
		break;
	case PLAYER_HDD_GET_TRACK:
		if (dspGetDspWriteStartFlag() < 0)
			ARG(1) = -1;
		else
			ARG(1) = gHdpCommon.playIndex + 1;
		break;
	case PLAYER_HDD_GET_TIME:
		ARG(1) = gHdpCommon.time.min;
		ARG(2) = gHdpCommon.time.sec;
		ARG(3) = gHdpCommon.time.frame;
		break;
	case PLAYER_HDD_GET_PLAY_TIME:
		if (gHdpCommon.toc != NULL) {
			diff = dspPointerDifference(); /* in bytes of the buffer */
			diff /= CD_FRAMESIZE_RAW;
			time[1] = BCD2DEC(gHdpCommon.time.min);
			time[2] = BCD2DEC(gHdpCommon.time.sec);
			time[3] = BCD2DEC(gHdpCommon.time.frame);
			times = (time[1] * CD_SECS + time[2]) * CD_FRAMES + time[3];
			if ((times < CD_FRAMES && prevtime[0] < 0) || diff == 0) {
				if (prevtime[0] > 0 && prevtime[0] != gHdpCommon.playIndex + 1 && times > 0) {
					ARG(1) = prevtime[0] = gHdpCommon.playIndex;
				} else {
					ARG(1) = prevtime[0] = gHdpCommon.playIndex + 1;
					if (gHdpCommon.playIndex == gHdpCommon.tocNum && gHdpCommon.playMode == 4)
						times = prevtime[3];
					else
						total = gHdpCommon.toc[gHdpCommon.playIndex].size;
				}
				keep = 1;
				prevtime[3] = -1;
			} else if (times - diff < 0) {
				if (prevtime[0] > 0) {
					total = gHdpCommon.toc[gHdpCommon.playIndex - 1].size;
					ARG(1) = gHdpCommon.playIndex;
					times = times + total - diff;
				} else {
					ARG(1) = gHdpCommon.playIndex + 1;
					total = 0;
					times = 0;
				}
				prevtime[3] = -1;
				keep = 0;
			} else {
				if (gHdpCommon.playIndex == gHdpCommon.tocNum && gHdpCommon.playMode == 4) {
					prevtime[0] = gHdpCommon.playIndex + 1;
				} else if (keep && prevtime[0] != gHdpCommon.playIndex + 1) {
					total = gHdpCommon.toc[gHdpCommon.playIndex - 1].size;
					prevtime[0] = gHdpCommon.playIndex;
				} else {
					total = gHdpCommon.toc[gHdpCommon.playIndex].size;
					prevtime[0] = gHdpCommon.playIndex + 1;
				}
				ARG(1) = prevtime[0];
				keep = 1;
				times -= diff;
			}
			if (times < prevtime[3] && !keep)
				times = prevtime[3];
			else
				prevtime[3] = times;
			if (total > 0)
				ARG(5) = times * 100 / total;
			else
				ARG(5) = 0;
			if (ARG(5) > 100) {
				ARG(5) = 100;
				((int *)argv[1])--; /* NOTE: bug: moves the address of the track, not the track */
			}
			times /= CD_FRAMES;
			time[1] = times / CD_SECS;
			time[2] = times % CD_SECS;
			ARG(2) = itob(time[1]);
			ARG(3) = itob(time[2]);
			ARG(4) = gHdpCommon.time.frame;
		} else {
			ARG(1) = ARG(2) = ARG(3) = ARG(4) = ARG(5) = 0;
		}
		break;
	case PLAYER_HDD_GET_STATE:
		ARG(1) = gHdpCommon.threadState;
		ARG(2) = gHdpCommon.search;
		break;
	case PLAYER_HDD_GET_PERCENT:
		if (gHdpCommon.toc != NULL && (int)gHdpCommon.toc[gHdpCommon.playIndex].size > 0)
			ARG(1) = gHdpCommon.position * 100 / (int)gHdpCommon.toc[gHdpCommon.playIndex].size;
		else
			ARG(1) = 0;
		break;
	case PLAYER_SET_REPEAT_MODE:
		hdpSetRepeatMode(ARG(1));
		cdpSetRepeatMode(ARG(1));
		break;
	case PLAYER_SET_PLAY_MODE:
		hdpSetPlayMode(ARG(1));
		cdpSetPlayMode(ARG(1));
		break;
	case PLAYER_SET_FAVORITE:
		gHdpCommon.favorite = ARG(1);
		JukeboxCommand(HDP_CMD_READ_TOC, 0);
		break;
	case PLAYER_SET_DIN_THRU:
		dspSetDinThru(ARG(1));
		break;
	case PLAYER_CD_READ_TOC:
		stats.track_count = -1;
		stats.disc_type = -1;
		CdpCommand(CDP_CMD_READ_TOC, ARG(1));
		break;
	case PLAYER_RESET:
		if (!callinit) {
			JukeboxCommand(HDP_CMD_MOUNT_AREA, 0);
			callinit = 1;
		}
		break;
	case PLAYER_CONVERT_NAME:
		len = ARG(2);
		if (len > 1024)
			len = 1024;
		strcpy(utf8, (char *)argv[1]);
		bzero(sjis, sizeof(sjis));
		dst = (unsigned int *)sjis;
		src = (unsigned int *)utf8;
		for (j = 0; j < strlen(utf8) / 4; j++, src++, dst++)
			wordswap(dst, src);
		bzero(utf8, sizeof(utf8));
		strncpy(utf8, sjis, len);
		bzero(sjis, sizeof(sjis));
		ret = sceCccUTF8toSJIS((unsigned char *)sjis, 1024, (unsigned char *)utf8);
		ARG(4) = ret;
		strcat(sjis, "    ");
		dst = (unsigned int *)argv[3];
		src = (unsigned int *)sjis;
		for (j = 0; j < strlen(sjis) / 4; j++, src++, dst++)
			wordswap(dst, src);
		break;
	case PLAYER_GET_WAVE:
		memcpy(argv[1], dsp.waveL, 128);
		memcpy(argv[2], dsp.waveR, 128);
		break;
	case PLAYER_GET_INIT:
		ARG(1) = gHdpCommon.omgState;
		break;
	case PLAYER_SET_DISPLAY_MODE:
		dspSetDisplayMode(ARG(1));
		break;
	case PLAYER_GET_DISPLAY_MODE:
		ARG(1) = dspGetDisplayMode();
		break;
	case PLAYER_HOLD_COMPRESSION:
		if (ARG(1) == 0) {
			pthread_mutex_lock(&hdpCompMutex);
			stCompStatus.exit = 0;
			pthread_cond_signal(&hdpCompCond);
			pthread_mutex_unlock(&hdpCompMutex);
		} else if (ARG(1) == -1) {
			do {
				pthread_mutex_lock(&hdpCompMutex);
				if (stCompStatus.exit != -1)
					stCompStatus.exit = -1;
				pthread_cond_signal(&hdpCompCond);
				pthread_mutex_unlock(&hdpCompMutex);
			} while (stCompStatus.busy != 0);
		}
		ARG(1) = 1;
		break;
	case PLAYER_GET_UNIT_STATE:
		if (ARG(1) == PLAYER_UNIT_CD)
			ARG(2) = stats.thread_state;
		else if (ARG(1) == PLAYER_UNIT_HDD)
			ARG(2) = gHdpCommon.threadState;
		break;
	}
	return 0;
}

int CPlayControl::RippingStart(int mode, char *path)
{
	CdpCommand(CDP_CMD_STOP, 0);
	HdpCommand(HDP_CMD_STOP, 0);
	return CdRippingStart(mode, path, m_ripAll);
}

void CPlayControl::RippingGetStat(int *state, int *track, int *percent)
{
	int s, t, p;

	CdRippingGetStat(&s, &t, &p);
	*state = s;
	*track = t;
	*percent = p;
}

void CPlayControl::RippingCancel()
{
	CdRippingCancel();
}

/* Sends a command to the CD player, stopping the hard disk player first. */
int CPlayControl::CdpCommand(int command, int arg)
{
	hdpSetPlayCommand(HDP_CMD_STOP, 0);
	return cdpSetPlayCommand(command, arg);
}

int CPlayControl::HdpCommand(int command, int arg)
{
	return hdpSetPlayCommand(command, arg);
}

/* Sends a command to the hard disk player, stopping the CD player first. */
int CPlayControl::JukeboxCommand(int command, int arg)
{
	cdpSetPlayCommand(CDP_CMD_STOP, 0);
	return HdpCommand(command, arg);
}

CDP_STATS *CPlayControl::GetCdpCommAddr()
{
	return &stats;
}

CDRIP *CPlayControl::GetCdripCommAddr()
{
	return &cdrip;
}

HDP_COMMON *CPlayControl::GetHdpCommAddr()
{
	return &gHdpCommon;
}

void CPlayControl::GetLevelL(int mode, int *level)
{
	*level = 0;
	if (dsp.peakL > 0)
		*level = SetLevelMeter(mode, dsp.peakL);
}

void CPlayControl::GetLevelR(int mode, int *level)
{
	*level = 0;
	if (dsp.peakR > 0)
		*level = SetLevelMeter(mode, dsp.peakR);
}

/*
 * Converts a level of 0..32767 into the position of a meter, 0..100: mode 0 on a decibel scale of -60..0 dB, mode 1
 * linear.
 */
int CPlayControl::SetLevelMeter(int mode, int level)
{
	int meter = 0;
	float db;

	if (level > 0) {
		if (mode == 0) {
			db = log10f((float)level / 32767.0f) * 20.0f;
			if (db <= -60.0f)
				meter = (int)((db + 60.0f) / 3.0f) + 10;
			else if (db <= -40.0f)
				meter = (int)((db + 40.0f) * 0.5f) + 20;
			else if (db <= -30.0f)
				meter = (int)(db + 30.0f) + 30;
			else if (db <= -20.0f)
				meter = (int)(db + 20.0f) + 40;
			else if (db <= -12.0f)
				meter = (int)((db + 12.0f) / 0.8f) + 50;
			else if (db <= -8.0f)
				meter = (int)((db + 8.0f) / 0.4f) + 60;
			else if (db <= -6.0f)
				meter = (int)((db + 6.0f) / 0.2f) + 70;
			else if (db <= -4.0f)
				meter = (int)((db + 4.0f) / 0.2f) + 80;
			else if (db <= -2.0f)
				meter = (int)((db + 2.0f) / 0.2f) + 90;
			else
				meter = (int)db + 100;
		} else if (mode == 1) {
			meter = (int)(level * 100.0f / 32767.0f);
		}
	}
	return meter;
}
