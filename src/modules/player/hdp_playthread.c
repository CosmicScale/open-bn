/* The player thread of the HDD player: opens the track (PCM, or OpenMG MQT decoded to PCM), reads it into the
   audio output, and follows the status the commands set. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <pthread.h>

#include "hdp_common.h"
#include "dsp_write.h"
#include "libdatabase.h"

/* debug trace of the HDD player, empty in the release build */
#define HDP_DPRINTF(args) do { } while (0)

static int iPos = 0;
static int sSeekPoint = -1;
static int readBufSize = 0x4980;
static int nread = 0;
static int isize = 0;
static int iblock = 0;
static int totalnread = 0;
static int readBlockSize = 4;
static int at3blocksize = 0;
static int sMqtOpenFlag = 0; /* the track is an MQT file decoded by MQTtoPCM */
static int vpufd = -1;
static int sMqtms = 0;
static int at3rest = 0;

static int GetTimeFlag;
static int v;
static unsigned char outbuf[0x48000] __attribute__((aligned(64)));

static void hdpFileRead(void);
static int StatusControl(int *step, int *mode);

/* Opens the track at playIndex: 1 past the end of the list, 2 a PCM file, 0 otherwise. */
static int hdpFileOpen(int reset)
{
	int ret;
	char buf[16];
	FILE *fp;

	ret = 0;
	if (gHdpCommon.playIndex >= gHdpCommon.tocNum)
		return 1;
	if (gHdpCommon.fd == -1 && sMqtOpenFlag == 0) {
		if (gHdpCommon.favorite == 0) {
			database_getvalue(buf, sizeof(buf), gHdpCommon.playIndex, 0);
			sprintf(gHdpCommon.pcmPath, "%s/track%02d.pcm", gHdpCommon.url, atoi(buf));
			sprintf(gHdpCommon.mqtPath, "%s/track%02d.mqt", gHdpCommon.url, atoi(buf));
			sprintf(gHdpCommon.mp3Path, "%s/track%03d.mp3", gHdpCommon.url, atoi(buf));
			database_getvalue(buf, sizeof(buf), gHdpCommon.playIndex, 5);
			gHdpCommon.trackSize = atoi(buf) / CD_FRAMESIZE_RAW;
		} else {
			database_getvalue(gHdpCommon.pcmPath, sizeof(gHdpCommon.pcmPath), gHdpCommon.playIndex, 4);
			database_getvalue(buf, sizeof(buf), gHdpCommon.playIndex, 5);
			gHdpCommon.trackSize = atoi(buf) / CD_FRAMESIZE_RAW;
		}
		isize = 0;
		nread = 0;
		totalnread = 0;
		if ((gHdpCommon.fd = open(gHdpCommon.pcmPath, O_RDONLY)) == -1) {
			printf("file open error:%s\n", gHdpCommon.pcmPath);
			if ((fp = fopen(gHdpCommon.mqtPath, "rb")) != NULL) {
				fclose(fp);
				MQTtoPCMStart(gHdpCommon.mqtPath, "/opt0/bn/openmg/ripping.tur", &at3blocksize);
				if (at3blocksize < 0) {
					sMqtOpenFlag = 0;
					return 1;
				}
				sMqtOpenFlag = 1;
			}
		} else {
			ret = 2;
			gHdpCommon.searchPos = 0;
			sMqtOpenFlag = 0;
			sSeekPoint = -1;
		}
	}
	if (reset)
		dspWriteBufferReset();
	return ret;
}

static void hdpFileClose(void)
{
	if (sMqtOpenFlag) {
		dspWriteBufferResetZero(DSP_RESET_FADEOUT);
		MQTtoPCMEnd();
		sMqtOpenFlag = 0;
		hdpSetTocData();
	} else if (gHdpCommon.fd != -1) {
		close(gHdpCommon.fd);
		gHdpCommon.fd = -1;
	}
	if (vpufd != -1) {
		close(vpufd);
		vpufd = -1;
	}
	iPos = 0;
}

void hdpStatusCondWait(void)
{
	pthread_mutex_lock(&hdpMutex);
	pthread_cond_signal(&hdpStatusCond);
	pthread_mutex_unlock(&hdpMutex);
}

/* Wakes the player thread when the audio output has room for a read: a smaller read when the room is short. */
void hdpWriteCondWait(int space)
{
	if (sMqtOpenFlag != 0)
		return;
	if (space - readBufSize > readBufSize) {
		readBufSize = 0x4980;
		if (pthread_mutex_trylock(&hdpMutex) == 0) {
			pthread_cond_signal(&hdpWriteCond);
			pthread_mutex_unlock(&hdpMutex);
		}
	} else if (space - readBufSize * 2 > readBufSize) {
		readBufSize = 0x24C0;
		if (pthread_mutex_trylock(&hdpMutex) == 0) {
			pthread_cond_signal(&hdpWriteCond);
			pthread_mutex_unlock(&hdpMutex);
		}
	}
}

/* Sets startTime from the CD frames played, and the time of the playback to the same. */
#define SET_TIME(frames) \
	gHdpCommon.startTime.min = itob((frames) / CD_FRAMES / CD_SECS); \
	gHdpCommon.startTime.sec = itob((frames) / CD_FRAMES % CD_SECS); \
	gHdpCommon.startTime.frame = itob((frames) % CD_FRAMES); \
	gHdpCommon.time.min = gHdpCommon.startTime.min; \
	gHdpCommon.time.sec = gHdpCommon.startTime.sec; \
	gHdpCommon.time.frame = gHdpCommon.startTime.frame

/* Feeds the DSP writer with the next block of the track: an eighth of a decoded MQT block at a time, or a block
   of the PCM file. At the end of the file closes it and moves to the next track. */
static void hdpFileRead(void)
{
	static int at3loop = 1;    /* the next eighth of the decoded block */
	static unsigned char *ptr; /* the next block in the read buffer */
	unsigned int len;
	int free;
	int size;
	int ret;
	int blocks;
	int color; /* the color of a list of favorites, 0 for a folder */

	if (sMqtOpenFlag != 0) {
		ret = dspGetFreeBuffer();
		size = at3blocksize / 8;
		if (size < ret) {
			if (at3rest > 0) {
				iPos += size;
				gHdpCommon.position = iPos / CD_FRAMESIZE_RAW;
				SET_TIME(gHdpCommon.position);
				dspWriteBuffer(outbuf + size * at3loop, size);
				at3rest -= size;
				at3loop = at3rest <= 0 ? 1 : at3loop + 1;
			} else {
				len = at3blocksize;
				if (sMqtms != 0) {
					ret = MQTtoPCMProgress(1, sMqtms, outbuf, &len);
					at3rest = len - len / 8;
					iPos = sMqtms * 176 + len / 8;
				} else {
					ret = MQTtoPCMProgress(0, 0, outbuf, &len);
					at3rest = len - len / 8;
					iPos += len / 8;
				}
				sMqtms = 0;
				gHdpCommon.position = iPos / CD_FRAMESIZE_RAW;
				SET_TIME(gHdpCommon.position);
				dspWriteBuffer(outbuf, len / 8);
				if (ret != 0 || len == 0) {
					hdpFileClose();
					gHdpCommon.playIndex++;
				}
			}
		}
	} else {
		blocks = readBlockSize;
		if (nread == 0) {
			isize = read(gHdpCommon.fd, gHdpCommon.readBuf, readBufSize * blocks);
			iblock = isize / readBufSize;
			ptr = gHdpCommon.readBuf;
		}
		if (isize > readBufSize) {
			gHdpCommon.readSize = readBufSize;
			isize -= readBufSize;
		} else {
			gHdpCommon.readSize = isize;
		}
		gHdpCommon.position =
		    (lseek(gHdpCommon.fd, 0, SEEK_CUR) - ((iblock - nread) * readBufSize + readBufSize))
		    / CD_FRAMESIZE_RAW;
		nread++;
		totalnread++;
		if (nread == blocks)
			nread = 0;
		SET_TIME(gHdpCommon.position);
		if (gHdpCommon.readSize != readBufSize) {
			/* The end of the file. */
			hdpFileClose();
			if (gHdpCommon.playMode == 0) {
				gHdpCommon.playIndex++;
			} else if (gHdpCommon.playMode == 4 || gHdpCommon.playMode == 1) {
				/* the play index stays where it is */
			} else if (gHdpCommon.playMode == 2) {
				if (++gHdpCommon.playIndex == gHdpCommon.tocNum)
					gHdpCommon.playIndex = 1;
			}
			color = gHdpCommon.favorite;
			if (color != 0)
				gHdpCommon.favorite = color;
			else
				free = 0;
		}
		free = dspGetFreeBuffer();
		size = dspGetBufferSize();
		if (free < dspGetBufferSize() / 4) {
			dspCondSignal();
			pthread_mutex_lock(&hdpMutex);
			pthread_cond_wait(&hdpWriteCond, &hdpMutex);
			pthread_mutex_unlock(&hdpMutex);
		}
		dspWriteBuffer(ptr, gHdpCommon.readSize);
		ptr += gHdpCommon.readSize;
	}
}

static int Playfunction(void)
{
	if (gHdpCommon.threadState != HDP_STATE_PLAY) {
		gHdpCommon.nowTime.track = gHdpCommon.startTime.track;
		gHdpCommon.nowTime.min = gHdpCommon.time.min;
		gHdpCommon.nowTime.sec = gHdpCommon.time.sec;
		gHdpCommon.nowTime.frame = gHdpCommon.time.frame;
		gHdpCommon.nowStartTime.track = gHdpCommon.startTime.track;
		gHdpCommon.nowStartTime.min = gHdpCommon.startTime.min;
		gHdpCommon.nowStartTime.sec = gHdpCommon.startTime.sec;
		gHdpCommon.nowStartTime.frame = gHdpCommon.startTime.frame;
	}
	gHdpCommon.threadState = HDP_STATE_PLAY;
	gHdpCommon.status = HDP_STATE_NONE;
	return 1;
}

static int StopFunction(int mode)
{
	isize = 0;
	nread = 0;
	totalnread = 0;
	pthread_mutex_lock(&hdpMutex);
	pthread_cond_signal(&hdpWriteCond);
	pthread_mutex_unlock(&hdpMutex);
	if (gHdpCommon.threadState == HDP_STATE_PLAY) {
		if (gHdpCommon.volumeSet == 1)
			gHdpCommon.volumeSet = 0;
		if ((mode == 2 && gHdpCommon.playMode == 4) || gHdpCommon.playIndex >= gHdpCommon.tocNum) {
			pthread_mutex_lock(&hdpMutex);
			pthread_cond_wait(&hdpStatusCond, &hdpMutex);
			pthread_mutex_unlock(&hdpMutex);
			dspWriteBufferReset();
		}
		hdpSetDigitalOutDemute(0);
		hdpDataClear();
		if (mode == 0)
			hdpFileClose();
		if (gHdpCommon.streamStarted == 1) {
			hdpSetDigitalOutDemute(0);
			gHdpCommon.streamStarted = 0;
		}
		if (gHdpCommon.position > 0)
			sSeekPoint = gHdpCommon.position;
	} else {
		sSeekPoint = -1;
	}
	gHdpCommon.position = 0;
	return 1;
}

/* Carries out the play status: returns 1 to go on reading commands. */
static int StatusControl(int *step, int *mode)
{
	static int pausemode = 0;
	int ret;
	int sec;
	int cur;
	int track;
	unsigned int pos;
	unsigned int size;
	unsigned int frames;

	ret = 0;
	switch (gHdpCommon.status) {
	case HDP_STATE_NONE:
		if (gHdpCommon.threadState == HDP_STATE_PLAY) {
			if (gHdpCommon.search == HDP_STATE_NONE)
				ret = 1;
			else
				gHdpCommon.status = gHdpCommon.search;
		}
		break;
	case HDP_STATE_PLAY:
		Playfunction();
		*mode = 2;
		if (pausemode) {
			*step = 1;
			if (sSeekPoint >= 0) {
				lseek(gHdpCommon.fd, sSeekPoint * CD_FRAMESIZE_RAW, SEEK_SET);
				sSeekPoint = -1;
			}
			pausemode = 0;
		} else {
			*step = 0;
		}
		ret = 1;
		break;
	case HDP_STATE_PAUSE:
		if (pausemode == 0 || pausemode == 2) {
			pausemode = 1;
			if (StopFunction(1) == 0)
				break;
		} else {
			pausemode = 0;
		}
		gHdpCommon.subStatus = 0;
		gHdpCommon.threadState = HDP_STATE_PAUSE;
		gHdpCommon.status = HDP_STATE_NONE;
		*step = 0;
		break;
	case HDP_STATE_STOP:
		pausemode = 0;
		isize = 0;
		nread = 0;
		totalnread = 0;
		if (StopFunction(*step == 5 ? 2 : 0)) {
			gHdpCommon.subStatus = 0;
			gHdpCommon.threadState = HDP_STATE_STOP;
			gHdpCommon.status = HDP_STATE_NONE;
			gHdpCommon.time.sec = 0;
			gHdpCommon.time.min = 0;
			gHdpCommon.time.frame = 0;
			gHdpCommon.startTime.min = 0;
			gHdpCommon.startTime.sec = 0;
			gHdpCommon.startTime.frame = 0;
			gHdpCommon.index = 1;
			*step = 0;
		}
		break;
	case HDP_STATE_FORWARD:
		pausemode = 2;
		isize = 0;
		nread = 0;
		if (gHdpCommon.threadState == HDP_STATE_PLAY) {
			if (gHdpCommon.searchPos != -1) {
				if (gHdpCommon.searchPos == 0) {
					if (sMqtOpenFlag)
						gHdpCommon.searchPos = gHdpCommon.position;
					else
						gHdpCommon.searchPos =
						    lseek(gHdpCommon.fd, 0, SEEK_CUR) / CD_FRAMESIZE_RAW;
				}
				if ((int)gHdpCommon.trackSize > gHdpCommon.searchPos + CD_FRAMES) {
					gHdpCommon.searchPos += CD_FRAMES;
					gHdpCommon.status = HDP_STATE_NONE;
					if (gHdpCommon.volumeSet == 1)
						gHdpCommon.volumeSet = 0;
				} else {
					gHdpCommon.searchPos = -1;
				}
			}
			*mode = 3;
		}
		if (gHdpCommon.searchPos == -1) {
			ret = 1;
			break;
		}
		sec = btoi(gHdpCommon.startTime.min) * CD_SECS + btoi(gHdpCommon.startTime.sec) + 1;
		gHdpCommon.startTime.min = itob(sec / CD_SECS);
		gHdpCommon.startTime.sec = itob(sec % CD_SECS);
		if (hdpGetTocInfNum(gHdpCommon.playIndex) == -1) {
			gHdpCommon.error = CDP_ERROR_NO_TRACK;
			if (gHdpCommon.commandId != -1)
				hdpSetCommandResult(gHdpCommon.commandId, -1);
			gHdpCommon.status = HDP_STATE_STOP;
			gHdpCommon.subStatus = 1;
			break;
		}
		GetTimeFlag = 0;
		if (gHdpCommon.index != 0) {
			sec = btoi(gHdpCommon.time.min) * CD_SECS + btoi(gHdpCommon.time.sec) + 1;
			gHdpCommon.time.min = itob(sec / CD_SECS);
			gHdpCommon.time.sec = itob(sec % CD_SECS);
			frames =
			    (btoi(gHdpCommon.startTime.min) * CD_SECS + btoi(gHdpCommon.startTime.sec)) * CD_FRAMES;
			pos = (frames + btoi(gHdpCommon.startTime.frame)) * CD_FRAMESIZE_RAW;
			if (sMqtOpenFlag) {
				size = gHdpCommon.position;
			} else {
				cur = lseek(gHdpCommon.fd, 0, SEEK_CUR);
				size = lseek(gHdpCommon.fd, 0, SEEK_END);
				lseek(gHdpCommon.fd, cur, SEEK_SET);
			}
			if (size < pos) {
				if (gHdpCommon.listMode == HDP_LIST_PROGRAM
				    || gHdpCommon.listMode == HDP_LIST_SHUFFLE) {
					GetTimeFlag = ret = 1;
				} else {
					switch (gHdpCommon.playMode) {
					case 1:
						gHdpCommon.status = HDP_STATE_STOP;
						gHdpCommon.subStatus = 1;
						hdpSetCommandInnerQueue(HDP_TYPE_PLAY, HDP_CMD_PLAY,
						    gHdpCommon.playIndex + 1);
						break;
					case 0:
						GetTimeFlag = 1;
						break;
					case 2:
						GetTimeFlag = 1;
						break;
					}
				}
			}
		} else {
			GetTimeFlag = ret = 1;
		}
		ret = 1;
		break;
	case HDP_STATE_REWIND:
		pausemode = 2;
		isize = 0;
		nread = 0;
		if (gHdpCommon.threadState == HDP_STATE_PLAY) {
			if (gHdpCommon.searchPos != -1) {
				if (gHdpCommon.searchPos == 0) {
					if (sMqtOpenFlag)
						gHdpCommon.searchPos = gHdpCommon.position;
					else
						gHdpCommon.searchPos =
						    lseek(gHdpCommon.fd, 0, SEEK_CUR) / CD_FRAMESIZE_RAW;
				}
				if (gHdpCommon.searchPos - CD_FRAMES > 0) {
					gHdpCommon.searchPos -= CD_FRAMES;
					gHdpCommon.status = HDP_STATE_NONE;
					if (gHdpCommon.volumeSet == 1)
						gHdpCommon.volumeSet = 0;
				} else {
					gHdpCommon.searchPos = -1;
				}
			}
			*mode = 3;
		}
		sec = btoi(gHdpCommon.startTime.min) * CD_SECS + btoi(gHdpCommon.startTime.sec) - 1;
		gHdpCommon.startTime.min = itob(sec / CD_SECS);
		gHdpCommon.startTime.sec = itob(sec % CD_SECS);
		if (gHdpCommon.index != 0) {
			if (gHdpCommon.searchPos == -1) {
				sec = 0;
			} else {
				sec = btoi(gHdpCommon.time.min) * CD_SECS + btoi(gHdpCommon.time.sec) - 1;
				if (sec < 0)
					sec = 0;
			}
			gHdpCommon.time.min = itob(sec / CD_SECS);
			gHdpCommon.time.sec = itob(sec % CD_SECS);
			GetTimeFlag = 0;
			if (sec < 0) {
				track = gHdpCommon.playList[gHdpCommon.playIndex];
				hdpGetTocInfNum(gHdpCommon.playIndex);
				if (track != 0) {
					frames =
					    (btoi(gHdpCommon.startTime.min) * CD_SECS + btoi(gHdpCommon.startTime.sec))
					    * CD_FRAMES;
					gHdpCommon.time.track = track;
					frames /= CD_FRAMES;
					gHdpCommon.time.min = itob(frames / CD_SECS);
					gHdpCommon.time.sec = itob(frames % CD_SECS);
				}
			}
		} else {
			GetTimeFlag = ret = 1;
		}
		ret = 1;
		break;
	}
	return ret;
}

void hdpDataClear(void)
{
	if (gHdpCommon.readBuf == NULL)
		gHdpCommon.readBuf = outbuf;
	memset(gHdpCommon.readBuf, 0, readBufSize);
	dspWriteBufferResetZero(DSP_RESET_FADEOUT);
}

void *_HddPlayTh(void *arg)
{
	static int iOldSubStatus = 0;
	int step;
	int mode;
	int command;
	int end;
	int busy;
	int ret;

	step = 0;
	busy = 0;
	v = 0;
	GetTimeFlag = 0;
	if (gHdpCommon.readBuf == NULL) {
		gHdpCommon.readBuf = outbuf;
		readBlockSize = sizeof(outbuf) / readBufSize;
	}
	for (;;) {
		end = gHdpCommon.exit;
		while (end == 0) {
			command = hdpGetPlayerCommand();
			end = gHdpCommon.exit;
			if (StatusControl(&step, &mode) != 0) {
				busy = 1;
				break;
			}
			pthread_mutex_lock(&hdpMutex);
			end = gHdpCommon.exit;
			pthread_mutex_unlock(&hdpMutex);
			if (end == 0 && command == 0) {
				pthread_mutex_lock(&hdpMutex);
				pthread_cond_wait(&hdpStatusCond, &hdpMutex);
				pthread_mutex_unlock(&hdpMutex);
				if (busy == 0)
					usleep(10000);
				busy = 0;
			}
		}
		if (end)
			break;
		if (mode == 2) {
			switch (step) {
			case 0:
				gHdpCommon.streamStarted = 1;
				hdpFileClose();
				if (hdpFileOpen(1) == 1) {
					gHdpCommon.subStatus = 0;
					hdpSetCommandInnerQueue(HDP_TYPE_PLAY, HDP_CMD_STOP, 0);
					break;
				}
				step++;
				break;
			case 1:
				gHdpCommon.subStatus = 0;
				step++;
				break;
			case 2:
				hdpFileRead();
				dspWriteBufferResetZero(DSP_RESET_FADEIN);
				step++;
				break;
			case 3:
				if (gHdpCommon.volumeSet == 0) {
					hdpSetMasterVolume(3, gHdpCommon.volume);
					gHdpCommon.volumeSet = 1;
				}
				if (gHdpCommon.digitalOut == 0) {
					hdpSetDigitalOutput(1);
					gHdpCommon.digitalOut = 1;
				}
				step++;
				break;
			case 4:
				ret = hdpFileOpen(0);
				if (ret == 1) {
					hdpSetCommandInnerQueue(HDP_TYPE_PLAY, HDP_CMD_STOP, 0);
				} else if (ret == 2 && gHdpCommon.playMode == 4) {
					step++;
					gHdpCommon.playIndex = gHdpCommon.tocNum;
				} else {
					hdpFileRead();
				}
				break;
			}
		}
		if (mode == 3) {
			if (gHdpCommon.search == HDP_STATE_FORWARD || gHdpCommon.search == HDP_STATE_REWIND
			    || iOldSubStatus == HDP_STATE_FORWARD || iOldSubStatus == HDP_STATE_REWIND) {
				if (sMqtOpenFlag) {
					sMqtms = gHdpCommon.searchPos * 13;
					gHdpCommon.position = gHdpCommon.searchPos;
				} else {
					if (gHdpCommon.searchPos != -1)
						lseek(gHdpCommon.fd, gHdpCommon.searchPos * CD_FRAMESIZE_RAW, SEEK_SET);
					else if (gHdpCommon.search == HDP_STATE_FORWARD
					    || iOldSubStatus == HDP_STATE_FORWARD)
						lseek(gHdpCommon.fd, 0, SEEK_END);
					else
						lseek(gHdpCommon.fd, 0, SEEK_SET);
					gHdpCommon.position = lseek(gHdpCommon.fd, 0, SEEK_CUR) / CD_FRAMESIZE_RAW;
				}
			}
			iOldSubStatus = gHdpCommon.search;
			if (gHdpCommon.search == HDP_STATE_NONE) {
				iOldSubStatus = HDP_STATE_NONE;
				at3rest = 0;
				if (step >= 4) {
					gHdpCommon.threadState = HDP_STATE_PLAY;
					gHdpCommon.status = HDP_STATE_NONE;
					step = 2;
					mode = 2;
					v = 0;
					gHdpCommon.subStatus = 0;
				} else {
					gHdpCommon.status = HDP_STATE_PLAY;
				}
				gHdpCommon.nowTime.min = gHdpCommon.time.min;
				gHdpCommon.nowTime.sec = gHdpCommon.time.sec;
				gHdpCommon.nowTime.frame = gHdpCommon.time.frame;
				gHdpCommon.searchPos = 0;
			}
			GetTimeFlag = 0;
		}
	}
	pthread_mutex_lock(&hdpMutex);
	gHdpCommon.exit = 2;
	pthread_mutex_unlock(&hdpMutex);
}

void hdpPlayThreadEnd(void)
{
	pthread_mutex_lock(&hdpMutex);
	pthread_cond_signal(&hdpWriteCond);
	pthread_mutex_unlock(&hdpMutex);
	if (gHdpCommon.threadState == HDP_STATE_PLAY)
		hdpSetCommandInnerQueue(HDP_TYPE_PLAY, HDP_CMD_STOP, 0);
	pthread_mutex_lock(&hdpMutex);
	gHdpCommon.exit = 1;
	pthread_mutex_unlock(&hdpMutex);
}

/* The compression thread: when woken up, scans the folders of the jukebox for tracks still in PCM and has the
   player compress them (command 65), one at a time. */
void _HddCompTh(void *arg)
{
	static int no_dir; /* the entries of dirs */
	char contents[] = "/opt2/MusicCh/contents";
	char dir[1040];
	struct dirent **dirs;
	struct dirent **files;
	struct dirent *ent;
	DIR *dp;
	int i;
	int j;
	int n;
	int track;
	int wait;

	hdpCompInit();
	for (;;) {
		stCompStatus.busy = 0;
		pthread_mutex_lock(&hdpCompMutex);
		pthread_cond_wait(&hdpCompCond, &hdpCompMutex);
		pthread_mutex_unlock(&hdpCompMutex);
		if (stCompStatus.exit == 1)
			break;
		if (stCompStatus.exit == -1)
			continue;
		if (stCompStatus.exit == 0) {
			/* Wait for the OpenMG library. */
			wait = 0;
			while (gHdpCommon.omgState != 1) {
				usleep(100);
				if (++wait > 1000)
					goto end;
				if (stCompStatus.exit == 1)
					goto end;
			}
		}
		HDP_DPRINTF(("_HddCompTh: scanning %s\n", contents));
		if ((no_dir = dbSalvageDirectories(contents, &dirs)) <= 0)
			continue;
		for (i = 2; i < no_dir && stCompStatus.exit == 0; i++) {
			sprintf(dir, "%s/%s", contents, dirs[i]->d_name);
			n = dbSalvageDirectories(dir, &files);
			for (j = 2; j < n && stCompStatus.exit == 0; j++) {
				sprintf(stCompStatus.path, "%s/%s", dir, files[j]->d_name);
				if ((dp = opendir(stCompStatus.path)) != NULL) {
					while ((ent = readdir(dp)) != NULL && stCompStatus.exit == 0) {
						if (strncmp(ent->d_name, ".", 1) == 0)
							continue;
						if ((track = hdpCheckPcm(ent)) <= 0)
							continue;
						stCompStatus.track = track;
						stCompStatus.busy = 1;
						if (hdpSetPlayCommand(HDP_CMD_COMPRESS, track) == HDP_ERR_QUEUE) {
							stCompStatus.busy = 0;
							continue;
						}
						for (;;) {
							if (stCompStatus.exit != 0) {
								gHdpCommon.pdStatus = 1;
								break;
							}
							if (gHdpCommon.pdStatus < 0)
								break;
							usleep(100);
							if (stCompStatus.busy == 0)
								break;
						}
					}
				}
				closedir(dp);
			}
			for (j = 0; j < n; j++)
				free(files[j]);
			free(files);
		}
		for (i = 0; i < no_dir; i++)
			free(dirs[i]);
		free(dirs);
	}
end:
	stCompStatus.running = 0;
}

/* The track number of a PCM file name ".../trackNN.pcm", -1 for any other file. */
/* The number of a track file trackNN.pcm, or -1 for any other file. */
int hdpCheckPcm(struct dirent *ent)
{
	char buf[16];
	int track;

	if (strncmp(ent->d_name, "track", 5) != 0)
		return -1;
	strncpy(buf, ent->d_name + 5, 2);
	track = atoi(buf);
	if (strstr(ent->d_name + 5, "pcm") == NULL)
		return -1;
	return track;
}

int hdpCompInit(void)
{
	stCompStatus.running = 1;
	stCompStatus.track = 1;
	stCompStatus.exit = -1;
	gHdpCommon.compressing = 0;
	return 0;
}
