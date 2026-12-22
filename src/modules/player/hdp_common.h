/* The state of the HDD player (the jukebox of tracks on the hard disk), shared by its files and by the front
   end, defined in hdp_common.c. */

#ifndef HDP_COMMON_H
#define HDP_COMMON_H

#include <stdio.h>
#include <dirent.h>
#include <pthread.h>
#include <sys/types.h>
/* included by <linux/cdrom.h> of the PSBBN kernel (2.2.19), not by that of the kit (2.2.1) */
#include <asm/byteorder.h>
#include <linux/cdrom.h>

#include "libhdp.h"
#include "libusbpd.h"
#include "player_common.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A position in a track. */
typedef struct {
	unsigned char track;
	unsigned char min;
	unsigned char sec;
	unsigned char frame;
} HDP_TIME;

/* One track of the table of contents, read from the jukebox database. */
typedef struct {
	/* 0x00 */ int unk_00;
	/* 0x04 */ unsigned int size;   /* "datasize", in 2352-byte blocks */
	/* 0x08 */ unsigned char track; /* "trackno" */
	/* 0x09 */ unsigned char unk_09[7];
} HDP_TOC; /* size = 0x10 */

/* The states of the player: HDP_COMMON.status is the one asked for, threadState the one the player thread is in. */
enum {
	HDP_STATE_NONE = 0,
	HDP_STATE_PLAY = HDP_CMD_PLAY,
	HDP_STATE_STOP = HDP_CMD_STOP,
	HDP_STATE_PAUSE = HDP_CMD_PAUSE,
	HDP_STATE_FORWARD = HDP_CMD_FORWARD,
	HDP_STATE_REWIND = HDP_CMD_REWIND,
};

typedef struct {
	/* 0x0000 */ int status; /* HDP_STATE_*: the state asked for, HDP_STATE_NONE once the thread has taken it */
	/* 0x0004 */ int subStatus;
	/* 0x0008 */ int commandId; /* of the command being run, -1 for one of the inner queue */
	/* 0x000C */ int error; /* CDP_ERROR_* of the last command */
	/* 0x0010 */ int unk_0010;
	/* 0x0014 */ int threadState; /* HDP_STATE_PLAY, HDP_STATE_STOP or HDP_STATE_PAUSE */
	/* 0x0018 */ int search;      /* HDP_STATE_FORWARD, HDP_STATE_REWIND, or HDP_STATE_NONE */
	/* 0x001C */ HDP_TIME time; /* where the playback is */
	/* 0x0020 */ int listMode; /* HDP_LIST_* */
	/* 0x0024 */ int playMode;     /* 4: shuffle */
	/* 0x0028 */ int playTimeMode; /* what hdpSetPlayTimeData computes */
	/* 0x002C */ int *playList;    /* the track numbers in playing order */
	/* 0x0030 */ int playIndex;    /* the current entry of playList */
	/* 0x0034 */ int playEnd;
	/* 0x0038 */ unsigned int tocNum;
	/* 0x003C */ HDP_TOC *toc;
	/* 0x0040 */ HDP_TIME startTime;
	/* 0x0044 */ unsigned char index; /* 1, as CDP_STATS.index past the pregap */
	/* 0x0048 */ int volumeSet;     /* hdpSetMasterVolume has been called since play (re)started */
	/* 0x004C */ int digitalOut;    /* hdpSetDigitalOutput has been called */
	/* 0x0050 */ int streamStarted; /* the player thread has started on a track */
	/* 0x0054 */ int spdifMode; /* 2 with the S/PDIF output, 15 without */
	/* 0x0058 */ int unk_0058;
	/* 0x005C */ int unk_005C;
	/* 0x0060 */ int volume;   /* HDP_CMD_VOLUME */
	/* 0x0064 */ int unk_0064; /* special command 52 */
	/* 0x0068 */ int unk_0068;
	/* 0x006C */ int unk_006C; /* toggled by special command 53 */
	/* 0x0070 */ int threadArg; /* the argument of hdpStartThread */
	/* 0x0074 */ int exit; /* 1 asks the player thread to end, 2 once it has ended */
	/* 0x0078 */ unsigned char unk_0078[0x14];
	/* 0x008C */ int position; /* in CD frames of the current track */
	/* 0x0090 */ unsigned char unk_0090[0xC];
	/* 0x009C */ int readSize; /* bytes of the block of readBuf written to the sound buffer */
	/* 0x00A0 */ FILE *fp;
	/* 0x00A4 */ int fd;
	/* 0x00A8 */ int unk_00A8;
	/* 0x00AC */ char pcmPath[0x400]; /* the track as a PCM file */
	/* 0x04AC */ char mqtPath[0x400]; /* the track as an OpenMG file */
	/* 0x08AC */ char mp3Path[0x400];
	/* 0x0CAC */ unsigned char unk_0CAC[0x100];
	/* 0x0DAC */ unsigned char *readBuf; /* the read buffer of the PCM file, outbuf */
	/* 0x0DB0 */ int unk_0DB0;
	/* 0x0DB4 */ int playEndOut;   /* playEnd, as hdpStatusOut reports it */
	/* 0x0DB8 */ int playIndexOut; /* the entry of playList being played, from 1 */
	/* 0x0DBC */ int dispMin;      /* the time hdpSetPlayTimeData computed */
	/* 0x0DC0 */ int dispSec;
	/* 0x0DC4 */ int unk_0DC4;
	/* 0x0DC8 */ int unk_0DC8;
	/* 0x0DCC */ unsigned int trackSize; /* in CD frames */
	/* 0x0DD0 */ HDP_TIME nowTime; /* time and startTime when play starts, as CDP_STATS.now */
	/* 0x0DD4 */ int unk_0DD4;
	/* 0x0DD8 */ HDP_TIME nowStartTime;
	/* 0x0DDC */ int unk_0DDC;
	/* 0x0DE0 */ int
	    searchPos; /* the CD frame fast forward or rewind has reached: 0 to start from the playing one, -1 past the end */
	/* 0x0DE4 */ HDP_COMMAND_QUEUE commandQueue;
	/* 0x0E94 */ HDP_RESULT_QUEUE resultQueue;
	/* 0x0F18 */ HDP_COMMAND_QUEUE innerQueue;
	/* 0x0FC8 */ HDP_RESULT_QUEUE innerResult;
	/* 0x104C */ char url[0x400]; /* the folder of the tracks */
	/* 0x144C */ int omgState; /* the OpenMG library: -1 unknown, 0 closed, 1 open */
	/* 0x1450 */ int pdDone; /* the progress of a conversion or a transfer: pdDone of pdTotal */
	/* 0x1454 */ int pdTotal;
	/* 0x1458 */ int pdStatus; /* set to stop the conversion or the transfer */
	/* 0x145C */ int quality; /* the bitrate index of the compression (omgPcmToMqtBitrate) */
	/* 0x1460 */ int pdTracks; /* the tracks of the portable device */
	/* 0x1464 */ int result; /* of the last OpenMG command */
	/* 0x1468 */ int pdStep;
	/* 0x146C */ int pdTrack;
	/* 0x1470 */ unsigned int pdInfo; /* PDGetType in the low byte, 0x8000 when the device is write protected */
	/* 0x1474 */ tc_right_status_t rightStatus; /* of the track, MQTGetRightInfo */
	/* 0x149C */ tc_audio_info_t audioInfo; /* of the track, MQTGetATRAC3Info */
	/* 0x14A8 */ int fileSize; /* of the MQT file of the track */
	/* 0x14AC */ int freeBlocks; /* of the hard disk, for PLAYER_MAKE_AREA */
	/* 0x14B0 */ int favorite; /* play the favorites of a color instead of a folder */
	/* 0x14B4 */ int compressing; /* HDP_CMD_COMPRESS is running: PcmToMQTProgress does not raise its priority */
	/* 0x14B8 */ int area; /* PLAYER_GET_AREA_STATE */
} HDP_COMMON; /* size = 0x14BC */

/* The state of the compression thread _HddCompTh. */
typedef struct {
	/* 0x000 */ int running;
	/* 0x004 */ int exit; /* asks the thread to stop */
	/* 0x008 */ int track; /* the track being compressed */
	/* 0x00C */ int busy; /* the compression of track is running */
	/* 0x010 */ char pcmPath[0x400]; /* the track being compressed, as a PCM file */
	/* 0x410 */ char mqtPath[0x400]; /* and as an OpenMG file */
	/* 0x810 */ char path[0x400]; /* the folder being scanned */
} HDP_COMP_STATUS; /* size = 0xC10 */

extern HDP_COMMON gHdpCommon;
extern HDP_COMP_STATUS stCompStatus;

/* hdp_commandfunc.c */
extern pthread_mutex_t hdpMutex;
extern pthread_cond_t hdpStatusCond;
extern pthread_cond_t hdpWriteCond;
extern pthread_mutex_t hdpCompMutex;
extern pthread_cond_t hdpCompCond;

void hdpInitWorkArea(void);
int hdpStartThread(int arg);
int hdpEndThread(void);
void hdpStatusOut(void);
int hdpGetSPDIF(void);
void hdpStartPlay(int index, int resume);
void hdpExitPlayer(void);
void hdpSetMasterVolume(int channel, int volume);
void hdpSetDigitalOutput(int on);
void hdpSetDigitalOutDemute(int on);
void hdpSetReverb(void);
int hdpGetTocInfNum(int index);
void hdpSetPlayTimeData(void);

/* hdp_playfunc.c */
void hdpSetTocData(void);
int hdpStatsInit(void);
int hdpGetPlayerCommand(void);
void hdpPlayModeDivision(HDP_COMMAND command);
void hdpBasicCommandDivision(HDP_COMMAND command);
void hdpSpecialCommandDivision(HDP_COMMAND command);
int hdpInitInnerQueue(HDP_COMMAND_QUEUE *queue, HDP_RESULT_QUEUE *result);
int hdpSetCommandInnerQueue(int type, int command, int param);
int hdpGetCommandInnerQueue(HDP_COMMAND *command);

/* hdp_playthread.c */
void hdpStatusCondWait(void);
void hdpWriteCondWait(int space);
void hdpDataClear(void);
void *_HddPlayTh(void *arg);
void hdpPlayThreadEnd(void);
void _HddCompTh(void *arg);
int hdpCheckPcm(struct dirent *ent);
int hdpCompInit(void);

#ifdef __cplusplus
}
#endif

#endif
