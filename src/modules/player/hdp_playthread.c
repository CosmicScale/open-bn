/* The player thread of the HDD player: opens the track (PCM, or OpenMG MQT decoded to PCM), reads it into the
   audio output, and follows the state the commands set. And the thread that compresses the tracks. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <pthread.h>

#include "hdp_common.h"
#include "dsp_write.h"
#include "libdatabase.h"

#define READ_BLOCK (8 * CD_FRAMESIZE_RAW) /* what the thread gives the audio output at a time */
#define PCM_BUFFER_SIZE 0x48000
#define READ_BLOCKS (PCM_BUFFER_SIZE / READ_BLOCK) /* what it reads of a PCM file at a time */

#define MQT_PARTS 8          /* a decoded MQT block goes to the audio output in this many parts */
#define PCM_BYTES_PER_MS 176 /* the bytes of a millisecond of PCM, rounded down */
#define MS_PER_CD_FRAME 13   /* the milliseconds of a CD frame (1/75 s), rounded down */

#define OMG_WAIT_TRIES 1000 /* of 0.1 ms, until the OpenMG library is open */

/* The modes of the player thread. */
enum {
	MODE_PLAY,
	MODE_SEARCH, /* fast forward or rewind */
};

/* The steps of MODE_PLAY. */
enum {
	STEP_OPEN,
	STEP_READY,
	STEP_FIRST_READ,
	STEP_PLAY,
	STEP_ENDED, /* the track of HDP_PLAY_SHUFFLE has ended */
};

/* What FileOpen returns. */
enum {
	FILE_OPENED,     /* or already open */
	FILE_NONE,       /* past the end of the list, or not readable */
	FILE_MISSING,    /* there is nothing to read: the player goes on with the next track */
	FILE_PCM_OPENED,
};

/* What is left of the file when StopPlaying stops, besides the position. */
enum {
	STOP_CLOSE,
	STOP_PAUSE,
	STOP_ENDED, /* the end of the track: waits for the audio output to play it */
};

static unsigned char pcmBuffer[PCM_BUFFER_SIZE] __attribute__((aligned(64)));
static int bytesLeft = 0;    /* of the PCM file in pcmBuffer, still to be given to the audio output */
static int resumeFrame = -1; /* the CD frame where play goes on after a pause, or -1 */
static int keepFile = 0;     /* play goes on in the open file: after a pause, fast forward or rewind */

static int mqtOpen = 0;      /* the track is an MQT file decoded by MQTtoPCM */
static int mqtBlockSize = 0; /* the size of a decoded block, in pcmBuffer */
static int mqtPart = 1;      /* the next part of the block to give to the audio output, of MQT_PARTS */
static int mqtBytesLeft = 0; /* of the block, still to be given to the audio output */
static int mqtSeekMs = -1;   /* where the next block is, -1 after the one before */
static int mqtPos = 0;       /* the position of play in bytes of PCM */

/* Opens the track at playIndex and returns FILE_*. */
static int FileOpen(void)
{
	FILE *fp;

	if (gHdpCommon.playIndex >= gHdpCommon.tocNum)
		return FILE_NONE;
	if (gHdpCommon.fd != -1 || mqtOpen)
		return FILE_OPENED;
	hdpSetTrackPaths(gHdpCommon.playIndex);
	gHdpCommon.trackSize = gHdpCommon.toc[gHdpCommon.playIndex].size;
	gHdpCommon.searchPos = 0;
	resumeFrame = -1;
	bytesLeft = 0;
	gHdpCommon.fd = open(gHdpCommon.pcmPath, O_RDONLY);
	if (gHdpCommon.fd != -1)
		return FILE_PCM_OPENED;
	fp = fopen(gHdpCommon.mqtPath, "rb");
	if (fp == NULL) {
		printf("file open error:%s\n", gHdpCommon.pcmPath);
		return FILE_MISSING;
	}
	fclose(fp);
	if (MQTtoPCMStart(gHdpCommon.mqtPath, RIPPING_USAGE_RULE, &mqtBlockSize) != 0)
		return FILE_NONE;
	mqtOpen = 1;
	mqtBytesLeft = 0;
	mqtSeekMs = -1;
	return FILE_OPENED;
}

static void FileClose(void)
{
	if (mqtOpen) {
		dspResetWithFade(DSP_RESET_FADEOUT);
		MQTtoPCMEnd();
		mqtOpen = 0;
		hdpSetTocData();
	} else if (gHdpCommon.fd != -1) {
		close(gHdpCommon.fd);
		gHdpCommon.fd = -1;
	}
	mqtPos = 0;
}

void hdpWakePlayThread(void)
{
	pthread_mutex_lock(&hdpMutex);
	pthread_cond_signal(&hdpWakeCond);
	pthread_mutex_unlock(&hdpMutex);
}

/* Wakes the player thread when the audio output has room for a read, unless the mutex is busy. */
void hdpWakeForRoom(int space)
{
	if (mqtOpen || space <= 2 * READ_BLOCK)
		return;
	if (pthread_mutex_trylock(&hdpMutex) == 0) {
		pthread_cond_signal(&hdpRoomCond);
		pthread_mutex_unlock(&hdpMutex);
	}
}

/* Sets the time of play to seconds. */
static void SetSeconds(int seconds)
{
	gHdpCommon.time.min = itob(seconds / CD_SECS);
	gHdpCommon.time.sec = itob(seconds % CD_SECS);
}

/* Sets the position and the time of play from the bytes of PCM before it. */
static void SetPosition(int bytes)
{
	gHdpCommon.position = bytes / CD_FRAMESIZE_RAW;
	SetSeconds(gHdpCommon.position / CD_FRAMES);
	gHdpCommon.time.frame = itob(gHdpCommon.position % CD_FRAMES);
}

/* Gives the audio output the next part of the decoded block of the MQT file, or decodes another block. */
static void ReadMqt(void)
{
	int size = mqtBlockSize / MQT_PARTS;
	unsigned int len;
	int ret;

	if (dspGetFree() <= size) {
		dspWakeWriter();
		return;
	}
	if (mqtBytesLeft > 0) {
		mqtPos += size;
		SetPosition(mqtPos);
		dspQueuePcm(pcmBuffer + size * mqtPart, size);
		mqtBytesLeft -= size;
		mqtPart++;
		return;
	}
	len = mqtBlockSize;
	ret = MQTtoPCMProgress(mqtSeekMs != -1, mqtSeekMs, pcmBuffer, &len);
	if (mqtSeekMs != -1)
		mqtPos = mqtSeekMs * PCM_BYTES_PER_MS;
	mqtSeekMs = -1;
	size = len / MQT_PARTS;
	mqtBytesLeft = len - size;
	mqtPart = 1;
	mqtPos += size;
	SetPosition(mqtPos);
	dspQueuePcm(pcmBuffer, size);
	if (ret != 0 || len == 0) {
		FileClose();
		gHdpCommon.playIndex++;
	}
}

/* Moves playIndex to the track to play after the end of the current one. */
static void NextTrack(void)
{
	switch (gHdpCommon.playMode) {
	case HDP_PLAY_IN_ORDER:
		gHdpCommon.playIndex++;
		break;
	case HDP_PLAY_REPEAT_ALL:
		if (++gHdpCommon.playIndex >= gHdpCommon.tocNum)
			gHdpCommon.playIndex = 0;
		break;
	case HDP_PLAY_REPEAT_ONE:
	case HDP_PLAY_SHUFFLE:
		break;
	}
}

/* Gives the audio output the next block of the PCM file, once it has room for it. */
static void ReadPcm(void)
{
	static unsigned char *block; /* the next one in pcmBuffer */
	int size;

	if (bytesLeft == 0) {
		bytesLeft = read(gHdpCommon.fd, pcmBuffer, READ_BLOCK * READ_BLOCKS);
		if (bytesLeft < 0)
			bytesLeft = 0;
		block = pcmBuffer;
	}
	size = bytesLeft < READ_BLOCK ? bytesLeft : READ_BLOCK;
	SetPosition(lseek(gHdpCommon.fd, 0, SEEK_CUR) - bytesLeft);
	bytesLeft -= size;
	if (size < READ_BLOCK) {
		/* the end of the file */
		FileClose();
		NextTrack();
	}
	if (dspGetFree() < dspGetBufferSize() / 4) {
		dspWakeWriter();
		pthread_mutex_lock(&hdpMutex);
		pthread_cond_wait(&hdpRoomCond, &hdpMutex);
		pthread_mutex_unlock(&hdpMutex);
	}
	dspQueuePcm(block, size);
	block += size;
}

/* Gives the audio output the next block of the track. At the end of the file closes it and moves to the next track. */
static void FileRead(void)
{
	if (mqtOpen)
		ReadMqt();
	else
		ReadPcm();
}

/* Stops the sound; mode is STOP_*. */
static void StopPlaying(int mode)
{
	bytesLeft = 0;
	pthread_mutex_lock(&hdpMutex);
	pthread_cond_signal(&hdpRoomCond);
	pthread_mutex_unlock(&hdpMutex);
	if (gHdpCommon.threadState == HDP_STATE_PLAY) {
		if ((mode == STOP_ENDED && gHdpCommon.playMode == HDP_PLAY_SHUFFLE)
		    || gHdpCommon.playIndex >= gHdpCommon.tocNum) {
			pthread_mutex_lock(&hdpMutex);
			pthread_cond_wait(&hdpWakeCond, &hdpMutex);
			pthread_mutex_unlock(&hdpMutex);
			dspReset();
		}
		dspResetWithFade(DSP_RESET_FADEOUT);
		if (mode == STOP_CLOSE)
			FileClose();
		if (gHdpCommon.position > 0)
			resumeFrame = gHdpCommon.position;
	} else {
		resumeFrame = -1;
	}
	gHdpCommon.position = 0;
}

/* Moves the position of fast forward or rewind by a second, to HDP_SEARCH_ENDED past an end of the track. */
static void MoveSearch(int frames)
{
	int pos = gHdpCommon.searchPos;

	if (pos == HDP_SEARCH_ENDED)
		return;
	if (pos == 0)
		pos = mqtOpen ? gHdpCommon.position : lseek(gHdpCommon.fd, 0, SEEK_CUR) / CD_FRAMESIZE_RAW;
	pos += frames;
	if (pos > 0 && pos < (int)gHdpCommon.trackSize) {
		gHdpCommon.searchPos = pos;
		gHdpCommon.state = HDP_STATE_NONE;
	} else {
		gHdpCommon.searchPos = HDP_SEARCH_ENDED;
	}
}

/* Carries out fast forward or rewind, a second at a time. */
static void Search(void)
{
	int sec = btoi(gHdpCommon.time.min) * CD_SECS + btoi(gHdpCommon.time.sec);

	keepFile = 1;
	bytesLeft = 0;
	if (gHdpCommon.state == HDP_STATE_REWIND) {
		MoveSearch(-CD_FRAMES);
		SetSeconds(gHdpCommon.searchPos == HDP_SEARCH_ENDED || sec == 0 ? 0 : sec - 1);
		return;
	}
	MoveSearch(CD_FRAMES);
	if (gHdpCommon.searchPos == HDP_SEARCH_ENDED)
		return;
	SetSeconds(sec + 1);
	if ((sec + 1) * CD_FRAMES + btoi(gHdpCommon.time.frame) > gHdpCommon.trackSize
	    && gHdpCommon.listMode == HDP_LIST_FOLDER && gHdpCommon.playMode == HDP_PLAY_REPEAT_ONE) {
		gHdpCommon.state = HDP_STATE_STOP;
		gHdpCommon.busy = 1;
		hdpQueueInnerCommand(HDP_CMD_PLAY, gHdpCommon.playIndex + 1);
	}
}

/*
 * Carries out the state the commands ask for: sets the step and the mode of the thread. Returns 1 when the thread has
 * something to play.
 */
static int UpdateState(int *step, int *mode)
{
	switch (gHdpCommon.state) {
	case HDP_STATE_NONE:
		if (gHdpCommon.threadState != HDP_STATE_PLAY)
			return 0;
		if (gHdpCommon.search == HDP_STATE_NONE)
			return 1;
		gHdpCommon.state = gHdpCommon.search;
		return 0;
	case HDP_STATE_PLAY:
		gHdpCommon.threadState = HDP_STATE_PLAY;
		gHdpCommon.state = HDP_STATE_NONE;
		*mode = MODE_PLAY;
		*step = STEP_OPEN;
		if (keepFile) {
			*step = STEP_READY;
			if (resumeFrame >= 0) {
				lseek(gHdpCommon.fd, resumeFrame * CD_FRAMESIZE_RAW, SEEK_SET);
				resumeFrame = -1;
			}
			keepFile = 0;
		}
		return 1;
	case HDP_STATE_PAUSE:
		keepFile = 1;
		StopPlaying(STOP_PAUSE);
		gHdpCommon.busy = 0;
		gHdpCommon.threadState = HDP_STATE_PAUSE;
		gHdpCommon.state = HDP_STATE_NONE;
		*step = STEP_OPEN;
		return 0;
	case HDP_STATE_STOP:
		keepFile = 0;
		StopPlaying(*step == STEP_ENDED ? STOP_ENDED : STOP_CLOSE);
		hdpClearTime();
		gHdpCommon.busy = 0;
		gHdpCommon.threadState = HDP_STATE_STOP;
		gHdpCommon.state = HDP_STATE_NONE;
		*step = STEP_OPEN;
		return 0;
	case HDP_STATE_FORWARD:
	case HDP_STATE_REWIND:
		*mode = MODE_SEARCH;
		Search();
		return 1;
	}
	return 0;
}

/* Runs the step of MODE_PLAY and returns the next one. */
static int RunPlayStep(int step)
{
	int ret;

	switch (step) {
	case STEP_OPEN:
		FileClose();
		if (FileOpen() == FILE_NONE) {
			gHdpCommon.busy = 0;
			hdpQueueInnerCommand(HDP_CMD_STOP, 0);
			break;
		}
		dspReset();
		return STEP_READY;
	case STEP_READY:
		gHdpCommon.busy = 0;
		return STEP_FIRST_READ;
	case STEP_FIRST_READ:
		FileRead();
		dspResetWithFade(DSP_RESET_FADEIN);
		return STEP_PLAY;
	case STEP_PLAY:
		ret = FileOpen();
		if (ret == FILE_NONE) {
			hdpQueueInnerCommand(HDP_CMD_STOP, 0);
		} else if ((ret == FILE_PCM_OPENED || ret == FILE_MISSING) && gHdpCommon.playMode == HDP_PLAY_SHUFFLE) {
			gHdpCommon.playIndex = gHdpCommon.tocNum;
			return STEP_ENDED;
		} else {
			FileRead();
		}
		break;
	}
	return step;
}

/* Moves in the file to the position of fast forward or rewind; at their end goes back to MODE_PLAY. */
static void RunSearch(int *step, int *mode)
{
	static int prevSearch = HDP_STATE_NONE;
	int forward = gHdpCommon.search == HDP_STATE_FORWARD || prevSearch == HDP_STATE_FORWARD;
	int pos = gHdpCommon.searchPos;

	if (gHdpCommon.search != HDP_STATE_NONE || prevSearch != HDP_STATE_NONE) {
		if (pos == HDP_SEARCH_ENDED)
			pos = forward ? gHdpCommon.trackSize : 0;
		if (mqtOpen)
			mqtSeekMs = pos * MS_PER_CD_FRAME;
		else
			lseek(gHdpCommon.fd, pos * CD_FRAMESIZE_RAW, SEEK_SET);
		gHdpCommon.position = pos;
	}
	prevSearch = gHdpCommon.search;
	if (gHdpCommon.search != HDP_STATE_NONE)
		return;
	mqtBytesLeft = 0;
	gHdpCommon.searchPos = 0;
	if (*step >= STEP_PLAY) {
		gHdpCommon.threadState = HDP_STATE_PLAY;
		gHdpCommon.state = HDP_STATE_NONE;
		*step = STEP_FIRST_READ;
		*mode = MODE_PLAY;
		gHdpCommon.busy = 0;
	} else {
		gHdpCommon.state = HDP_STATE_PLAY;
	}
}

/* Runs the commands until there is something to play. Returns 0 when the thread has to end. */
static int WaitForWork(int *step, int *mode)
{
	static int hasRun = 0; /* the thread has played since it last slept */
	int command;

	while (!gHdpCommon.exit) {
		command = hdpGetPlayerCommand();
		if (UpdateState(step, mode)) {
			hasRun = 1;
			break;
		}
		if (command || gHdpCommon.exit)
			continue;
		pthread_mutex_lock(&hdpMutex);
		if (!gHdpCommon.exit)
			pthread_cond_wait(&hdpWakeCond, &hdpMutex);
		pthread_mutex_unlock(&hdpMutex);
		if (!hasRun)
			usleep(10000);
		hasRun = 0;
	}
	return !gHdpCommon.exit;
}

void *hdpPlayThread(void *arg)
{
	int step = STEP_OPEN;
	int mode = MODE_PLAY;

	while (WaitForWork(&step, &mode)) {
		if (mode == MODE_PLAY)
			step = RunPlayStep(step);
		else
			RunSearch(&step, &mode);
	}
	return NULL;
}

/* Asks the player thread to end. */
void hdpStopPlayThread(void)
{
	if (gHdpCommon.threadState == HDP_STATE_PLAY)
		hdpQueueInnerCommand(HDP_CMD_STOP, 0);
	pthread_mutex_lock(&hdpMutex);
	pthread_cond_signal(&hdpRoomCond);
	gHdpCommon.exit = 1;
	pthread_mutex_unlock(&hdpMutex);
}

/* Waits for the OpenMG library to be open. Returns 0, or -1 when it is not or the compression thread has to end. */
static int WaitForOpenMG(void)
{
	int tries;

	for (tries = 0; gHdpCommon.omgState != HDP_OMG_OPEN; tries++) {
		if (tries == OMG_WAIT_TRIES || stCompStatus.request == HDP_COMP_EXIT)
			return -1;
		usleep(100);
	}
	return 0;
}

/* The number of a track file trackNN.pcm, or -1 for any other file. */
static int PcmTrackNumber(const char *name)
{
	char ext[8];
	int track;

	if (sscanf(name, "track%2d.%7s", &track, ext) != 2 || strcmp(ext, "pcm") != 0)
		return -1;
	return track;
}

/* Has the player thread compress the track and waits for its end, or cancels it on another request. */
static void CompressOne(int track)
{
	stCompStatus.busy = 1;
	if (hdpSetPlayCommand(HDP_CMD_COMPRESS, track) != 0) {
		stCompStatus.busy = 0;
		return;
	}
	while (stCompStatus.busy && gHdpCommon.jobStatus >= HDP_JOB_NONE) {
		if (stCompStatus.request != HDP_COMP_RUN) {
			gHdpCommon.jobStatus = HDP_JOB_CANCEL;
			break;
		}
		usleep(100);
	}
}

/* Compresses the tracks still in PCM of the album folder path. */
static void CompressAlbum(const char *path)
{
	struct dirent *ent;
	DIR *dp;
	int track;

	dp = opendir(path);
	if (dp == NULL)
		return;
	while (stCompStatus.request == HDP_COMP_RUN && (ent = readdir(dp)) != NULL) {
		track = PcmTrackNumber(ent->d_name);
		if (track > 0)
			CompressOne(track);
	}
	closedir(dp);
}

/*
 * Calls fn with every folder in path, in order, while the compression goes on. The path of the last one stays in
 * stCompStatus.path.
 */
static void ForEachFolder(const char *path, void (*fn)(const char *))
{
	struct dirent **entries;
	char sub[1040];
	int count, i;

	count = dbSalvageDirectories((char *)path, &entries);
	for (i = 0; i < count; i++) {
		if (entries[i]->d_name[0] != '.' && stCompStatus.request == HDP_COMP_RUN) {
			sprintf(sub, "%s/%s", path, entries[i]->d_name);
			strcpy(stCompStatus.path, sub);
			fn(sub);
		}
		free(entries[i]);
	}
	if (count > 0)
		free(entries);
}

/* Compresses the albums of the disc folder path. */
static void CompressDisc(const char *path)
{
	ForEachFolder(path, CompressAlbum);
}

/* The compression thread: when woken up, scans the folders of the jukebox for tracks still in PCM and has the
   player compress them (HDP_CMD_COMPRESS), one at a time. */
void *hdpCompressThread(void *arg)
{
	while (stCompStatus.request != HDP_COMP_EXIT) {
		stCompStatus.busy = 0;
		pthread_mutex_lock(&hdpCompMutex);
		pthread_cond_wait(&hdpCompCond, &hdpCompMutex);
		pthread_mutex_unlock(&hdpCompMutex);
		if (stCompStatus.request == HDP_COMP_RUN) {
			if (WaitForOpenMG() != 0)
				break;
			ForEachFolder(CONTENTS_DIR, CompressDisc);
		}
	}
	stCompStatus.running = 0;
	return NULL;
}
