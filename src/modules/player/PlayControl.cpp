/*
 * CPlayControl: starts and stops the players, and runs the player commands of playerExecCommand (player.inc).
 */

#include <cstdio>
#include <cstring>
#include <cmath>
#include <fcntl.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <linux/rtc.h>
#include "modules/player/PlayControl.h"

/* The commands of playerExecCommand (player.inc). */
enum {
	PLAYER_RESUME = 0,
	PLAYER_PLAY = 1,
	PLAYER_STOP = 2,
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
	PLAYER_HDD_GET_TRACK = 107,
	PLAYER_HDD_GET_TIME = 108,
	PLAYER_HDD_GET_STATE = 109,
	PLAYER_HDD_GET_PERCENT = 110,
	PLAYER_SET_REPEAT_MODE = 111,
	PLAYER_SET_PLAY_MODE = 112,
	PLAYER_SET_FAVORITE = 113,
	PLAYER_SET_DIN_THRU = 115,
	PLAYER_CD_READ_TOC = 116,
	PLAYER_GET_AREA_STATE = 117,
	PLAYER_MAKE_AREA = 118,
	PLAYER_GET_PREFS = 120,
	PLAYER_SET_PREFS = 121,
	PLAYER_RESET = 122,
	PLAYER_GET_WAVE = 126,
	PLAYER_CD_GET_TOC_TIME = 127,
	PLAYER_GET_INIT = 128,
	PLAYER_SET_DISPLAY_MODE = 129,
	PLAYER_GET_DISPLAY_MODE = 130,
	PLAYER_HOLD_COMPRESSION = 131,
	PLAYER_PD_GET_BUSY = 133,
	PLAYER_GET_UNIT_STATE = 134
};

/* The units of the player. */
enum {
	PLAYER_UNIT_CD = 0,
	PLAYER_UNIT_HDD = 1
};

/* The answers of PLAYER_RIP_START. */
enum {
	RIP_START_OK,
	RIP_START_NO_SPACE,
	RIP_START_NO_AREA,
};

/* The part that InitInstance could not start. */
enum {
	INIT_ERR_SOUND = -1,
	INIT_ERR_DRIVE = -2,
	INIT_ERR_CD_PLAYER = -3,
	INIT_ERR_HDD_PLAYER = -4,
	INIT_ERR_OPENMG = -6,
};

#define PREFS_FILE "/opt1/MusicCh/.pref"

/* The key file of the OpenMG library, and its copy on the hard disk. */
#define KEY_FILE "/opt0/bn/openmg/ocm/LG_init.ocm"
#define KEY_FILE_COPY "/opt1/MusicCh/openmg/ocm/LG_init.ocm"

/* The space to rip a sector of the CD: its PCM and its compressed copy. */
#define RIP_SECTOR_SIZE (CD_FRAMESIZE_RAW + CD_FRAMESIZE_RAW / PCM_PER_COMPRESSED + 1)

/* The percent of PLAYER_PD_GET_PROGRESS when all is transferred, until the device has ended. */
#define TRANSFERRED_PERCENT 90

/* An int argument of a command, which goes by address. */
#define ARG(n) (*(int *)argv[n])

static int resetDone = 0; /* PLAYER_RESET has run */

/* Sets the scheduling policy of the calling thread: SCHED_RR at priority 1, or SCHED_OTHER. */
static void ThreadPriority(int policy)
{
	struct sched_param param;

	param.sched_priority = policy == SCHED_RR ? 1 : 0;
	pthread_setschedparam(pthread_self(), policy, &param);
}

/*
 * Copies the packed string src of a script, up to a space or its end, to dst of size bytes. The first character of a
 * packed cell is in its high byte.
 */
static void UnpackPath(char *dst, const char *src, int size)
{
	char c;
	int i;

	for (i = 0; i < size - 1; i++) {
		c = src[i / 4 * 4 + 3 - i % 4];
		if (c == '\0' || c == ' ')
			break;
		dst[i] = c;
	}
	dst[i] = '\0';
}

/* Copies the key file of the OpenMG library to the hard disk if it is newer than the copy. Returns 0, or -1. */
static int CopyKeyFile()
{
	struct stat src, dst;
	char buf[512];
	FILE *in, *out;
	int n;

	mkdir("/opt1/MusicCh", 0755);
	mkdir("/opt1/MusicCh/openmg", 0755);
	mkdir("/opt1/MusicCh/openmg/ocm", 0755);
	if (stat(KEY_FILE, &src) == 0 && stat(KEY_FILE_COPY, &dst) == 0 && src.st_ctime <= dst.st_ctime)
		return 0;
	in = fopen(KEY_FILE, "rb");
	if (in == NULL)
		return -1;
	out = fopen(KEY_FILE_COPY, "wb");
	if (out == NULL) {
		fclose(in);
		return -1;
	}
	while ((n = fread(buf, 1, sizeof(buf), in)) > 0)
		fwrite(buf, 1, n, out);
	fclose(in);
	fclose(out);
	return 0;
}

/* Whether /opt2 has room to rip the CD. */
static bool HasRoomToRip()
{
	struct statfs fs;

	statfs("/opt2", &fs);
	return fs.f_bfree >= stats.lead_out * RIP_SECTOR_SIZE / fs.f_bsize;
}

/* The length of the track index of the TOC, or past the last track the end of the disc. */
static void GetTocTime(int index, int *min, int *sec, int *frame)
{
	int frames = 0;

	if (index >= 0 && index < stats.track_count)
		frames = PosToFrames(&stats.toc[index].time);
	else if (stats.lead_out > 0)
		frames = stats.lead_out - CD_MSF_OFFSET;
	*min = frames / CD_FRAMES / CD_SECS;
	*sec = frames / CD_FRAMES % CD_SECS;
	*frame = frames % CD_FRAMES;
}

/* The percent played of the track of the CD player. */
static int GetCdPercent()
{
	int i = btoi(stats.pos.track) - 1;

	if (i < 0 || i >= stats.track_count || stats.toc[i].length == 0)
		return 0;
	return PosToFrames(&stats.pos) * 100 / (int)stats.toc[i].length;
}

/* The percent played of the track of the hard disk player. */
static int GetHddPercent()
{
	int size;

	if (gHdpCommon.toc == NULL || gHdpCommon.playIndex >= (int)gHdpCommon.tocNum)
		return 0;
	size = gHdpCommon.toc[gHdpCommon.playIndex].size;
	return size > 0 ? gHdpCommon.position * 100 / size : 0;
}

/*
 * The percent done of the job on the portable device, and in fraction the hundredths of a percent: -1 when the
 * transfer has gone past its end.
 */
static void GetProgress(int *percent, int *fraction)
{
	float done;

	if (gHdpCommon.jobTotal <= 0) {
		*percent = 0;
		return;
	}
	if (gHdpCommon.jobDone < gHdpCommon.jobTotal) {
		done = (float)gHdpCommon.jobDone * TRANSFERRED_PERCENT / gHdpCommon.jobTotal;
		*percent = (int)done;
		*fraction = (int)((done - *percent) * 100.0f);
	} else {
		*percent = gHdpCommon.result <= 0 ? 100 : TRANSFERRED_PERCENT;
		*fraction = gHdpCommon.jobDone > gHdpCommon.jobTotal ? -1 : 0;
	}
	if (gHdpCommon.jobStep == HDP_STEP_COMPRESS)
		*percent /= 2;
	else if (gHdpCommon.jobStep == HDP_STEP_CHECKOUT)
		*percent = 50 + *percent / 2;
}

/* Lets the compression thread go on. */
static void ResumeCompression()
{
	pthread_mutex_lock(&hdpCompMutex);
	stCompStatus.request = HDP_COMP_RUN;
	pthread_cond_signal(&hdpCompCond);
	pthread_mutex_unlock(&hdpCompMutex);
}

/* Holds the compression thread, and waits for it to leave the track it is compressing. */
static void HoldCompression()
{
	for (;;) {
		pthread_mutex_lock(&hdpCompMutex);
		stCompStatus.request = HDP_COMP_HOLD;
		pthread_cond_signal(&hdpCompCond);
		pthread_mutex_unlock(&hdpCompMutex);
		if (!stCompStatus.busy)
			break;
		usleep(10000);
	}
}

CPlayControl::CPlayControl()
{
	m_cdvdstatFd = m_dspFd = -1;
}

CPlayControl::~CPlayControl()
{}

/* Starts the level meters, the CD player and the hard disk player. Returns 0, or INIT_ERR_*. */
int CPlayControl::StartPlayers()
{
	int error;

	if (dspInit(m_dspFd) != 0)
		return INIT_ERR_SOUND;
	m_cdvdstatFd = open("/dev/ps2cdvdstat", O_RDONLY);
	if (m_cdvdstatFd < 0) {
		dspExit();
		return INIT_ERR_DRIVE;
	}
	error = INIT_ERR_CD_PLAYER;
	if (cdpStartThread(m_cdvdstatFd) == 0) {
		error = CopyKeyFile() != 0 ? INIT_ERR_OPENMG : 0;
		sync();
		if (error == 0 && hdpStartThread() != 0)
			error = INIT_ERR_HDD_PLAYER;
		if (error == 0)
			return 0;
		cdpEndThread();
	}
	close(m_cdvdstatFd);
	dspExit();
	return error;
}

/* Starts the players and reads the preferences. Returns 0, or INIT_ERR_*. */
int CPlayControl::InitInstance(int dspFd)
{
	int error;

	m_dspFd = dspFd;
	ThreadPriority(SCHED_RR);
	error = StartPlayers();
	ThreadPriority(SCHED_OTHER);
	if (error == 0)
		LoadPrefs();
	return error;
}

int CPlayControl::ExitInstance()
{
	hdpEndThread();
	cdpEndThread();
	close(m_cdvdstatFd);
	dspExit();
	return 0;
}

/*
 * Runs the player command *argv[0] with the arguments argv[1..argc-1], each the address of a cell. Before PLAYER_RESET
 * only a few commands run. Returns 0, or 1 when the command did not run.
 */
int CPlayControl::ExecCommand(int argc, void **argv)
{
	int command;

	command = ARG(0);
	if (gHdpCommon.omgState == HDP_OMG_CLOSED && command != PLAYER_RESET && command != PLAYER_CD_READ_TOC
	    && command != PLAYER_GET_PREFS && command != PLAYER_GET_INIT && command != PLAYER_SET_DIN_THRU)
		return 1;
	if (argc <= 0)
		return 0;
	hdpWakePlayThread();
	cdpWakePlayThread();

	switch (command) {
	case PLAYER_RESUME:
		UnitCommand(ARG(1), CDP_CMD_RESUME, 0);
		break;
	case PLAYER_PLAY:
		UnitCommand(ARG(1), CDP_CMD_PLAY, ARG(2));
		break;
	case PLAYER_STOP:
		UnitCommand(ARG(1), CDP_CMD_STOP, 0);
		break;
	case PLAYER_PAUSE:
		UnitCommand(ARG(1), CDP_CMD_PAUSE, 0);
		break;
	case PLAYER_FORWARD:
		UnitCommand(ARG(1), CDP_CMD_FORWARD, 0);
		break;
	case PLAYER_REWIND:
		UnitCommand(ARG(1), CDP_CMD_REWIND, 0);
		break;
	case PLAYER_GET_AREA_STATE:
		ARG(1) = gHdpCommon.area;
		break;
	case PLAYER_MAKE_AREA:
		while (gHdpCommon.area == HDP_AREA_UNKNOWN)
			usleep(10000);
		if (gHdpCommon.area == HDP_AREA_MISSING) {
			gHdpCommon.result = HDP_RESULT_RUNNING;
			JukeboxCommand(HDP_CMD_MAKE_AREA, 0);
		}
		break;
	case PLAYER_RIP_START:
		ARG(1) = StartRipping();
		return ARG(1) != RIP_START_OK;
	case PLAYER_RIP_CANCEL:
		CdRippingCancel();
		break;
	case PLAYER_RIP_GET_STATE:
		CdRippingGetStat((int *)argv[1], (int *)argv[2], (int *)argv[3]);
		break;
	case PLAYER_PD_CHECKOUT:
		gHdpCommon.result = HDP_RESULT_DONE;
		gHdpCommon.jobTotal = 0;
		gHdpCommon.jobDone = 0;
		gHdpCommon.jobStatus = HDP_JOB_NONE;
		JukeboxCommand(HDP_CMD_CHECKOUT, ARG(2));
		break;
	case PLAYER_PD_CHECKIN:
		gHdpCommon.result = HDP_RESULT_RUNNING;
		gHdpCommon.pdBusy = ARG(2) == 0 ? ARG(3) : HDP_PD_FREE;
		if (gHdpCommon.pdBusy != HDP_PD_GIVE_UP)
			JukeboxCommand(HDP_CMD_CHECKIN, ARG(2));
		break;
	case PLAYER_CANCEL:
		gHdpCommon.jobStatus = HDP_JOB_CANCEL;
		break;
	case PLAYER_PD_GET_PROGRESS:
		GetProgress(&ARG(1), &ARG(2));
		break;
	case PLAYER_PD_GET_TRACKS:
		gHdpCommon.jobStatus = HDP_JOB_QUEUED;
		gHdpCommon.pdTracks = PDGetTracks(1);
		ARG(1) = gHdpCommon.pdTracks;
		break;
	case PLAYER_SET_QUALITY:
		gHdpCommon.quality = ARG(1);
		SavePrefs();
		break;
	case PLAYER_SET_PREFS:
		SetPrefs(ARG(1), ARG(2), ARG(3));
		SavePrefs();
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
		gHdpCommon.jobStatus = HDP_JOB_QUEUED;
		JukeboxCommand(HDP_CMD_PD_READ, ARG(1));
		break;
	case PLAYER_PD_GET_INFO:
		ARG(1) = gHdpCommon.pdTracks;
		ARG(2) = gHdpCommon.pdInfo & HDP_PD_INFO_TYPE;
		ARG(3) = (gHdpCommon.pdInfo & HDP_PD_INFO_PROTECTED) != 0;
		break;
	case PLAYER_PD_GET_BUSY:
		ARG(1) = gHdpCommon.pdBusy;
		break;
	case PLAYER_READ_TRACK_INFO:
		gHdpCommon.jobStatus = HDP_JOB_QUEUED;
		JukeboxCommand(HDP_CMD_TRACK_INFO, ARG(2));
		break;
	case PLAYER_GET_TRACK_INFO:
		if (gHdpCommon.result == HDP_RESULT_DONE) {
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
		ARG(1) = gHdpCommon.result;
		break;
	case PLAYER_GET_STATUS:
		ARG(1) = gHdpCommon.jobStatus;
		break;
	case PLAYER_SET_ALBUM_PATH:
		if (*(char *)argv[1] != '\0') {
			UnpackPath(gHdpCommon.url, (char *)argv[1], sizeof(gHdpCommon.url));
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
		ARG(2) = GetMeter(ARG(1), dsp.peakL);
		ARG(3) = GetMeter(ARG(1), dsp.peakR);
		break;
	case PLAYER_CD_GET_TOC:
		ARG(1) = stats.track_count;
		ARG(2) = stats.audio_count;
		break;
	case PLAYER_CD_GET_TRACK:
		ARG(1) = btoi(stats.pos.track);
		break;
	case PLAYER_CD_GET_TIME:
		ARG(1) = stats.pos.min;
		ARG(2) = stats.pos.sec;
		ARG(3) = stats.pos.frame;
		break;
	case PLAYER_CD_GET_STATE:
		ARG(1) = stats.thread_state;
		ARG(2) = stats.search;
		break;
	case PLAYER_CD_GET_PERCENT:
		ARG(1) = GetCdPercent();
		break;
	case PLAYER_CD_GET_TOC_TIME:
		GetTocTime(ARG(1), &ARG(2), &ARG(3), &ARG(4));
		break;
	case PLAYER_HDD_GET_TRACK:
		ARG(1) = gHdpCommon.playIndex + 1;
		break;
	case PLAYER_HDD_GET_TIME:
		ARG(1) = gHdpCommon.time.min;
		ARG(2) = gHdpCommon.time.sec;
		ARG(3) = gHdpCommon.time.frame;
		break;
	case PLAYER_HDD_GET_STATE:
		ARG(1) = gHdpCommon.threadState;
		ARG(2) = gHdpCommon.search;
		break;
	case PLAYER_HDD_GET_PERCENT:
		ARG(1) = GetHddPercent();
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
		if (!resetDone) {
			JukeboxCommand(HDP_CMD_CHECK_AREA, 0);
			resetDone = 1;
		}
		break;
	case PLAYER_GET_WAVE:
		memcpy(argv[1], dsp.waveL, DSP_WAVE_WIDTH);
		memcpy(argv[2], dsp.waveR, DSP_WAVE_WIDTH);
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
		if (ARG(1) == 0)
			ResumeCompression();
		else if (ARG(1) == -1)
			HoldCompression();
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

/* Sends a command that both players have, CDP_CMD_* and HDP_CMD_* with the same value, to the player of the unit. */
void CPlayControl::UnitCommand(int unit, int command, int arg)
{
	if (unit == PLAYER_UNIT_CD)
		CdpCommand(command, arg);
	else if (unit == PLAYER_UNIT_HDD)
		JukeboxCommand(command, arg);
}

/* Starts ripping the CD to the hard disk. Returns RIP_START_*. */
int CPlayControl::StartRipping()
{
	struct rtc_time tm;
	char path[1024];

	if (gHdpCommon.area == HDP_AREA_MISSING)
		return RIP_START_NO_AREA;
	if (!HasRoomToRip()) {
		dbDeleteContents();
		if (!HasRoomToRip())
			return RIP_START_NO_SPACE;
	}
	ReadRtc(&tm);
	sprintf(path, "%s/%s/%04d%02d%02d%02d%02d%02d", CONTENTS_DIR, stats.discid, tm.tm_year + 1900, tm.tm_mon + 1,
	    tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
	CdpCommand(CDP_CMD_STOP, 0);
	hdpSetPlayCommand(HDP_CMD_STOP, 0);
	CdRippingStart(path);
	return RIP_START_OK;
}

void CPlayControl::SetPrefs(int quality, int repeat, int shuffle)
{
	gHdpCommon.quality = quality;
	m_repeat = repeat;
	m_shuffle = shuffle;
	gHdpCommon.playMode = shuffle ? HDP_PLAY_SHUFFLE : HDP_PLAY_IN_ORDER;
}

/* Reads the preferences from PREFS_FILE, or creates it. */
void CPlayControl::LoadPrefs()
{
	int pref[3] = { 0, 0, 0 };
	FILE *fp = fopen(PREFS_FILE, "rb");

	if (fp != NULL) {
		fread(pref, sizeof(int), 3, fp);
		fclose(fp);
	}
	SetPrefs(pref[0], pref[1], pref[2]);
	if (fp == NULL)
		SavePrefs();
}

/* Writes the preferences to PREFS_FILE. */
void CPlayControl::SavePrefs()
{
	int pref[3];
	FILE *fp = fopen(PREFS_FILE, "wb");

	if (fp == NULL)
		return;
	pref[0] = gHdpCommon.quality;
	pref[1] = m_repeat;
	pref[2] = m_shuffle;
	fwrite(pref, sizeof(int), 3, fp);
	fclose(fp);
}

/* Sends a command to the CD player, stopping the hard disk player first. */
int CPlayControl::CdpCommand(int command, int arg)
{
	hdpSetPlayCommand(HDP_CMD_STOP, 0);
	return cdpSetPlayCommand(command, arg);
}

/* Sends a command to the hard disk player, stopping the CD player first. */
int CPlayControl::JukeboxCommand(int command, int arg)
{
	cdpSetPlayCommand(CDP_CMD_STOP, 0);
	return hdpSetPlayCommand(command, arg);
}

/* The scale of the decibel meter: in each range, up to max dB, the meter moves by one every step dB, to top at max. */
static const struct {
	float max;
	float step;
	int top;
} meterScale[] = {
	{ -60.0f, 3.0f, 10 },
	{ -40.0f, 2.0f, 20 },
	{ -30.0f, 1.0f, 30 },
	{ -20.0f, 1.0f, 40 },
	{ -12.0f, 0.8f, 50 },
	{ -8.0f, 0.4f, 60 },
	{ -6.0f, 0.2f, 70 },
	{ -4.0f, 0.2f, 80 },
	{ -2.0f, 0.2f, 90 },
	{ 0.0f, 1.0f, 100 },
};

/*
 * Converts the peak of a channel into the position of a meter, 0 to 100: with mode 0 on a decibel scale, with mode 1
 * linear.
 */
int CPlayControl::GetMeter(int mode, int peak)
{
	const float full = 32767.0f; /* the highest sample */
	float db;
	int i = 0;

	if (peak <= 0)
		return 0;
	if (mode == 1)
		return (int)(peak * 100.0f / full);
	if (mode != 0)
		return 0;
	db = log10f(peak / full) * 20.0f;
	while (db > meterScale[i].max && meterScale[i].max < 0.0f)
		i++;
	return (int)((db - meterScale[i].max) / meterScale[i].step) + meterScale[i].top;
}
