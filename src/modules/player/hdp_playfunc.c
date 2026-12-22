/* The player thread's side of the HDD player: the track list from the jukebox database and the commands of the
   front end, with an inner queue for the commands the player gives itself. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include "lib/ccc.h"
#include "lib/scepfsd.h"
#include "cdp_common.h"
#include "hdp_common.h"
#include "dsp_write.h"
#include "libdatabase.h"
#include "omgFunc.h"

/* The open flags and the ioctls of the PFS driver used here. */
#define SCE_RDONLY 0x0001
#define SCE_RDWR   0x0003
#define SCE_CREAT  0x0200
#define HIOCADDSUB 0x6801 /* add a piece to the partition */
#define HIOCNSUB   0x6803 /* the number of pieces of the partition */

static HDP_COMMAND_QUEUE *Queue = NULL; /* the inner queue */

/* Opens the OpenMG library if it is closed, closes it if it is open. */
static void OpenMGXInit(void)
{
	if (gHdpCommon.omgState == -1 || gHdpCommon.omgState == 0) {
		gHdpCommon.omgState = -1;
		if (omgInit() != 0)
			gHdpCommon.omgState = 0;
		else
			gHdpCommon.omgState = 1;
	} else {
		gHdpCommon.omgState = -1;
		omgExit();
		gHdpCommon.omgState = 0;
	}
}

/* Makes the partition hdd0:__linux.<part> (fpwd and upwd are its passwords, size the size of each piece) with
   count pieces, unless it is already there (mode 0) or after removing it (mode 2), and formats it reiserfs.
   Returns 1 for bad arguments, 0 if the partition was already there, -1 on an error. */
static int MakePartition(int part, char *size, int count, char *fpwd, char *upwd, int mode)
{
	int fds[2];
	char name[128];
	int fd;
	int n;
	int pid;

	n = 0;
	if (strlen(size) > 4)
		return 1;
	if (strlen(fpwd) > 8)
		return 1;
	if (strlen(upwd) > 8)
		return 1;
	if (part < 7)
		return 1;
	sprintf(name, "hdd0:__linux.%d", part);
	if ((fd = scepfsOpen(name, SCE_RDONLY)) >= 0) {
		if ((n = scepfsIoctl2(fd, HIOCNSUB, NULL, 0, NULL, 0)) < 0)
			return -1;
		scepfsClose(fd);
		if (mode == 0 && n == count)
			return 0;
		if (mode == 2)
			scepfsRemove(name);
	}
	sprintf(name, "hdd0:__linux.%d,%s,%s,%s,REISER", part, fpwd, upwd, size);
	if ((fd = scepfsOpen(name, SCE_CREAT | SCE_RDWR)) < 0)
		return -1;
	for (; n < count; n++) {
		if (scepfsIoctl2(fd, HIOCADDSUB, size, strlen(size) + 1, NULL, 0) < 0) {
			scepfsClose(fd);
			sprintf(name, "hdd0:__linux.%d", part);
			scepfsRemove(name);
			return -1;
		}
	}
	scepfsClose(fd);
	fd = open("/dev/hda", O_RDWR);
	ioctl(fd, BLKRRPART, 0); /* reread the partition table */
	close(fd);
	if (pipe(fds) < 0)
		return -1;
	if ((pid = fork()) < 0)
		return -1;
	if (pid == 0) {
		dup2(fds[0], 0);
		close(fds[1]);
		sprintf(name, "/dev/hda%d", part);
		execl("/sbin/mkreiserfs", "/sbin/mkreiserfs", "-q", name, NULL);
	} else {
		char answer[] = "y\n"; /* to the question of mkreiserfs */
		int status;

		close(fds[0]);
		write(fds[1], answer, strlen(answer));
		waitpid(pid, &status, 0);
	}
	close(fds[0]);
	close(fds[1]);
	return n + 1;
}

/* Reads the tracks of the folder (or of the favorites of a color) from the jukebox database: the play list, the
   table of contents and the total size. */
void hdpSetTocData(void)
{
	static unsigned int prevTrackNum = 0; /* the entries playList and toc have room for */
	char value[16];
	char favorite[2048];
	char condition[2048];
	unsigned int i;

	if (gHdpCommon.favorite != 0) {
		sprintf(favorite,
		    "scei_jukebox.url = scei_jukebox_favorite_color.url AND favorite = %d ORDER BY entrydate ASC",
		    gHdpCommon.favorite);
		gHdpCommon.tocNum = database_method("scei_jukebox,scei_jukebox_favorite_color", "SELECT",
		    "trackno,songname2,artistname2,length,scei_jukebox.url,datasize,"
		    "format,usagerule,songname,artistname",
		    favorite);
	} else {
		if (strlen(gHdpCommon.url) == 0)
			return;
		sprintf(condition, "format != -1 and url like '%s%%' order by trackno asc", gHdpCommon.url);
		gHdpCommon.tocNum = database_method("scei_jukebox", "SELECT",
		    "trackno,songname2,artistname2,length,url,datasize,format,usagerule,songname,artistname",
		    condition);
	}
	gHdpCommon.playEnd = 0;
	if (prevTrackNum < gHdpCommon.tocNum) {
		if (gHdpCommon.playList != NULL)
			free(gHdpCommon.playList);
		if ((gHdpCommon.playList = malloc((gHdpCommon.tocNum + 1) * sizeof(int))) == NULL)
			return;
	}
	for (i = 0; i < gHdpCommon.tocNum; i++) {
		if (gHdpCommon.favorite != 0) {
			gHdpCommon.playList[i] = i + 1;
		} else {
			database_getvalue(value, sizeof(value), i, 0);
			gHdpCommon.playList[i] = atoi(value);
		}
	}
	if (prevTrackNum < gHdpCommon.tocNum) {
		if (gHdpCommon.toc != NULL)
			free(gHdpCommon.toc);
		if ((gHdpCommon.toc = malloc(gHdpCommon.tocNum * sizeof(HDP_TOC))) == NULL)
			return;
	}
	for (i = 0; i < gHdpCommon.tocNum; i++) {
		if (gHdpCommon.favorite != 0) {
			gHdpCommon.toc[i].track = i + 1;
		} else {
			database_getvalue(value, sizeof(value), i, 0);
			gHdpCommon.toc[i].track = atoi(value);
		}
	}
	gHdpCommon.trackSize = 0;
	for (i = 0; i < gHdpCommon.tocNum; i++) {
		if (gHdpCommon.favorite != 0) {
			database_getvalue(value, sizeof(value), i, 5);
			gHdpCommon.toc[i].size = atoi(value) / CD_FRAMESIZE_RAW;
		} else {
			database_getvalue(value, sizeof(value), i, 5);
			gHdpCommon.toc[i].size = atoi(value) / CD_FRAMESIZE_RAW;
		}
		gHdpCommon.trackSize += gHdpCommon.toc[i].size;
	}
	prevTrackNum = gHdpCommon.playEnd;
}

int hdpStatsInit(void)
{
	gHdpCommon.status = HDP_STATE_NONE;
	gHdpCommon.subStatus = 0;
	gHdpCommon.commandId = 0;
	gHdpCommon.unk_0010 = 0;
	gHdpCommon.threadState = HDP_STATE_STOP;
	gHdpCommon.search = HDP_STATE_NONE;
	gHdpCommon.listMode = HDP_LIST_FOLDER;
	gHdpCommon.playMode = 0;
	gHdpCommon.playTimeMode = 0;
	gHdpCommon.playList = NULL;
	gHdpCommon.playIndex = 0;
	gHdpCommon.playEnd = 0;
	gHdpCommon.time.track = 0;
	gHdpCommon.time.min = 0;
	gHdpCommon.time.sec = 0;
	gHdpCommon.time.frame = 0;
	gHdpCommon.startTime.track = 0;
	gHdpCommon.startTime.min = 0;
	gHdpCommon.startTime.sec = 0;
	gHdpCommon.startTime.frame = 0;
	gHdpCommon.index = 1;
	gHdpCommon.tocNum = 0;
	gHdpCommon.toc = NULL;
	gHdpCommon.volumeSet = 0;
	gHdpCommon.error = 0;
	gHdpCommon.unk_0058 = 0;
	gHdpCommon.digitalOut = 1;
	gHdpCommon.streamStarted = 0;
	gHdpCommon.spdifMode = 2;
	gHdpCommon.unk_005C = 0;
	gHdpCommon.volume = 0;
	gHdpCommon.unk_0064 = 0;
	gHdpCommon.unk_0068 = 0;
	gHdpCommon.unk_006C = 0;
	gHdpCommon.fp = NULL;
	gHdpCommon.fd = -1;
	gHdpCommon.quality = 0;
	gHdpCommon.pdStep = 1;
	gHdpCommon.pdStatus = 0;
	gHdpCommon.url[0] = '\0';
	gHdpCommon.favorite = 0;
	gHdpCommon.area = 2;
	if (gHdpCommon.omgState == 1) {
		omgExit();
		gHdpCommon.omgState = 0;
	}
	return 0;
}

/* Takes the next command, from the inner queue first, and carries it out. Returns 0 if there was none. */
int hdpGetPlayerCommand(void)
{
	static int errflag = 0; /* the previous command has not reported its result yet */
	HDP_COMMAND command;
	int id;

	if (gHdpCommon.subStatus == 1)
		return 0;
	if (errflag == 1) {
		if (gHdpCommon.commandId != -1 && gHdpCommon.error == 0)
			hdpSetCommandResult(gHdpCommon.commandId, 0);
		errflag = 0;
	}
	if ((id = hdpGetCommandInnerQueue(&command)) == -1) {
		if ((id = hdpCommandQueueGet(&command)) == -1)
			return 0;
		gHdpCommon.commandId = id;
	} else {
		gHdpCommon.commandId = -1;
	}
	gHdpCommon.error = 0;
	errflag = 1;
	switch (command.type) {
	case HDP_TYPE_PLAY:
		hdpBasicCommandDivision(command);
		break;
	case HDP_TYPE_PLAYMODE:
		hdpPlayModeDivision(command);
		break;
	case HDP_TYPE_REPEATMODE:
		gHdpCommon.playMode = command.command;
		break;
	case HDP_TYPE_PLAYTIMEMODE:
		gHdpCommon.playTimeMode = command.command;
		break;
	case HDP_TYPE_SPECIAL:
		hdpSpecialCommandDivision(command);
		break;
	}
	return 1;
}

void hdpPlayModeDivision(HDP_COMMAND command)
{
	if (gHdpCommon.threadState == HDP_STATE_PLAY)
		hdpSetCommandInnerQueue(HDP_TYPE_PLAY, HDP_CMD_STOP, 0);
	switch (command.command) {
	case HDP_LIST_FOLDER:
		if (gHdpCommon.listMode == HDP_LIST_FOLDER)
			return;
		hdpSetCommandInnerQueue(HDP_TYPE_PLAY, HDP_CMD_LIST_TOC, 0);
		break;
	case HDP_LIST_PROGRAM:
		if (gHdpCommon.listMode == HDP_LIST_PROGRAM)
			return;
		hdpSetCommandInnerQueue(HDP_TYPE_PLAY, HDP_CMD_PROGRAM_CLEAR, 0);
		break;
	case HDP_LIST_SHUFFLE:
		SetTocToPlayListOfShuffle();
		break;
	}
	gHdpCommon.listMode = command.command;
}

/* Carries out a player command: play, stop, pause, the moves in the play list and the editing of the program, the
   compression of the tracks to OpenMG and their exchange with a portable device. */
void hdpBasicCommandDivision(HDP_COMMAND command)
{
	FILE *fp[2]; /* only fp[0] is used; the array is part of the layout */
	struct stat st;
	char path[1024];
	char buf[1024];
	char path2[1024];
	char buf2[1024];
	PD_TRACK_NAME info;
	int i;
	int fd;

	if (gHdpCommon.search != HDP_STATE_NONE
	    && !(command.command == HDP_CMD_FORWARD || command.command == HDP_CMD_REWIND))
		gHdpCommon.search = HDP_STATE_NONE;
	switch (command.command) {
	case HDP_CMD_PLAY:
		if (gHdpCommon.threadState == HDP_STATE_PLAY)
			break;
		gHdpCommon.status = HDP_STATE_PLAY;
		if (gHdpCommon.threadState == HDP_STATE_PAUSE) {
			gHdpCommon.subStatus = 1;
			hdpStartPlay(0, 1);
			break;
		}
		if (command.param != 0) {
			gHdpCommon.playIndex = command.param - 1;
			gHdpCommon.time.track = gHdpCommon.playList[gHdpCommon.playIndex];
		} else {
			gHdpCommon.playIndex = 0;
			gHdpCommon.time.track = gHdpCommon.playList[gHdpCommon.playIndex];
		}
		i = hdpGetTocInfNum(gHdpCommon.playIndex);
		if (i != -1) {
			gHdpCommon.status = HDP_STATE_PLAY;
			gHdpCommon.subStatus = 1;
			gHdpCommon.time.track = gHdpCommon.playIndex + 1;
			hdpStartPlay(i, 0);
		} else {
			gHdpCommon.error = CDP_ERROR_NO_TRACK;
			if (gHdpCommon.commandId != -1)
				hdpSetCommandResult(gHdpCommon.commandId, -1);
			gHdpCommon.status = HDP_STATE_STOP;
			gHdpCommon.time.track = 1;
		}
		break;
	case HDP_CMD_STOP:
		if (gHdpCommon.threadState == HDP_STATE_STOP)
			break;
		gHdpCommon.status = HDP_STATE_STOP;
		if (gHdpCommon.threadState == HDP_STATE_PLAY) {
			gHdpCommon.subStatus = 1;
			break;
		}
		gHdpCommon.threadState = HDP_STATE_STOP;
		gHdpCommon.time.sec = 0;
		gHdpCommon.time.min = 0;
		gHdpCommon.time.frame = 0;
		gHdpCommon.startTime.min = 0;
		gHdpCommon.startTime.sec = 0;
		gHdpCommon.startTime.frame = 0;
		gHdpCommon.index = 1;
		break;
	case HDP_CMD_PAUSE:
		if (gHdpCommon.threadState == HDP_STATE_PLAY || gHdpCommon.threadState == HDP_STATE_PAUSE) {
			if (gHdpCommon.threadState != HDP_STATE_PAUSE) {
				gHdpCommon.status = HDP_STATE_PAUSE;
				if (gHdpCommon.threadState == HDP_STATE_PLAY)
					gHdpCommon.subStatus = 1;
				else
					gHdpCommon.threadState = HDP_STATE_STOP;
			} else {
				gHdpCommon.status = HDP_STATE_PLAY;
				gHdpCommon.subStatus = 1;
				hdpStartPlay(0, 1);
			}
		}
		break;
	case HDP_CMD_FORWARD:
		if (gHdpCommon.search != HDP_STATE_FORWARD && gHdpCommon.threadState == HDP_STATE_PLAY) {
			gHdpCommon.status = HDP_STATE_FORWARD;
			gHdpCommon.search = HDP_STATE_FORWARD;
			dspWriteBufferResetZero(DSP_RESET_FADEOUT);
		}
		if (gHdpCommon.searchPos == -1)
			gHdpCommon.searchPos = 0;
		break;
	case HDP_CMD_REWIND:
		if (gHdpCommon.search != HDP_STATE_REWIND && gHdpCommon.threadState == HDP_STATE_PLAY) {
			gHdpCommon.status = HDP_STATE_REWIND;
			gHdpCommon.search = HDP_STATE_REWIND;
			dspWriteBufferResetZero(DSP_RESET_FADEOUT);
		}
		if (gHdpCommon.searchPos == -1)
			gHdpCommon.searchPos = 0;
		break;
	case HDP_CMD_NEXT:
		if (gHdpCommon.playIndex < gHdpCommon.playEnd - 1)
			gHdpCommon.playIndex++;
		gHdpCommon.time.track = gHdpCommon.playList[gHdpCommon.playIndex];
		if (gHdpCommon.threadState == HDP_STATE_PLAY) {
			hdpSetCommandInnerQueue(HDP_TYPE_PLAY, HDP_CMD_STOP, 0);
			hdpSetCommandInnerQueue(HDP_TYPE_PLAY, HDP_CMD_PLAY, gHdpCommon.playIndex + 1);
		} else if (gHdpCommon.threadState == HDP_STATE_PAUSE) {
			gHdpCommon.time.sec = 0;
			gHdpCommon.time.min = 0;
			gHdpCommon.time.frame = 0;
			gHdpCommon.startTime.track = 0xFF;
		}
		break;
	case HDP_CMD_PREV:
		if (gHdpCommon.playIndex > 0) {
			if (gHdpCommon.threadState == HDP_STATE_PLAY) {
				if (gHdpCommon.time.sec < 3)
					gHdpCommon.playIndex--;
			} else if (gHdpCommon.threadState == HDP_STATE_PAUSE) {
				if (gHdpCommon.time.sec == 0)
					gHdpCommon.playIndex--;
			}
		}
		gHdpCommon.time.track = gHdpCommon.playList[gHdpCommon.playIndex];
		if (gHdpCommon.threadState == HDP_STATE_PLAY) {
			hdpSetCommandInnerQueue(HDP_TYPE_PLAY, HDP_CMD_STOP, 0);
			hdpSetCommandInnerQueue(HDP_TYPE_PLAY, HDP_CMD_PLAY, gHdpCommon.playIndex + 1);
		} else if (gHdpCommon.threadState == HDP_STATE_PAUSE) {
			gHdpCommon.time.sec = 0;
			gHdpCommon.time.min = 0;
			gHdpCommon.time.frame = 0;
			gHdpCommon.startTime.track = 0xFF;
		}
		break;
	case HDP_CMD_FIRST:
		gHdpCommon.playIndex = 0;
		gHdpCommon.time.track = gHdpCommon.playList[gHdpCommon.playIndex];
		if (gHdpCommon.threadState == HDP_STATE_PLAY) {
			hdpSetCommandInnerQueue(HDP_TYPE_PLAY, HDP_CMD_STOP, 0);
			hdpSetCommandInnerQueue(HDP_TYPE_PLAY, HDP_CMD_PLAY, gHdpCommon.playIndex + 1);
		}
		break;
	case HDP_CMD_LAST:
		gHdpCommon.playIndex = gHdpCommon.playEnd - 1;
		gHdpCommon.time.track = gHdpCommon.playList[gHdpCommon.playIndex];
		if (gHdpCommon.threadState == HDP_STATE_PLAY) {
			hdpSetCommandInnerQueue(HDP_TYPE_PLAY, HDP_CMD_STOP, 0);
			hdpSetCommandInnerQueue(HDP_TYPE_PLAY, HDP_CMD_PLAY, gHdpCommon.playIndex + 1);
		}
		break;
	case HDP_CMD_SELECT:
		if (command.param > 0 && command.param <= gHdpCommon.playEnd) {
			gHdpCommon.playIndex = command.param - 1;
			gHdpCommon.time.track = gHdpCommon.playList[gHdpCommon.playIndex];
			if (gHdpCommon.threadState == HDP_STATE_PLAY) {
				hdpSetCommandInnerQueue(HDP_TYPE_PLAY, HDP_CMD_STOP, 0);
				hdpSetCommandInnerQueue(HDP_TYPE_PLAY, HDP_CMD_PLAY, gHdpCommon.playIndex + 1);
			}
		} else {
			gHdpCommon.error = CDP_ERROR_PARAM;
			hdpSetCommandResult(gHdpCommon.commandId, -1);
		}
		break;
	case HDP_CMD_PROGRAM_ADD:
		if (command.param > 0 && command.param <= gHdpCommon.tocNum
		    && gHdpCommon.listMode == HDP_LIST_PROGRAM) {
			if (gHdpCommon.playEnd < gHdpCommon.tocNum) {
				gHdpCommon.playList[gHdpCommon.playEnd] = command.param;
				gHdpCommon.playEnd++;
			}
		} else {
			gHdpCommon.error = CDP_ERROR_PARAM;
			hdpSetCommandResult(gHdpCommon.commandId, -1);
		}
		break;
	case HDP_CMD_PROGRAM_DELETE:
		if (command.param > 0 && command.param <= gHdpCommon.playEnd
		    && gHdpCommon.listMode == HDP_LIST_PROGRAM) {
			if (gHdpCommon.playEnd != 0) {
				for (i = command.param; i < gHdpCommon.playEnd; i++)
					gHdpCommon.playList[i - 1] = gHdpCommon.playList[i];
				gHdpCommon.playList[i - 1] = 0;
				gHdpCommon.playEnd--;
			}
		} else {
			gHdpCommon.error = CDP_ERROR_PARAM;
			hdpSetCommandResult(gHdpCommon.commandId, -1);
		}
		break;
	case HDP_CMD_PROGRAM_CLEAR:
		if (gHdpCommon.listMode == HDP_LIST_PROGRAM) {
			for (i = 0; i < gHdpCommon.tocNum; i++)
				gHdpCommon.playList[i] = 0;
			gHdpCommon.playEnd = 0;
			gHdpCommon.playIndex = 0;
			gHdpCommon.time.track = gHdpCommon.playList[gHdpCommon.playIndex];
		} else {
			gHdpCommon.error = CDP_ERROR_PARAM;
			hdpSetCommandResult(gHdpCommon.commandId, -1);
		}
		break;
	case HDP_CMD_LIST_TOC:
		gHdpCommon.playIndex = 0;
		gHdpCommon.time.track = gHdpCommon.playList[gHdpCommon.playIndex];
		break;
	case HDP_CMD_COMPRESS: {
		int vpu, bfd, rate, bitrate;
		char *p;

		sprintf(stCompStatus.pcmPath, "%s/track%02d.pcm", stCompStatus.path, command.param);
		sprintf(stCompStatus.mqtPath, "%s/track%02d.mqt", stCompStatus.path, command.param);
		if (gHdpCommon.pdStatus != 0) {
			gHdpCommon.result = 2;
			break;
		}
		fp[0] = fopen(stCompStatus.mqtPath, "rb");
		fd = open(stCompStatus.pcmPath, O_RDONLY);
		if (fd < 0) {
			sprintf(path, "%s/%s", stCompStatus.path, "terminate");
			if (stat(path, &st) == 0)
				break;
		}
		if (fp[0] == NULL) {
			if (fd != -1) {
				close(fd);
				fd = -1;
			}
			unlink(stCompStatus.mqtPath);
			gHdpCommon.pdStep = 2;
			if ((vpu = open("/dev/ps2vpu0", O_RDWR)) < 0) {
				perror("/dev/ps2vpu0");
			} else {
				bitrate = gHdpCommon.quality;
				strcpy(buf, stCompStatus.pcmPath);
				if ((p = rindex(buf, '/') + 1) != NULL) {
					*p = '\0';
					strcat(buf, "bitrate");
					if ((bfd = open(buf, O_RDONLY)) != -1) {
						read(bfd, &bitrate, sizeof(bitrate));
						close(bfd);
					}
				}
				switch (bitrate) {
				case 0:
					rate = 5;
					break;
				case 2:
					rate = 2;
					break;
				case 1:
				default:
					rate = 4;
					break;
				}
				gHdpCommon.result = 0;
				if (gHdpCommon.pdStatus != 0) {
					gHdpCommon.result = 2;
					close(vpu);
					break;
				}
				bzero(buf, sizeof(buf));
				strcpy(buf, stCompStatus.mqtPath);
				if ((p = strstr(buf, "track")) != NULL) {
					strncpy(p, "dummy", 5);
					unlink(buf);
					gHdpCommon.compressing = 1;
					gHdpCommon.result = omgPcmToMqtBitrate(stCompStatus.pcmPath, buf, rate);
					gHdpCommon.compressing = 0;
				} else {
					gHdpCommon.result = -1;
				}
				close(vpu);
				if (gHdpCommon.pdStatus != 0) {
					gHdpCommon.result = 2;
					break;
				}
				if (gHdpCommon.result == 0)
					rename(buf, stCompStatus.mqtPath);
				else
					gHdpCommon.pdDone = 0;
			}
			gHdpCommon.pdStep = 3;
			gHdpCommon.pdDone = 0;
		} else {
			gHdpCommon.pdStep = 1;
		}
		if (fp[0] != NULL) {
			fclose(fp[0]);
			fp[0] = NULL;
		}
		if (fd != -1)
			close(fd);
		if (gHdpCommon.pdStatus != 0) {
			gHdpCommon.result = 2;
			break;
		}
		stCompStatus.busy = 0;
		break;
	}
	case HDP_CMD_COMPRESS_ALL: {
		int vpu, bfd, rate, bitrate;
		char *p;

		for (i = 1; i < 100; i++) {
			sprintf(gHdpCommon.pcmPath, "%s/track%02d.pcm", gHdpCommon.url, i);
			sprintf(gHdpCommon.mqtPath, "%s/track%02d.mqt", gHdpCommon.url, i);
			if (gHdpCommon.pdStatus != 0) {
				gHdpCommon.result = 2;
				break;
			}
			fp[0] = fopen(gHdpCommon.mqtPath, "rb");
			fd = open(gHdpCommon.pcmPath, O_RDONLY);
			if (fd < 0) {
				sprintf(path2, "%s/%s", gHdpCommon.url, "terminate");
				if (stat(path2, &st) == 0)
					break;
			}
			if (fp[0] == NULL) {
				if (fd != -1) {
					close(fd);
					fd = -1;
				}
				unlink(gHdpCommon.mqtPath);
				gHdpCommon.pdStep = 2;
				if ((vpu = open("/dev/ps2vpu0", O_RDWR)) < 0) {
					perror("/dev/ps2vpu0");
				} else {
					bitrate = gHdpCommon.quality;
					strcpy(buf2, gHdpCommon.pcmPath);
					if ((p = rindex(buf2, '/') + 1) != NULL) {
						*p = '\0';
						strcat(buf2, "bitrate");
						if ((bfd = open(buf2, O_RDONLY)) != -1) {
							read(bfd, &bitrate, sizeof(bitrate));
							close(bfd);
						}
					}
					switch (bitrate) {
					case 0:
						rate = 5;
						break;
					case 2:
						rate = 2;
						break;
					case 1:
					default:
						rate = 4;
						break;
					}
					gHdpCommon.result = 0;
					if (gHdpCommon.pdStatus != 0) {
						gHdpCommon.result = 2;
						close(vpu);
						break;
					}
					bzero(buf2, sizeof(buf2));
					strcpy(buf2, gHdpCommon.mqtPath);
					if ((p = strstr(buf2, "track")) != NULL) {
						strncpy(p, "dummy", 5);
						unlink(buf2);
						gHdpCommon.result = omgPcmToMqtBitrate(gHdpCommon.pcmPath, buf2, rate);
					} else {
						gHdpCommon.result = -1;
					}
					close(vpu);
					if (gHdpCommon.pdStatus != 0) {
						gHdpCommon.result = 2;
						break;
					}
					if (gHdpCommon.result == 0)
						rename(buf2, gHdpCommon.mqtPath);
					else
						gHdpCommon.pdDone = 0;
				}
				gHdpCommon.pdStep = 3;
				gHdpCommon.pdDone = 0;
			} else {
				gHdpCommon.pdStep = 1;
			}
			if (fp[0] != NULL)
				fclose(fp[0]);
			if (fd != -1)
				close(fd);
			if (gHdpCommon.pdStatus != 0) {
				gHdpCommon.result = 2;
				break;
			}
		}
		for (i = 1; i < 100; i++) {
			sprintf(gHdpCommon.pcmPath, "%s/track%02d.pcm", gHdpCommon.url, i);
			sprintf(gHdpCommon.mqtPath, "%s/track%02d.mqt", gHdpCommon.url, i);
			if (stat(gHdpCommon.mqtPath, &st) == 0)
				unlink(gHdpCommon.pcmPath);
		}
		break;
	}
	case HDP_CMD_CHECKOUT_TEST: {
		char usageRule[1025];
		int type, space, tracks, full;

		full = 0;
		gHdpCommon.result = 0;
		if (gHdpCommon.pdStatus != 0) {
			gHdpCommon.result = 2;
			break;
		}
		hdpSetTocData();
		if (gHdpCommon.pdStatus != 0) {
			gHdpCommon.result = 2;
			break;
		}
		type = PDGetType(1);
		space = PDGetFreeArea(0);
		tracks = PDGetTracks(0);
		if (gHdpCommon.playList == NULL || gHdpCommon.toc == NULL) {
			gHdpCommon.result = -1;
			break;
		}
		tracks += gHdpCommon.tocNum;
		if (type == 0 && tracks > 255) {
			gHdpCommon.result = -1;
			break;
		}
		if (type == 1 && tracks > 400) {
			gHdpCommon.result = -1;
			break;
		}
		for (i = 0; i < gHdpCommon.tocNum; i++) {
			if (gHdpCommon.favorite != 0) {
				database_getvalue(gHdpCommon.pcmPath, 1024, command.param - 1, 4);
				bzero(gHdpCommon.mqtPath, 1024);
				strncpy(gHdpCommon.mqtPath, gHdpCommon.pcmPath, strlen(gHdpCommon.pcmPath) - 3);
				strncat(gHdpCommon.mqtPath, "mqt", 3);
			} else {
				sprintf(gHdpCommon.mqtPath, "%s/track%02d.mqt", gHdpCommon.url, gHdpCommon.playList[i]);
			}
			if (gHdpCommon.pdStatus != 0) {
				gHdpCommon.result = 2;
				break;
			}
			if ((fp[0] = fopen(gHdpCommon.mqtPath, "rb")) == NULL) {
				full = 1;
				break;
			}
			fclose(fp[0]);
			if (gHdpCommon.pdStatus != 0) {
				gHdpCommon.result = 2;
				break;
			}
			database_getvalue(usageRule, 1024, i, 7);
			if (MQTGetRightInfo(gHdpCommon.mqtPath, usageRule, &gHdpCommon.rightStatus) != 0) {
				full = 1;
				break;
			}
			if (gHdpCommon.rightStatus.checkout_remaining_times == 0
			    || (type == 0 && gHdpCommon.rightStatus.allow_checkout_netmd != 1)) {
				full = 1;
				break;
			}
			if (gHdpCommon.pdStatus != 0) {
				gHdpCommon.result = 2;
				break;
			}
			stat(gHdpCommon.mqtPath, &st);
			space -= st.st_size;
			if (space < 0) {
				full = 1;
				break;
			}
		}
		if (full != 0)
			gHdpCommon.result = -1;
		else
			gHdpCommon.result = 1;
		break;
	}
	case HDP_CMD_CHECKOUT: {
		char album[512];
		char title[512];
		char titleSjis[512];
		char artist[512];
		char artistSjis[512];
		char usageRule[1025];
		char buf[1024];
		int vpu, bfd, rate, bitrate;
		int len, sjisLen;
		char *p;

		gHdpCommon.result = 0;
		bzero(album, sizeof(album));
		bzero(title, sizeof(title));
		if (gHdpCommon.pdStatus != 0) {
			gHdpCommon.result = 2;
			break;
		}
		hdpSetTocData();
		if (gHdpCommon.pdStatus != 0) {
			gHdpCommon.result = 2;
			break;
		}
		if (gHdpCommon.playList == NULL || gHdpCommon.toc == NULL) {
			gHdpCommon.result = -1;
			break;
		}
		if (gHdpCommon.favorite != 0) {
			bzero(gHdpCommon.pcmPath, 1024);
			database_getvalue(gHdpCommon.pcmPath, 1024, command.param - 1, 4);
			bzero(gHdpCommon.mqtPath, 1024);
			strncpy(gHdpCommon.mqtPath, gHdpCommon.pcmPath, strlen(gHdpCommon.pcmPath) - 3);
			strncat(gHdpCommon.mqtPath, "mqt", 3);
			database_getvalue(title, sizeof(title) - 1, command.param - 1, 1);
		} else {
			sprintf(gHdpCommon.pcmPath, "%s/track%02d.pcm", gHdpCommon.url,
			    gHdpCommon.playList[command.param - 1]);
			sprintf(gHdpCommon.mqtPath, "%s/track%02d.mqt", gHdpCommon.url,
			    gHdpCommon.playList[command.param - 1]);
			database_getvalue(title, sizeof(title) - 1, command.param - 1, 1);
		}
		if (gHdpCommon.pdStatus != 0) {
			gHdpCommon.result = 2;
			break;
		}
		fp[0] = fopen(gHdpCommon.mqtPath, "rb");
		fd = open(gHdpCommon.pcmPath, O_RDONLY);
		if (fp[0] == NULL) {
			if (fd != -1) {
				close(fd);
				fd = -1;
			}
			unlink(gHdpCommon.mqtPath);
			gHdpCommon.pdStep = 2;
			if ((vpu = open("/dev/ps2vpu0", O_RDWR)) < 0) {
				perror("/dev/ps2vpu0");
			} else {
				bitrate = gHdpCommon.quality;
				strcpy(buf, gHdpCommon.pcmPath);
				if ((p = rindex(buf, '/') + 1) != NULL) {
					*p = '\0';
					strcat(buf, "bitrate");
					if ((bfd = open(buf, O_RDONLY)) != -1) {
						read(bfd, &bitrate, sizeof(bitrate));
						close(bfd);
					}
				}
				switch (bitrate) {
				case 0:
					rate = 5;
					break;
				case 2:
					rate = 2;
					break;
				case 1:
				default:
					rate = 4;
					break;
				}
				gHdpCommon.result = 0;
				if (gHdpCommon.pdStatus != 0) {
					gHdpCommon.result = 2;
					close(vpu);
					break;
				}
				bzero(buf, sizeof(buf));
				strcpy(buf, gHdpCommon.mqtPath);
				if ((p = strstr(buf, "track")) != NULL) {
					strncpy(p, "dummy", 5);
					unlink(buf);
					gHdpCommon.result = omgPcmToMqtBitrate(gHdpCommon.pcmPath, buf, rate);
				} else {
					gHdpCommon.result = -1;
				}
				close(vpu);
				if (gHdpCommon.pdStatus != 0) {
					gHdpCommon.result = 2;
					break;
				}
				if (gHdpCommon.result != 0) {
					gHdpCommon.pdDone = 0;
					break;
				}
				rename(buf, gHdpCommon.mqtPath);
			}
			gHdpCommon.pdStep = 3;
			gHdpCommon.pdDone = 0;
		} else {
			gHdpCommon.pdStep = 1;
		}
		if (fp[0] != NULL)
			fclose(fp[0]);
		if (fd != -1)
			close(fd);
		if (gHdpCommon.pdStatus != 0) {
			gHdpCommon.result = 2;
			break;
		}
		info.half_title = NULL;
		if (strlen(title) == 0) {
			bzero(titleSjis, sizeof(titleSjis));
			database_getvalue(title, sizeof(title) - 1, command.param - 1, 8);
			sceCccUTF8toSJIS(titleSjis, sizeof(titleSjis), title);
			len = strlen(title);
			sjisLen = strlen(titleSjis);
			info.title = titleSjis;
		} else {
			info.title = title;
		}
		if (gHdpCommon.pdStatus != 0) {
			gHdpCommon.result = 2;
			break;
		}
		bzero(artist, sizeof(artist));
		database_getvalue(artist, sizeof(artist) - 1, command.param - 1, 2);
		if (strlen(artist) == 0) {
			bzero(artistSjis, sizeof(artistSjis));
			database_getvalue(artist, sizeof(artist) - 1, command.param - 1, 9);
			sceCccUTF8toSJIS(artistSjis, sizeof(artistSjis), artist);
			len = strlen(artist);
			sjisLen = strlen(artistSjis);
			info.artist = artistSjis;
		} else {
			info.artist = artist;
		}
		info.album = "Unknown Album";
		info.genre = "Unknown";
		info.comment = "nothing";
		gHdpCommon.result = 1;
		database_getvalue(usageRule, 1024, command.param - 1, 7);
		gHdpCommon.result = omgCheckOut(gHdpCommon.mqtPath, usageRule, &info);
		if (gHdpCommon.pdStatus != 0)
			gHdpCommon.result = 2;
		hdpSetTocData();
		break;
	}
	case HDP_CMD_CHECKIN:
		gHdpCommon.time.track = command.param;
		gHdpCommon.result = 1;
		if (command.param == 0)
			gHdpCommon.result = omgCheckInAll();
		else
			gHdpCommon.result = omgCheckIn(gHdpCommon.time.track);
		break;
	case HDP_CMD_PD_READ: {
		PD_TRACK_INFO info;
		char name[1785];
		char nameUtf8[3570];
		char nameSql[3570];
		char artist[512];
		char artistUtf8[1024];
		char artistSql[3570];
		char values[3698];
		int track;
		unsigned int j;
		int k;
		int length, hour, min, sec;
		int ret;

		gHdpCommon.pdTrack = 1;
		gHdpCommon.pdStatus = -2;
		gHdpCommon.pdTracks = PDGetTracks(1);
		gHdpCommon.pdInfo = PDGetType(0);
		if (PDGetMediaStatus(0) != 0)
			gHdpCommon.pdInfo |= 0x8000;
		if (command.param == 2)
			gHdpCommon.pdStatus = 0;
		if (gHdpCommon.pdTracks > 0 && command.param != 1) {
			database_method("scei_jukebox", "BEGIN", NULL, NULL);
			database_method("scei_jukebox", "DELETE", NULL, "format <= -3");
			for (i = 0; i < gHdpCommon.pdTracks; i++) {
				if (gHdpCommon.exit != 0 || gHdpCommon.pdStatus == 1)
					break;
				track = i;
				ret = PDGetTrackName(name, &track, 1, i == 0);
				if (ret != 1)
					break;
				if (gHdpCommon.exit != 0 || gHdpCommon.pdStatus == 1)
					break;
				ret = PDGetArtistName(artist, &track, 1, 0);
				if (ret != 1)
					break;
				if (gHdpCommon.exit != 0 || gHdpCommon.pdStatus == 1)
					break;
				ret = PDGetTrackInfo(&info, &track, 0);
				if (ret != 1)
					break;
				length = info.length / 1000;
				hour = length / 3600;
				length -= hour * 3600;
				min = length / 60;
				sec = length - min * 60;
				sceCccSJIStoUTF8(nameUtf8, sizeof(name), name);
				bzero(nameSql, sizeof(nameSql));
				for (j = 0, k = 0; j < strlen(nameUtf8); j++) {
					if (nameUtf8[j] == '\'') {
						nameSql[k++] = '\'';
						nameSql[k++] = '\'';
					} else {
						nameSql[k++] = nameUtf8[j];
					}
				}
				sceCccSJIStoUTF8(artistUtf8, sizeof(artist), artist);
				bzero(artistSql, sizeof(artistSql));
				for (j = 0, k = 0; j < strlen(artistUtf8); j++) {
					if (artistUtf8[j] == '\'') {
						artistSql[k++] = '\'';
						artistSql[k++] = '\'';
					} else {
						artistSql[k++] = artistUtf8[j];
					}
				}
				bzero(values, sizeof(values));
				if (strncmp("AT1", info.codec, 3) == 0) {
					if (info.bitrate == 292)
						sprintf(values, "-6, %d, '%s', '%s', '%02d:%02d:%02d', %d", i, nameSql,
						    artistSql, hour, min, sec, info.length);
					else
						sprintf(values, "-7, %d, '%s', '%s', '%02d:%02d:%02d', %d", i, nameSql,
						    artistSql, hour, min, sec, info.length);
				} else {
					int format;

					format = -3;
					if (info.bitrate == 105)
						format = -4;
					if (info.bitrate == 66)
						format = -5;
					sprintf(values, "%d, %d, '%s', '%s', '%02d:%02d:%02d', %d", format, i, nameSql,
					    artistSql, hour, min, sec, info.length);
				}
				if (gHdpCommon.exit != 0 || gHdpCommon.pdStatus == 1)
					break;
				database_method("scei_jukebox", "INSERT", values,
				    "format, trackno, songname, artistname, length, datasize");
			}
			database_method("scei_jukebox", "COMMIT", NULL, NULL);
			database_method("scei_jukebox", "VACUUM", NULL, NULL);
			hdpSetTocData();
		}
		gHdpCommon.pdStatus = 0;
		gHdpCommon.pdTrack = 0;
		break;
	}
	case HDP_CMD_TRACK_INFO: {
		char usageRule[1025];

		hdpSetTocData();
		if (gHdpCommon.playList == NULL || gHdpCommon.toc == NULL) {
			gHdpCommon.result = -1;
			break;
		}
		gHdpCommon.pdStatus = -2;
		if (gHdpCommon.favorite != 0) {
			database_getvalue(gHdpCommon.pcmPath, 1024, command.param - 1, 4);
			bzero(gHdpCommon.mqtPath, 1024);
			strncpy(gHdpCommon.mqtPath, gHdpCommon.pcmPath, strlen(gHdpCommon.pcmPath) - 3);
			strncat(gHdpCommon.mqtPath, "mqt", 3);
		} else {
			sprintf(gHdpCommon.pcmPath, "%s/track%02d.pcm", gHdpCommon.url,
			    gHdpCommon.playList[command.param - 1]);
			sprintf(gHdpCommon.mqtPath, "%s/track%02d.mqt", gHdpCommon.url,
			    gHdpCommon.playList[command.param - 1]);
		}
		gHdpCommon.result = 0;
		if ((fp[0] = fopen(gHdpCommon.mqtPath, "rb")) == NULL) {
			gHdpCommon.result = -1;
			gHdpCommon.pdStatus = 0;
			break;
		}
		fseek(fp[0], 0, SEEK_END);
		gHdpCommon.fileSize = ftell(fp[0]);
		fclose(fp[0]);
		bzero(usageRule, sizeof(usageRule));
		database_getvalue(usageRule, 1024, command.param - 1, 7);
		if ((gHdpCommon.result = MQTGetRightInfo(gHdpCommon.mqtPath, usageRule, &gHdpCommon.rightStatus)) == 0)
			gHdpCommon.result = MQTGetATRAC3Info(gHdpCommon.mqtPath, &gHdpCommon.audioInfo);
		gHdpCommon.pdStatus = 0;
		break;
	}
	case HDP_CMD_READ_TOC:
		hdpSetTocData();
		break;
	case HDP_CMD_DELETE: {
		char condition[1152];
		char value[128];
		unsigned int size;
		unsigned int sec;

		gHdpCommon.pdStatus = -2;
		if (command.param > 0) {
			sprintf(gHdpCommon.pcmPath, "%s/track%02d.pcm", gHdpCommon.url,
			    gHdpCommon.playList[command.param - 1]);
			sprintf(gHdpCommon.mqtPath, "%s/track%02d.mqt", gHdpCommon.url,
			    gHdpCommon.playList[command.param - 1]);
			sprintf(condition, "format = -1 AND url = '%s'", gHdpCommon.url);
			database_method("scei_jukebox", "SELECT", "datasize", condition);
			database_getvalue(value, 16, 0, 0);
			size = atoi(value);
			database_method("scei_jukebox", "BEGIN", NULL, NULL);
			stat(gHdpCommon.pcmPath, &st);
			sprintf(condition, "url = '%s'", gHdpCommon.pcmPath);
			database_method("scei_jukebox", "DELETE", NULL, condition);
			database_method("scei_jukebox_favorite_color", "DELETE", NULL, condition);
			sprintf(condition, "url = '%s'", gHdpCommon.mqtPath);
			database_method("scei_jukebox", "DELETE", NULL, condition);
			database_method("scei_jukebox_favorite_color", "DELETE", NULL, condition);
			sprintf(condition, "contenturi = '%s'", gHdpCommon.mqtPath);
			database_method("scei_jukebox_pd", "DELETE", NULL, condition);
			sprintf(condition, "format = -1 AND url = '%s'", gHdpCommon.url);
			size -= st.st_size;
			sec = size / 176400;
			sprintf(value, "trackno = trackno - 1, datasize = %u, length = '%02d:%02d:%02d'", size,
			    sec / 3600, sec % 3600 / 60, sec % 3600 % 60);
			database_method("scei_jukebox", "UPDATE", value, condition);
			database_method("scei_jukebox", "COMMIT", NULL, NULL);
			database_method("scei_jukebox", "VACUUM", NULL, NULL);
			database_method("scei_jukebox_pd", "VACUUM", NULL, NULL);
			database_method("scei_jukebox_favorite_color", "VACUUM", NULL, NULL);
			unlink(gHdpCommon.pcmPath);
			unlink(gHdpCommon.mqtPath);
			sprintf(gHdpCommon.mqtPath, "%s/dummy%02d.mqt", gHdpCommon.url,
			    gHdpCommon.playList[command.param - 1]);
			unlink(gHdpCommon.mqtPath);
			hdpSetTocData();
		} else {
			sprintf(condition, "url like '%s%%'", gHdpCommon.url);
			database_method("scei_jukebox", "DELETE", NULL, condition);
			database_method("scei_jukebox_favorite_color", "DELETE", NULL, condition);
			sprintf(condition, "contenturi like '%s%%'", gHdpCommon.url);
			database_method("scei_jukebox_pd", "DELETE", NULL, condition);
			for (i = 1; i <= -command.param; i++) {
				sprintf(gHdpCommon.pcmPath, "%s/track%02d.pcm", gHdpCommon.url, i);
				sprintf(gHdpCommon.mqtPath, "%s/track%02d.mqt", gHdpCommon.url, i);
				unlink(gHdpCommon.pcmPath);
				unlink(gHdpCommon.mqtPath);
				sprintf(gHdpCommon.mqtPath, "%s/dummy%02d.mqt", gHdpCommon.url, i);
				unlink(gHdpCommon.mqtPath);
			}
			database_method("scei_jukebox", "VACUUM", NULL, NULL);
			database_method("scei_jukebox_pd", "VACUUM", NULL, NULL);
			database_method("scei_jukebox_favorite_color", "VACUUM", NULL, NULL);
		}
		gHdpCommon.pdStatus = 0;
		break;
	}
	case HDP_CMD_PD_DELETE:
		gHdpCommon.pdStatus = -2;
		gHdpCommon.result = PDDeleteTrack(command.param);
		gHdpCommon.pdStatus = 0;
		break;
	case HDP_CMD_PD_DELETE_ALL:
		gHdpCommon.pdStatus = -2;
		gHdpCommon.result = PDAllDelete();
		gHdpCommon.pdStatus = 0;
		break;
	case HDP_CMD_MAKE_AREA: {
		int ok, n;

		gHdpCommon.result = 1;
		gHdpCommon.pdStatus = -2;
		mkdir("/opt2", 0755);
		ok = 1;
		n = MakePartition(8, "1G", 4, "17fipWhU", "KhTTPTka", 0);
		if (n != 5 && n != 10)
			ok = MakePartition(8, "512M", 9, "17fipWhU", "KhTTPTka", 0) == 10;
		if (ok) {
			mount("/dev/hda8", "/opt2", "reiserfs", MS_NOATIME, NULL);
			mkdir("/opt2/MusicCh", 0755);
			mkdir("/opt2/MusicCh/contents", 0755);
			gHdpCommon.result = 0;
			gHdpCommon.area = 0;
		} else {
			gHdpCommon.result = -1;
		}
		gHdpCommon.pdStatus = 0;
		break;
	}
	case HDP_CMD_MOUNT_AREA: {
		int ret, fd;

		ret = mount("/dev/hda8", "/opt2", "reiserfs", MS_NOATIME, NULL);
		if (ret == 0 || (ret == -1 && errno == EBUSY)) {
			if ((fd = open("/opt2/MusicCh/contents", O_RDONLY)) < 0) {
				umount("/opt2");
				mount("/dev/hda8", "/opt2", "reiserfs", MS_NOATIME, NULL);
				if ((fd = open("/opt2/MusicCh/contents", O_RDONLY)) < 0) {
					umount("/opt2");
					gHdpCommon.area = 1;
				} else {
					gHdpCommon.area = 0;
					close(fd);
				}
			} else {
				gHdpCommon.area = 0;
				close(fd);
			}
		} else {
			gHdpCommon.area = 1;
		}
		OpenMGXInit();
		break;
	}
	}
}

void hdpSpecialCommandDivision(HDP_COMMAND command)
{
	switch (command.command) {
	case HDP_CMD_VOLUME:
		gHdpCommon.volume = command.param;
		break;
	case 52:
		gHdpCommon.unk_0064 = command.param;
		break;
	case 53:
		gHdpCommon.unk_006C ^= 1;
		break;
	}
}

int hdpInitInnerQueue(HDP_COMMAND_QUEUE *queue, HDP_RESULT_QUEUE *result)
{
	int i;

	if (Queue != NULL)
		return Queue == queue ? 1 : -1;
	Queue = queue;
	for (i = 0; i < HDP_QUEUE_SIZE; i++) {
		Queue->entry[i].command = 0;
		Queue->entry[i].param = 0;
	}
	Queue->nextId = 1;
	Queue->out = 0;
	Queue->in = 0;
	Queue->count = 0;
	return 1;
}

int hdpSetCommandInnerQueue(int type, int command, int param)
{
	int id;

	if (Queue->count >= HDP_QUEUE_SIZE)
		return -1;
	Queue->entry[Queue->in].id = Queue->nextId;
	Queue->entry[Queue->in].type = type;
	Queue->entry[Queue->in].command = command;
	Queue->entry[Queue->in].param = param;
	id = Queue->in++;
	Queue->nextId++;
	if (Queue->in >= HDP_QUEUE_SIZE)
		Queue->in = 0;
	Queue->count++;
	if (Queue->nextId == -1)
		Queue->nextId = 1;
	else
		Queue->nextId++;
	return id;
}

int hdpGetCommandInnerQueue(HDP_COMMAND *command)
{
	int id;

	if (Queue->count == 0)
		return -1;
	command->type = Queue->entry[Queue->out].type;
	command->command = Queue->entry[Queue->out].command;
	command->param = Queue->entry[Queue->out].param;
	id = Queue->entry[Queue->out].id;
	if (++Queue->out >= HDP_QUEUE_SIZE)
		Queue->out = 0;
	Queue->count--;
	return id;
}
