/*
 * The play thread of the CD player: it runs the state machine of the player (play, stop, fast forward, rewind),
 * streams the audio sectors from the drive to the sound buffer and follows the position from the Q subchannel.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include "cdp_common.h"

/* A request to the PS2CDVDIO_STREAM ioctl. */
typedef struct {
	/* 0x00 */ int command; /* CDP_STREAM_* */
	/* 0x04 */ int lsn;
	/* 0x08 */ int count; /* sectors */
	/* 0x0C */ u_char *buf;
	/* 0x10 */ u_char trycount;
	/* 0x11 */ u_char spindlctrl;
	/* 0x12 */ u_char datapattern;
	/* 0x13 */ u_char pad;
	/* 0x14 */ int result; /* bytes read */
} CDP_STREAM_REQ; /* size = 0x18 */

/* The commands of CDP_STREAM_REQ. */
enum {
	CDP_STREAM_START = 1,
	CDP_STREAM_READ,
	CDP_STREAM_STOP,
	CDP_STREAM_SEEK,
	CDP_STREAM_INIT,
	CDP_STREAM_STAT,
};

/* What PS2CDVDIO_READSUBQ gives: the Q subchannel, in BCD. */
typedef struct {
	/* 0x00 */ int error;
	/* 0x04 */ u_char control; /* the low nibble tells what follows, SUBQ_POSITION for what is below */
	/* 0x05 */ u_char track;
	/* 0x06 */ u_char index;
	/* 0x07 */ u_char min; /* in the track */
	/* 0x08 */ u_char sec;
	/* 0x09 */ u_char frame;
	/* 0x0A */ u_char zero;
	/* 0x0B */ u_char disc_min; /* on the disc */
	/* 0x0C */ u_char disc_sec;
	/* 0x0D */ u_char disc_frame;
	/* 0x0E */ u_char crc[2];
} SUBQ; /* size = 0x10 */

#define SUBQ_POSITION 1

/* Whether min, sec and frame are a time in BCD. */
#define IS_BCD_TIME(min, sec, frame) ((min) < 0x99 && (sec) < 0x60 && (frame) < 0x75)

#define READ_SECTORS 8 /* read from the stream at a time */
#define SPINDLE_AUDIO 2 /* CDP_STREAM_REQ.spindlctrl */

/* The modes of the play thread. */
enum {
	MODE_PLAY,
	MODE_SEARCH, /* fast forward or rewind */
};

/* The steps of MODE_PLAY. */
enum {
	STEP_START,
	STEP_WAIT_DATA,
	STEP_FIRST_READ,
	STEP_PLAY,
};

#define WAIT_DATA_ERRORS 10  /* of the driver, before the thread reads anyway */
#define WAIT_DATA_TRIES 100  /* of 10 ms, as above */
#define WAIT_STREAM_TRIES 10 /* queries of WaitForStream */
#define SEARCH_PASSES 6      /* the passes of UpdateState between two moves of fast forward or rewind */

/* With fewer bytes of sound queued after a late read, about 0.1 s, the buffer is emptied and filled again. */
#define QUEUE_LOW 20256

/* The reads that find no data, one each ms. */
#define USUAL_WAIT 10    /* between two reads with data, at the start */
#define WAIT_SAMPLES 100 /* the waits measured before the usual one is corrected */

static volatile int threadAlive = 1;
static int searchPasses;
static u_char pcmBuf[READ_SECTORS * CD_FRAMESIZE_RAW];
static CDP_STREAM_REQ streamReq;

/* Sends the command CDP_STREAM_* with the parameters of streamReq to the driver. */
static int StreamCommand(int command)
{
	streamReq.command = command;
	return ioctl(stats.fd, PS2CDVDIO_STREAM, &streamReq);
}

/* Moves the stream to the sector lsn. */
static int StreamSeek(int lsn)
{
	streamReq.lsn = lsn;
	return StreamCommand(CDP_STREAM_SEEK);
}

/* Puts a track number past the last one in the position: it tells the front end that the disc has ended. */
static void SetPastEnd(void)
{
	stats.pos.track = itob(stats.track_count + 1);
}

/* Returns the entry of the play list of the track number, or -1 if it is not there. */
static int FindEntry(int track)
{
	int i;

	for (i = 0; i < stats.list_count; i++) {
		if (stats.list[i] == track)
			return i;
	}
	return -1;
}

/* Takes the position of play from the Q subchannel, unless it goes against the direction of the search. */
static void ReadSubQ(void)
{
	static SUBQ q;
	CDP_POS new;
	int old_frames, new_frames, entry;

	if (ioctl(stats.fd, PS2CDVDIO_READSUBQ, &q) != 0 || q.error != 0)
		return;
	if ((q.control & 0x0F) != SUBQ_POSITION || q.track < 0x01 || q.track > 0x99 || q.index > 0x99 || q.zero != 0
	    || !IS_BCD_TIME(q.min, q.sec, q.frame) || !IS_BCD_TIME(q.disc_min, q.disc_sec, q.disc_frame))
		return;
	new.track = q.track;
	new.min = q.disc_min;
	new.sec = q.disc_sec;
	new.frame = q.disc_frame;
	old_frames = PosToFrames(&stats.disc_pos);
	new_frames = PosToFrames(&new);
	if ((stats.search != CDP_STATE_FORWARD && stats.search != CDP_STATE_REWIND)
	    || (stats.search == CDP_STATE_FORWARD && (new_frames > old_frames || new.track > stats.disc_pos.track))
	    || (stats.search == CDP_STATE_REWIND && (new_frames < old_frames || new.track < stats.disc_pos.track))) {
		stats.disc_pos = new;
		stats.pos.track = q.track;
		stats.pos.min = q.min;
		stats.pos.sec = q.sec;
		stats.pos.frame = q.frame;
		stats.index = q.index;
	}
	entry = FindEntry(btoi(stats.pos.track));
	if (entry >= 0)
		stats.list_index = entry;
}

/* Wakes the play thread, unless the mutex is busy. */
void cdpWakePlayThread(void)
{
	if (pthread_mutex_trylock(&cdpMutex) == 0) {
		pthread_cond_signal(&cdpWakeCond);
		pthread_mutex_unlock(&cdpMutex);
	}
}

/* Asks the play thread to end. */
void cdpStopPlayThread(void)
{
	pthread_mutex_lock(&cdpMutex);
	threadAlive = 0;
	pthread_mutex_unlock(&cdpMutex);
	cdpWakePlayThread();
}

/* Starts the stream at stats.lsn. Returns 0, or -1. */
static int StartStream(void)
{
	streamReq.lsn = 0;
	streamReq.count = 0;
	streamReq.buf = NULL;
	if (StreamCommand(CDP_STREAM_INIT) < 0)
		return -1;
	streamReq.lsn = stats.lsn;
	if (StreamCommand(CDP_STREAM_START) < 0)
		return -1;
	usleep(10000);
	return 0;
}

/* Waits until the stream has data, or too long, and empties the sound buffer. */
static void WaitForData(void)
{
	int errors = 0;
	int tries = 0;

	streamReq.buf = NULL;
	while (errors < WAIT_DATA_ERRORS && tries < WAIT_DATA_TRIES) {
		if (StreamCommand(CDP_STREAM_STAT) < 0) {
			errors++;
		} else if (streamReq.result > 0) {
			dspReset();
			return;
		} else {
			usleep(10000);
			tries++;
		}
	}
}

/* Waits, for a few queries, until the stream has data for a read after a seek, and empties the sound buffer. */
static void WaitForStream(void)
{
	int i;

	streamReq.lsn = stats.lsn;
	streamReq.count = 0;
	streamReq.buf = pcmBuf;
	for (i = 0; i <= WAIT_STREAM_TRIES; i++) {
		StreamCommand(CDP_STREAM_STAT);
		if (streamReq.result > READ_SECTORS * CD_FRAMESIZE_RAW) {
			dspReset();
			return;
		}
	}
}

/*
 * Reads the first sectors of the stream. Returns 1, 0 when there are none yet, or -1 on an error. The Q subchannel is
 * read only once there are some: until then the drive may be seeking, and gives the position it had before.
 */
static int FirstRead(void)
{
	int skip;

	streamReq.count = READ_SECTORS;
	streamReq.buf = pcmBuf;
	if (StreamCommand(CDP_STREAM_READ) < 0)
		return -1;
	if (streamReq.result <= 0) {
		usleep(10000);
		return 0;
	}
	ReadSubQ();
	skip = stats.skip_first ? CD_FRAMESIZE_RAW : 0;
	dspQueuePcm(pcmBuf + skip, streamReq.result - skip);
	stats.skip_first = 0;
	dspResetWithFade(DSP_RESET_FADEIN);
	return 1;
}

/*
 * The reads that found no data. The drive gives data at its own pace: the thread measures the usual wait between two
 * reads with data, and takes one twice as long for a position that cannot be read.
 */
static struct {
	int count;   /* since the last read with data */
	int usual;
	int max;
	int excess;  /* the sum of the measured waits, each less the usual one */
	u_int samples;
} emptyReads;

/* Corrects the usual wait with the ones measured since the last time. */
static void AdjustUsualWait(void)
{
	if (emptyReads.samples > WAIT_SAMPLES) {
		emptyReads.usual += (int)((float)emptyReads.excess / emptyReads.samples);
		emptyReads.max = emptyReads.usual * 2;
	}
	emptyReads.count = 0;
	emptyReads.excess = 0;
	emptyReads.samples = 0;
}

/* Handles a read without data: after emptyReads.max of them moves the stream a second on, and again every max. */
static void SkipBadSectors(void)
{
	emptyReads.count++;
	if (emptyReads.count % emptyReads.max != 0) {
		usleep(1000);
		return;
	}
	emptyReads.excess = 0;
	if (emptyReads.count == emptyReads.max) {
		dspResetWithFade(DSP_RESET_FADEOUT);
		stats.lsn = PosToSector(&stats.disc_pos);
		StreamSeek(stats.lsn + CD_FRAMES);
	} else {
		StreamSeek(streamReq.lsn + CD_FRAMES);
	}
}

/* Queues the sectors read in the sound buffer. */
static void QueueSectors(void)
{
	if (emptyReads.count >= emptyReads.max) {
		/* the first ones after a skip are dropped */
		dspResetWithFade(DSP_RESET_FADEOUT);
		emptyReads.excess = 0;
	} else {
		if (emptyReads.count > 0) {
			emptyReads.excess += emptyReads.count - emptyReads.usual;
			emptyReads.samples++;
		}
		if (dspGetQueued() < QUEUE_LOW && emptyReads.count > emptyReads.usual && dspIsPlaying())
			dspResetWithFade(DSP_RESET_FADEOUT);
		dspQueuePcm(pcmBuf, streamReq.result);
		if (dspGetFree() < dspGetBufferSize() / 4)
			dspWakeWriter();
	}
	emptyReads.count = 0;
}

/* Reads the next sectors of the stream. Returns 0, or -1 on an error. */
static int ReadStream(void)
{
	static int track = -1; /* the one of the last read, in BCD */

	streamReq.count = READ_SECTORS;
	if (StreamCommand(CDP_STREAM_READ) < 0)
		return -1;
	if (track != stats.disc_pos.track) {
		track = stats.disc_pos.track;
		emptyReads.excess = 0;
	}
	if (streamReq.result > 0)
		QueueSectors();
	else
		SkipBadSectors();
	if (emptyReads.count % emptyReads.usual == 0)
		ReadSubQ();
	return 0;
}

/* Runs the step of MODE_PLAY and returns the next one. Errors stop the player. */
static int RunPlayStep(int step)
{
	int ret;

	switch (step) {
	case STEP_START:
		ret = StartStream();
		stats.busy = 0;
		if (ret != 0) {
			QueueInnerCommand(CDP_CMD_STOP, 0);
			break;
		}
		return STEP_WAIT_DATA;
	case STEP_WAIT_DATA:
		WaitForData();
		return STEP_FIRST_READ;
	case STEP_FIRST_READ:
		ret = FirstRead();
		if (ret < 0) {
			SetPastEnd();
			QueueInnerCommand(CDP_CMD_STOP, 0);
		} else if (ret > 0) {
			AdjustUsualWait();
			return STEP_PLAY;
		}
		break;
	case STEP_PLAY:
		if (ReadStream() != 0) {
			SetPastEnd();
			QueueInnerCommand(CDP_CMD_STOP, 0);
		}
		break;
	}
	return step;
}

/* Moves the stream to the position of fast forward or rewind; at their end goes back to MODE_PLAY. */
static void RunSearch(int *step, int *mode)
{
	static int prev_search = CDP_STATE_NONE;

	stats.skip_first = 0;
	if (prev_search != stats.search)
		dspResetWithFade(DSP_RESET_FADEOUT);
	if (stats.search != CDP_STATE_NONE || prev_search != CDP_STATE_NONE) {
		if (StreamSeek(stats.lsn) < 0)
			QueueInnerCommand(CDP_CMD_STOP, 0);
	}
	prev_search = stats.search;
	if (stats.search == CDP_STATE_NONE) {
		if (*step == STEP_PLAY) {
			stats.busy = 1;
			WaitForStream();
			stats.thread_state = CDP_STATE_PLAY;
			stats.state = CDP_STATE_NONE;
			*step = STEP_FIRST_READ;
			*mode = MODE_PLAY;
			searchPasses = 0;
			stats.busy = 0;
		} else {
			stats.state = CDP_STATE_PLAY;
		}
	}
	ReadSubQ();
}

/* Stops the stream and the sound when the player is playing. */
static void StopPlaying(void)
{
	if (stats.thread_state != CDP_STATE_PLAY)
		return;
	if (stats.fd >= 0 && StreamCommand(CDP_STREAM_STOP) < 0)
		perror("CDP_STREAM_STOP");
	memset(pcmBuf, 0, sizeof(pcmBuf));
	dspResetWithFade(DSP_RESET_FADEOUT);
	if (stats.fd >= 0) {
		close(stats.fd);
		stats.fd = -1;
	}
}

/* Stops at the end of the disc reached with fast forward, and goes on as the play and repeat modes say. */
static void EndForward(void)
{
	int entry = stats.list_index + 1; /* the current one, from 1 */
	int has_next = GetTocIndex(stats.list_index + 1) >= 0;

	AskStop();
	SetPastEnd();
	switch (stats.repeat_mode) {
	case CDP_REPEAT_OFF:
		if (stats.play_mode != CDP_PLAY_NORMAL && has_next)
			QueueInnerCommand(CDP_CMD_PLAY, entry + 1);
		break;
	case CDP_REPEAT_ONE:
		QueueInnerCommand(CDP_CMD_PLAY, entry);
		break;
	case CDP_REPEAT_ALL:
		QueueInnerCommand(CDP_CMD_PLAY, has_next ? entry + 1 : 1);
		break;
	}
}

/* Moves the position a second on. Returns 1 when the play thread has to run again at once, -1 when it has to stop. */
static int MoveForward(int *mode)
{
	const CDP_TRACK *track;
	int ret = 0;
	int i;

	stats.lsn = PosToSector(&stats.disc_pos);
	if (stats.lsn + CD_FRAMES < stats.lead_out) {
		stats.lsn += CD_FRAMES;
		stats.state = CDP_STATE_NONE;
		*mode = MODE_SEARCH;
	} else {
		EndForward();
	}
	MovePos(&stats.disc_pos, 1);
	i = GetTocIndex(stats.list_index);
	if (i < 0) {
		AskStop();
		return -1;
	}
	if (stats.index == 0)
		return 1;
	MovePos(&stats.pos, 1);
	track = &stats.toc[i];
	if (PosToFrames(&stats.disc_pos) - btoi(stats.disc_pos.frame)
	    > PosToSector(&track->start) + (int)track->length) {
		/* past the end of the track */
		if (stats.play_mode != CDP_PLAY_NORMAL) {
			ret = 1;
		} else if (stats.repeat_mode == CDP_REPEAT_ONE) {
			AskStop();
			QueueInnerCommand(CDP_CMD_PLAY, stats.list_index + 1);
		}
	}
	return ret;
}

/* Moves the stream back, or to the previous track. Returns 0, or -1 when the player has to stop. */
static int SeekBack(int *mode)
{
	int prev = stats.list_index - 1;
	int i = GetTocIndex(stats.list_index);

	stats.lsn = PosToSector(&stats.disc_pos);
	if (i < 0) {
		AskStop();
		return -1;
	}
	if (PosToSector(&stats.toc[i].start) < stats.lsn - CD_FRAMES) {
		stats.lsn -= CD_FRAMES;
		stats.state = CDP_STATE_NONE;
	} else if (stats.repeat_mode == CDP_REPEAT_ONE || stats.play_mode != CDP_PLAY_NORMAL) {
		AskStop();
		QueueInnerCommand(CDP_CMD_PLAY, stats.list_index + 1);
		return -1;
	} else if (prev >= 0) {
		if (GetTocIndex(prev) != i - 1) {
			if (StreamSeek(stats.lsn) < 0)
				QueueInnerCommand(CDP_CMD_STOP, 0);
			ReadSubQ();
		}
		stats.list_index = prev;
		stats.pos.track = itob(stats.list[prev]);
	} else {
		AskStop();
		SetPastEnd();
		return -1;
	}
	*mode = MODE_SEARCH;
	return 0;
}

/* Moves the position a second back. Returns as MoveForward. */
static int MoveBack(int *mode)
{
	int i, sec;

	if (SeekBack(mode) != 0)
		return -1;
	MovePos(&stats.disc_pos, -1);
	if (stats.index == 0)
		return 1;
	if (MovePos(&stats.pos, -1) < 0) {
		/* into the previous track: take the time in it from the position on the disc */
		i = GetTocIndex(stats.list_index);
		if (i >= 0) {
			sec = (PosToFrames(&stats.disc_pos) - btoi(stats.disc_pos.frame)
			          - PosToSector(&stats.toc[i].start))
			    / CD_FRAMES;
			if (sec < 0)
				sec = 0;
			stats.pos.track = stats.toc[i].start.track;
			stats.pos.min = itob(sec / CD_SECS);
			stats.pos.sec = itob(sec % CD_SECS);
		}
	}
	return 0;
}

/*
 * Runs the state machine of the player: step is the step of the play thread, and mode becomes MODE_SEARCH while the
 * player moves fast forward or back. Returns 1 when the play thread has to run again at once.
 */
static int UpdateState(int *step, int *mode)
{
	int ret;

	switch (stats.state) {
	case CDP_STATE_NONE:
		if (stats.thread_state != CDP_STATE_PLAY)
			return 0;
		if (stats.search == CDP_STATE_NONE)
			return 1;
		stats.state = stats.search;
		return 0;
	case CDP_STATE_PLAY:
		stats.thread_state = CDP_STATE_PLAY;
		stats.state = CDP_STATE_NONE;
		*mode = MODE_PLAY;
		*step = STEP_START;
		return 1;
	case CDP_STATE_PAUSE:
	case CDP_STATE_STOP:
		StopPlaying();
		if (stats.state == CDP_STATE_STOP)
			ClearPos();
		stats.busy = 0;
		stats.thread_state = stats.state;
		stats.state = CDP_STATE_NONE;
		*step = STEP_START;
		return 0;
	case CDP_STATE_FORWARD:
	case CDP_STATE_REWIND:
		if (*step != STEP_PLAY) {
			stats.state = CDP_STATE_PLAY;
			return 0;
		}
		dspResetWithFade(DSP_RESET_FADEOUT);
		ret = stats.state == CDP_STATE_FORWARD ? MoveForward(mode) : MoveBack(mode);
		if (ret < 0)
			return 0;
		if (searchPasses++ >= SEARCH_PASSES) {
			searchPasses = 0;
			ret = 1;
		}
		return ret;
	}
	return 0;
}

/* Opens the drive. Returns 0, or -1. */
static int OpenDrive(void)
{
	stats.fd = open("/dev/ps2cdvd", O_RDONLY);
	if (stats.fd < 0) {
		stats.busy = 0;
		QueueInnerCommand(CDP_CMD_STOP, 0);
		return -1;
	}
	return ioctl(stats.fd, CDROM_SELECT_SPEED, 1) < 0 ? -1 : 0;
}

/* Runs the commands until there is something to play. Returns 0 when the thread has to end. */
static int WaitForWork(int *step, int *mode)
{
	static int has_run = 0; /* the thread has played since it last slept */

	for (;;) {
		if (!CdRippingActive())
			CdMediaCheck();
		GetPlayerCommand();
		if (UpdateState(step, mode)) {
			has_run = 1;
			return threadAlive;
		}
		pthread_mutex_lock(&cdpMutex);
		if (!threadAlive) {
			pthread_mutex_unlock(&cdpMutex);
			return 0;
		}
		pthread_cond_wait(&cdpWakeCond, &cdpMutex);
		pthread_mutex_unlock(&cdpMutex);
		if (!has_run)
			usleep(10000);
		has_run = 0;
	}
}

/* The play thread. */
void *cdpPlayThread(void *arg)
{
	int step = STEP_START;
	int mode = MODE_PLAY;

	streamReq.trycount = 1;
	streamReq.spindlctrl = SPINDLE_AUDIO;
	streamReq.datapattern = 0;
	emptyReads.usual = USUAL_WAIT;
	emptyReads.max = USUAL_WAIT * 2;
	searchPasses = 0;
	while (WaitForWork(&step, &mode)) {
		if (stats.fd < 0 && OpenDrive() != 0)
			continue;
		if (mode == MODE_PLAY)
			step = RunPlayStep(step);
		else
			RunSearch(&step, &mode);
	}
	return NULL;
}
