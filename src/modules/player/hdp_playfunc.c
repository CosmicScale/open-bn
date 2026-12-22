/* The player thread's side of the HDD player: the track list from the jukebox database and the commands, from the
   front end or from the inner queue, where the player puts the ones it gives itself. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

#include "lib/ccc.h"
#include "cdp_common.h"
#include "hdp_common.h"
#include "dsp_write.h"
#include "libdatabase.h"
#include "omgFunc.h"
#include "tcore/tc_pd.h"

/* Where the system mounts the partition of the tracks. */
#define AREA_DIR "/opt2"

/* The bitrates PDGetTrackInfo gives, in kbps. */
#define BITRATE_ATRAC1_STEREO 292
#define BITRATE_LP2 105
#define BITRATE_LP4 66

/* The param of HDP_CMD_PD_READ. */
#define PD_READ_COUNT_ONLY 1 /* only the number of tracks and the type */
#define PD_READ_CANCELLABLE 2

/* The buffer of a title or an artist. */
#define NAME_LEN 512

/* The qualities of the compression, HDP_COMMON.quality. */
#define QUALITY_DEFAULT 1
#define QUALITY_MAX 2

/* Opens the OpenMG library if it is closed, closes it if it is open. */
static void ToggleOpenMG(void)
{
	if (gHdpCommon.omgState == HDP_OMG_BUSY || gHdpCommon.omgState == HDP_OMG_CLOSED) {
		gHdpCommon.omgState = HDP_OMG_BUSY;
		if (omgInit() != 0)
			gHdpCommon.omgState = HDP_OMG_CLOSED;
		else
			gHdpCommon.omgState = HDP_OMG_OPEN;
	} else {
		gHdpCommon.omgState = HDP_OMG_BUSY;
		omgExit();
		gHdpCommon.omgState = HDP_OMG_CLOSED;
	}
}

/* Reads the tracks of the folder (or of the favorites of a color) from the jukebox database: the play list and the
   table of contents. */
void hdpSetTocData(void)
{
	char value[16];
	char favorite[2048];
	char condition[2048];
	int count;
	int i;

	if (gHdpCommon.favorite != 0) {
		sprintf(favorite,
		    "scei_jukebox.url = scei_jukebox_favorite_color.url AND favorite = %d ORDER BY entrydate ASC",
		    gHdpCommon.favorite);
		count =
		    database_method("scei_jukebox,scei_jukebox_favorite_color", "SELECT", HDP_TRACK_COLUMNS, favorite);
	} else {
		if (strlen(gHdpCommon.url) == 0)
			return;
		sprintf(condition, "format != -1 and url like '%s%%' order by trackno asc", gHdpCommon.url);
		count = database_method("scei_jukebox", "SELECT", HDP_TRACK_COLUMNS, condition);
	}
	gHdpCommon.tocNum = count > 0 ? count : 0;
	if (count <= 0)
		return;
	free(gHdpCommon.playList);
	free(gHdpCommon.toc);
	gHdpCommon.playList = malloc((count + 1) * sizeof(int));
	gHdpCommon.toc = malloc(count * sizeof(HDP_TOC));
	if (gHdpCommon.playList == NULL || gHdpCommon.toc == NULL) {
		free(gHdpCommon.playList);
		free(gHdpCommon.toc);
		gHdpCommon.playList = NULL;
		gHdpCommon.toc = NULL;
		gHdpCommon.tocNum = 0;
		return;
	}
	for (i = 0; i < count; i++) {
		int track = i + 1;

		if (gHdpCommon.favorite == 0) {
			database_getvalue(value, sizeof(value), i, HDP_COL_TRACKNO);
			track = atoi(value);
		}
		gHdpCommon.playList[i] = track;
		gHdpCommon.toc[i].track = track;
		database_getvalue(value, sizeof(value), i, HDP_COL_DATASIZE);
		gHdpCommon.toc[i].size = atoi(value) / CD_FRAMESIZE_RAW;
	}
}

void hdpClearTime(void)
{
	gHdpCommon.time.min = 0;
	gHdpCommon.time.sec = 0;
	gHdpCommon.time.frame = 0;
}

/* Resets the state of play and the track list; the memory of the list is not freed. */
void hdpStatsInit(void)
{
	gHdpCommon.state = HDP_STATE_NONE;
	gHdpCommon.busy = 0;
	gHdpCommon.threadState = HDP_STATE_STOP;
	gHdpCommon.search = HDP_STATE_NONE;
	gHdpCommon.listMode = HDP_LIST_FOLDER;
	gHdpCommon.playMode = HDP_PLAY_IN_ORDER;
	gHdpCommon.playList = NULL;
	gHdpCommon.playIndex = 0;
	gHdpCommon.toc = NULL;
	gHdpCommon.tocNum = 0;
	hdpClearTime();
	gHdpCommon.fd = -1;
	gHdpCommon.quality = 0;
	gHdpCommon.jobStep = HDP_STEP_ONLY;
	gHdpCommon.jobStatus = HDP_JOB_NONE;
	gHdpCommon.compressing = 0;
	gHdpCommon.url[0] = '\0';
	gHdpCommon.favorite = 0;
	gHdpCommon.area = HDP_AREA_UNKNOWN;
	if (gHdpCommon.omgState == HDP_OMG_OPEN) {
		omgExit();
		gHdpCommon.omgState = HDP_OMG_CLOSED;
	}
}

/* Queues a player command that the player gives itself. */
void hdpQueueInnerCommand(int command, int param)
{
	PlayerQueuePut(&gHdpCommon.innerQueue, PLAYER_TYPE_PLAY, command, param);
}

/* Sets the play list: the folder in order, or shuffled. */
static void RunPlayModeCommand(int mode)
{
	if (gHdpCommon.threadState == HDP_STATE_PLAY)
		hdpQueueInnerCommand(HDP_CMD_STOP, 0);
	switch (mode) {
	case HDP_LIST_FOLDER:
		if (gHdpCommon.listMode != mode)
			hdpQueueInnerCommand(HDP_CMD_LIST_TOC, 0);
		break;
	case HDP_LIST_SHUFFLE:
		ShufflePlayList();
		break;
	}
	gHdpCommon.listMode = mode;
}

/*
 * Compresses the PCM file pcm to the OpenMG file mqt, .../trackNN.mqt, at the bitrate the folder was ripped for: it
 * writes dummyNN.mqt and then renames it. gHdpCommon.result is 0 during the compression, as the scripts read it to see
 * whether it goes on, and at its end 0, 2 when jobStatus has stopped it, or below 0.
 */
static void CompressTrack(const char *pcm, const char *mqt)
{
	/* the bitrate index of omgPcmToMqtBitrate for each quality */
	static const int rates[] = { 5, 4, 2 };
	char path[1024];
	int quality = gHdpCommon.quality;
	int vpu, fd;
	char *p;

	gHdpCommon.jobStep = HDP_STEP_COMPRESS;
	if ((vpu = open("/dev/ps2vpu0", O_RDWR)) < 0) {
		perror("/dev/ps2vpu0");
	} else {
		strcpy(path, pcm);
		strcpy(rindex(path, '/') + 1, "bitrate");
		if ((fd = open(path, O_RDONLY)) != -1) {
			read(fd, &quality, sizeof(quality));
			close(fd);
		}
		if (quality < 0 || quality > QUALITY_MAX)
			quality = QUALITY_DEFAULT;
		gHdpCommon.result = HDP_RESULT_DONE;
		strcpy(path, mqt);
		p = strstr(path, "track");
		if (p == NULL) {
			gHdpCommon.result = HDP_RESULT_FAILED;
		} else if (gHdpCommon.jobStatus == HDP_JOB_NONE) {
			memcpy(p, "dummy", strlen("dummy"));
			unlink(path);
			gHdpCommon.result = omgPcmToMqtBitrate((char *)pcm, path, rates[quality]);
		}
		close(vpu);
		if (gHdpCommon.jobStatus != HDP_JOB_NONE)
			gHdpCommon.result = HDP_RESULT_CANCELLED;
		if (gHdpCommon.result != HDP_RESULT_DONE) {
			gHdpCommon.jobDone = 0;
			return;
		}
		rename(path, mqt);
	}
	gHdpCommon.jobStep = HDP_STEP_CHECKOUT;
	gHdpCommon.jobDone = 0;
}

/* Puts in pcmPath and mqtPath the files of the entry index of the play list. */
void hdpSetTrackPaths(int index)
{
	int len;

	if (gHdpCommon.favorite != 0) {
		database_getvalue(gHdpCommon.pcmPath, sizeof(gHdpCommon.pcmPath), index, HDP_COL_URL);
		strcpy(gHdpCommon.mqtPath, gHdpCommon.pcmPath);
		len = strlen(gHdpCommon.mqtPath);
		if (len >= (int)strlen("pcm"))
			strcpy(gHdpCommon.mqtPath + len - strlen("pcm"), "mqt");
	} else {
		sprintf(gHdpCommon.pcmPath, "%s/track%02d.pcm", gHdpCommon.url, gHdpCommon.playList[index]);
		sprintf(gHdpCommon.mqtPath, "%s/track%02d.mqt", gHdpCommon.url, gHdpCommon.playList[index]);
	}
}

/* Copies src to dst with its quotes doubled, to go between quotes in an SQL statement. */
static void QuoteSql(char *dst, const char *src)
{
	while (*src != '\0') {
		if (*src == '\'')
			*dst++ = '\'';
		*dst++ = *src++;
	}
	*dst = '\0';
}

/* Whether the front end has cancelled the job; if so, sets its result. */
static int IsCancelled(void)
{
	if (gHdpCommon.jobStatus == HDP_JOB_NONE)
		return 0;
	gHdpCommon.result = HDP_RESULT_CANCELLED;
	return 1;
}

/* Returns the index in the TOC of the entry index of the play list, or -1 if it is not there. */
static int FindTrack(int index)
{
	unsigned int i;

	if (index < 0 || index >= gHdpCommon.tocNum || gHdpCommon.playList == NULL)
		return -1;
	for (i = 0; i < gHdpCommon.tocNum; i++) {
		if (gHdpCommon.playList[index] == gHdpCommon.toc[i].track)
			return i;
	}
	return -1;
}

/* Plays the entry of the play list, from 1, or the first with 0; after a pause goes on from where it was. */
static void Play(int entry)
{
	if (gHdpCommon.threadState == HDP_STATE_PLAY)
		return;
	if (gHdpCommon.threadState == HDP_STATE_STOP) {
		gHdpCommon.playIndex = entry != 0 ? entry - 1 : 0;
		hdpClearTime();
		if (FindTrack(gHdpCommon.playIndex) < 0) {
			gHdpCommon.state = HDP_STATE_STOP;
			return;
		}
	}
	gHdpCommon.state = HDP_STATE_PLAY;
	gHdpCommon.busy = 1;
}

/* Compresses the track of the compression thread. */
static void CompressForThread(int track)
{
	struct stat st;

	sprintf(stCompStatus.pcmPath, "%s/track%02d.pcm", stCompStatus.path, track);
	sprintf(stCompStatus.mqtPath, "%s/track%02d.mqt", stCompStatus.path, track);
	if (IsCancelled())
		return;
	if (stat(stCompStatus.mqtPath, &st) != 0) {
		gHdpCommon.compressing = 1;
		CompressTrack(stCompStatus.pcmPath, stCompStatus.mqtPath);
		gHdpCommon.compressing = 0;
	} else {
		gHdpCommon.jobStep = HDP_STEP_ONLY;
	}
	if (!IsCancelled())
		stCompStatus.busy = 0;
}

/* Puts in pcmPath and mqtPath the files of the track of the folder. */
static void SetFolderPaths(int track)
{
	sprintf(gHdpCommon.pcmPath, "%s/track%02d.pcm", gHdpCommon.url, track);
	sprintf(gHdpCommon.mqtPath, "%s/track%02d.mqt", gHdpCommon.url, track);
}

/*
 * Reads the name of the entry index of the track list in Shift-JIS from the column sjis, or from the column utf8 when
 * that is empty. name has NAME_LEN bytes.
 */
static void GetSjisName(char *name, int index, int sjis, int utf8)
{
	char text[NAME_LEN];

	bzero(name, NAME_LEN);
	database_getvalue(name, NAME_LEN, index, sjis);
	if (name[0] == '\0') {
		bzero(text, sizeof(text));
		database_getvalue(text, sizeof(text), index, utf8);
		sceCccUTF8toSJIS(name, NAME_LEN, text);
	}
}

/* Checks the entry index of the track list out to the portable device, after compressing it if needed. */
static void Checkout(int index)
{
	struct stat st;
	PD_TRACK_NAME info;
	char title[NAME_LEN];
	char artist[NAME_LEN];
	char usageRule[1025];

	gHdpCommon.result = HDP_RESULT_DONE;
	if (IsCancelled())
		return;
	hdpSetTocData();
	if (IsCancelled())
		return;
	if (gHdpCommon.playList == NULL || gHdpCommon.toc == NULL) {
		gHdpCommon.result = HDP_RESULT_FAILED;
		return;
	}
	hdpSetTrackPaths(index);
	if (stat(gHdpCommon.mqtPath, &st) != 0) {
		CompressTrack(gHdpCommon.pcmPath, gHdpCommon.mqtPath);
		if (gHdpCommon.result != HDP_RESULT_DONE)
			return;
	} else {
		gHdpCommon.jobStep = HDP_STEP_ONLY;
	}
	if (IsCancelled())
		return;
	GetSjisName(title, index, HDP_COL_TITLE_SJIS, HDP_COL_TITLE);
	GetSjisName(artist, index, HDP_COL_ARTIST_SJIS, HDP_COL_ARTIST);
	info.half_title = NULL;
	info.title = title;
	info.artist = artist;
	info.album = "Unknown Album";
	info.genre = "Unknown";
	info.comment = "nothing";
	database_getvalue(usageRule, sizeof(usageRule), index, HDP_COL_USAGERULE);
	gHdpCommon.result = HDP_RESULT_RUNNING;
	gHdpCommon.result = omgCheckOut(gHdpCommon.mqtPath, usageRule, &info);
	IsCancelled();
	hdpSetTocData();
}

/* The DB_FORMAT_* of a track of the portable device. */
static int GetPdFormat(const PD_TRACK_INFO *info)
{
	if (strncmp(info->codec, "AT1", 3) == 0)
		return info->bitrate == BITRATE_ATRAC1_STEREO ? DB_FORMAT_PD_SP : DB_FORMAT_PD_MONO;
	switch (info->bitrate) {
	case BITRATE_LP2:
		return DB_FORMAT_PD_LP2;
	case BITRATE_LP4:
		return DB_FORMAT_PD_LP4;
	default:
		return DB_FORMAT_PD_LP;
	}
}

/* Adds the track of the portable device, from 0, to the jukebox. Returns 0, or -1 when it cannot be read. */
static int AddPdTrack(int track)
{
	PD_TRACK_INFO info;
	char name[1785];
	char nameUtf8[2 * sizeof(name)];
	char nameSql[2 * sizeof(nameUtf8)];
	char artist[NAME_LEN];
	char artistUtf8[2 * sizeof(artist)];
	char artistSql[2 * sizeof(artistUtf8)];
	char values[sizeof(nameSql) + sizeof(artistSql) + 128];
	int seconds;

	if (PDGetTrackName(name, &track, 1, track == 0) != 1 || PDGetArtistName(artist, &track, 1, 0) != 1
	    || PDGetTrackInfo(&info, &track, 0) != 1)
		return -1;
	sceCccSJIStoUTF8(nameUtf8, sizeof(nameUtf8), name);
	QuoteSql(nameSql, nameUtf8);
	sceCccSJIStoUTF8(artistUtf8, sizeof(artistUtf8), artist);
	QuoteSql(artistSql, artistUtf8);
	seconds = info.length / 1000;
	sprintf(values, "%d, %d, '%s', '%s', '%02d:%02d:%02d', %d", GetPdFormat(&info), track, nameSql, artistSql,
	    seconds / 3600, seconds / 60 % 60, seconds % 60, info.length);
	database_method("scei_jukebox", "INSERT", values, "format, trackno, songname, artistname, length, datasize");
	return 0;
}

/* Reads the state of the portable device and its tracks into the jukebox; mode is PD_READ_*, or 0. */
static void ReadPd(int mode)
{
	int i;

	gHdpCommon.pdBusy = HDP_PD_WAIT;
	gHdpCommon.jobStatus = HDP_JOB_RUNNING;
	gHdpCommon.pdTracks = PDGetTracks(1);
	gHdpCommon.pdInfo = PDGetType(0);
	if (PDGetMediaStatus(0) != 0)
		gHdpCommon.pdInfo |= HDP_PD_INFO_PROTECTED;
	if (mode == PD_READ_CANCELLABLE)
		gHdpCommon.jobStatus = HDP_JOB_NONE;
	if (gHdpCommon.pdTracks > 0 && mode != PD_READ_COUNT_ONLY) {
		database_method("scei_jukebox", "BEGIN", NULL, NULL);
		database_method("scei_jukebox", "DELETE", NULL, "format <= -3"); /* DB_FORMAT_PD_* */
		for (i = 0; i < gHdpCommon.pdTracks; i++) {
			if (gHdpCommon.exit || gHdpCommon.jobStatus == HDP_JOB_CANCEL || AddPdTrack(i) != 0)
				break;
		}
		database_method("scei_jukebox", "COMMIT", NULL, NULL);
		hdpSetTocData();
	}
	gHdpCommon.jobStatus = HDP_JOB_NONE;
	gHdpCommon.pdBusy = HDP_PD_FREE;
}

/* Reads the rights, the audio format and the size of the entry index of the track list, if it is compressed. */
static void ReadTrackInfo(int index)
{
	struct stat st;
	char usageRule[1025];

	hdpSetTocData();
	gHdpCommon.result = HDP_RESULT_FAILED;
	if (gHdpCommon.playList == NULL || gHdpCommon.toc == NULL)
		return;
	gHdpCommon.jobStatus = HDP_JOB_RUNNING;
	hdpSetTrackPaths(index);
	if (stat(gHdpCommon.mqtPath, &st) == 0) {
		gHdpCommon.fileSize = st.st_size;
		database_getvalue(usageRule, sizeof(usageRule), index, HDP_COL_USAGERULE);
		gHdpCommon.result = MQTGetRightInfo(gHdpCommon.mqtPath, usageRule, &gHdpCommon.rightStatus);
		if (gHdpCommon.result == 0)
			gHdpCommon.result = MQTGetATRAC3Info(gHdpCommon.mqtPath, &gHdpCommon.audioInfo);
	}
	gHdpCommon.jobStatus = HDP_JOB_NONE;
}

/* Deletes from the tables of the tracks and of the favorites the rows of the condition. */
static void DeleteRows(char *condition)
{
	database_method("scei_jukebox", "DELETE", NULL, condition);
	database_method("scei_jukebox_favorite_color", "DELETE", NULL, condition);
}

/* Deletes the track from the jukebox and from the folder, and takes it off the length and the size of its album. */
static void DeleteTrack(int track)
{
	struct stat st;
	char condition[1152];
	char value[128];
	char length[32];
	unsigned int size;

	SetFolderPaths(track);
	sprintf(condition, "format = -1 AND url = '%s'", gHdpCommon.url);
	database_method("scei_jukebox", "SELECT", "datasize", condition);
	database_getvalue(value, 16, 0, 0);
	size = atoi(value);
	database_method("scei_jukebox", "BEGIN", NULL, NULL);
	if (stat(gHdpCommon.pcmPath, &st) == 0)
		size -= st.st_size;
	sprintf(condition, "url = '%s'", gHdpCommon.pcmPath);
	DeleteRows(condition);
	sprintf(condition, "url = '%s'", gHdpCommon.mqtPath);
	DeleteRows(condition);
	sprintf(condition, "contenturi = '%s'", gHdpCommon.mqtPath);
	database_method("scei_jukebox_pd", "DELETE", NULL, condition);
	sprintf(condition, "format = -1 AND url = '%s'", gHdpCommon.url);
	FormatLength(length, size);
	sprintf(value, "trackno = trackno - 1, datasize = %u, length = '%s'", size, length);
	database_method("scei_jukebox", "UPDATE", value, condition);
	database_method("scei_jukebox", "COMMIT", NULL, NULL);
	DeleteTrackFiles(gHdpCommon.url, track);
	hdpSetTocData();
}

/* Deletes the album of the folder. */
static void DeleteAlbum(void)
{
	char condition[1152];

	database_method("scei_jukebox", "BEGIN", NULL, NULL);
	sprintf(condition, "url like '%s%%'", gHdpCommon.url);
	DeleteRows(condition);
	sprintf(condition, "contenturi like '%s%%'", gHdpCommon.url);
	database_method("scei_jukebox_pd", "DELETE", NULL, condition);
	database_method("scei_jukebox", "COMMIT", NULL, NULL);
	DeleteAlbumFolder(gHdpCommon.url);
}

/* Whether the partition of the tracks is mounted: then its folder is on another device than its parent. */
static int IsAreaMounted(void)
{
	struct stat area, parent;

	return stat(AREA_DIR, &area) == 0 && stat(AREA_DIR "/..", &parent) == 0 && area.st_dev != parent.st_dev;
}

static void CheckArea(void)
{
	if (IsAreaMounted() && access(CONTENTS_DIR, R_OK) == 0)
		gHdpCommon.area = HDP_AREA_READY;
	else
		gHdpCommon.area = HDP_AREA_MISSING;
}

/* Makes the folder of the tracks in their partition, which the system has to have mounted. */
static void MakeArea(void)
{
	gHdpCommon.result = HDP_RESULT_RUNNING;
	gHdpCommon.jobStatus = HDP_JOB_RUNNING;
	if (IsAreaMounted()) {
		mkdir(AREA_DIR "/MusicCh", 0755);
		mkdir(CONTENTS_DIR, 0755);
	}
	CheckArea();
	gHdpCommon.result = gHdpCommon.area == HDP_AREA_READY ? HDP_RESULT_DONE : HDP_RESULT_FAILED;
	gHdpCommon.jobStatus = HDP_JOB_NONE;
}

/* Runs a player command, HDP_CMD_*. */
static void RunPlayCommand(int command, int param)
{
	int i;

	if (command != HDP_CMD_FORWARD && command != HDP_CMD_REWIND)
		gHdpCommon.search = HDP_STATE_NONE;
	switch (command) {
	case HDP_CMD_PLAY:
		Play(param);
		break;
	case HDP_CMD_STOP:
		if (gHdpCommon.threadState == HDP_STATE_PLAY) {
			gHdpCommon.state = HDP_STATE_STOP;
			gHdpCommon.busy = 1;
		} else if (gHdpCommon.threadState == HDP_STATE_PAUSE) {
			gHdpCommon.state = HDP_STATE_STOP;
			gHdpCommon.threadState = HDP_STATE_STOP;
			hdpClearTime();
		}
		break;
	case HDP_CMD_PAUSE:
		if (gHdpCommon.threadState == HDP_STATE_PLAY) {
			gHdpCommon.state = HDP_STATE_PAUSE;
			gHdpCommon.busy = 1;
		} else if (gHdpCommon.threadState == HDP_STATE_PAUSE) {
			Play(0);
		}
		break;
	case HDP_CMD_FORWARD:
	case HDP_CMD_REWIND:
		if (gHdpCommon.search != command && gHdpCommon.threadState == HDP_STATE_PLAY) {
			gHdpCommon.state = command;
			gHdpCommon.search = command;
			dspResetWithFade(DSP_RESET_FADEOUT);
		}
		if (gHdpCommon.searchPos == HDP_SEARCH_ENDED)
			gHdpCommon.searchPos = 0;
		break;
	case HDP_CMD_LIST_TOC:
		gHdpCommon.playIndex = 0;
		break;
	case HDP_CMD_COMPRESS:
		CompressForThread(param);
		break;
	case HDP_CMD_CHECKOUT:
		Checkout(param - 1);
		break;
	case HDP_CMD_CHECKIN:
		gHdpCommon.result = HDP_RESULT_RUNNING;
		gHdpCommon.result = param == 0 ? omgCheckInAll() : omgCheckIn(param);
		break;
	case HDP_CMD_PD_READ:
		ReadPd(param);
		break;
	case HDP_CMD_TRACK_INFO:
		ReadTrackInfo(param - 1);
		break;
	case HDP_CMD_READ_TOC:
		hdpSetTocData();
		break;
	case HDP_CMD_DELETE:
		gHdpCommon.jobStatus = HDP_JOB_RUNNING;
		if (param <= 0)
			DeleteAlbum();
		else if (param <= (int)gHdpCommon.tocNum)
			DeleteTrack(gHdpCommon.playList[param - 1]);
		gHdpCommon.jobStatus = HDP_JOB_NONE;
		break;
	case HDP_CMD_PD_DELETE:
		gHdpCommon.jobStatus = HDP_JOB_RUNNING;
		gHdpCommon.result = PDDeleteTrack(param);
		gHdpCommon.jobStatus = HDP_JOB_NONE;
		break;
	case HDP_CMD_PD_DELETE_ALL:
		gHdpCommon.jobStatus = HDP_JOB_RUNNING;
		gHdpCommon.result = PDAllDelete();
		gHdpCommon.jobStatus = HDP_JOB_NONE;
		break;
	case HDP_CMD_MAKE_AREA:
		MakeArea();
		break;
	case HDP_CMD_CHECK_AREA:
		CheckArea();
		ToggleOpenMG();
		break;
	}
}

/* Runs the next command, from the inner queue first. Returns 0 if there was none. */
int hdpGetPlayerCommand(void)
{
	PLAYER_COMMAND c;

	if (gHdpCommon.busy)
		return 0;
	if (!PlayerQueueGet(&gHdpCommon.innerQueue, &c) && !PlayerQueueGet(&gHdpCommon.queue, &c))
		return 0;
	switch (c.type) {
	case PLAYER_TYPE_PLAY:
		RunPlayCommand(c.command, c.param);
		break;
	case PLAYER_TYPE_PLAY_MODE:
		RunPlayModeCommand(c.command);
		break;
	case PLAYER_TYPE_REPEAT_MODE:
		gHdpCommon.playMode = c.command;
		break;
	}
	return 1;
}
