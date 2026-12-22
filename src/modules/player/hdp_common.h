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

/* A position in a track, in BCD. */
typedef struct {
	unsigned char min;
	unsigned char sec;
	unsigned char frame;
} HDP_TIME;

/* One track of the table of contents, read from the jukebox database. */
typedef struct {
	unsigned int size;   /* "datasize", in CD frames */
	int track;           /* "trackno" */
} HDP_TOC;

/* The states of the player: HDP_COMMON.state is the one asked for, threadState the one the player thread is in. */
enum {
	HDP_STATE_NONE = 0,
	HDP_STATE_PLAY = HDP_CMD_PLAY,
	HDP_STATE_STOP = HDP_CMD_STOP,
	HDP_STATE_PAUSE = HDP_CMD_PAUSE,
	HDP_STATE_FORWARD = HDP_CMD_FORWARD,
	HDP_STATE_REWIND = HDP_CMD_REWIND,
};

/* How the player goes on at the end of a track (HDP_COMMON.playMode); hdpSetRepeatMode sets the first three. */
enum {
	HDP_PLAY_IN_ORDER = 0,
	HDP_PLAY_REPEAT_ONE = 1,
	HDP_PLAY_REPEAT_ALL = 2,
	HDP_PLAY_SHUFFLE = 4, /* stops: the front end picks the next track */
};

/* The job of a command that works on the files of the tracks or on the portable device (HDP_COMMON.jobStatus). */
enum {
	HDP_JOB_RUNNING = -2,
	HDP_JOB_QUEUED = -1,
	HDP_JOB_NONE = 0, /* or one that can be cancelled */
	HDP_JOB_CANCEL = 1,
};

/* The result of the job (HDP_COMMON.result), besides the errors of the OpenMG core (tc_result_t). */
enum {
	HDP_RESULT_FAILED = -1,
	HDP_RESULT_DONE = 0,
	HDP_RESULT_RUNNING = 1,
	HDP_RESULT_CANCELLED = 2,
};

/* What the progress of the job counts (HDP_COMMON.jobStep). */
enum {
	HDP_STEP_ONLY = 1, /* the whole job */
	HDP_STEP_COMPRESS, /* the compression, the first half of a check-out */
	HDP_STEP_CHECKOUT, /* the transfer after the compression, the second half */
};

/* The folder of the tracks in its partition (HDP_COMMON.area). */
enum {
	HDP_AREA_READY,
	HDP_AREA_MISSING,
	HDP_AREA_UNKNOWN, /* HDP_CMD_CHECK_AREA has not run yet */
};

/* The OpenMG library (HDP_COMMON.omgState). */
enum {
	HDP_OMG_BUSY = -1, /* being opened or closed */
	HDP_OMG_CLOSED = 0,
	HDP_OMG_OPEN = 1,
};

/* HDP_COMMON.pdBusy. */
enum {
	HDP_PD_GIVE_UP = -1, /* the answer to HDP_PD_WAIT: do not check the tracks in */
	HDP_PD_FREE = 0,
	HDP_PD_WAIT = 1, /* the device is being read, or a check-in waits for the front end to confirm it */
};

/* The bits of HDP_COMMON.pdInfo: the PDGetType of the device, and a write-protected disc. */
#define HDP_PD_INFO_TYPE 0x00FF
#define HDP_PD_INFO_PROTECTED 0x8000

/* HDP_COMMON.searchPos past the start or the end of the track. */
#define HDP_SEARCH_ENDED (-1)

/* The columns of the tracks hdpSetTocData selects, for database_getvalue. */
#define HDP_TRACK_COLUMNS \
	"trackno,songname2,artistname2,length,scei_jukebox.url,datasize,format,usagerule,songname,artistname"
enum {
	HDP_COL_TRACKNO,
	HDP_COL_TITLE_SJIS, /* in Shift-JIS; empty when only HDP_COL_TITLE is known */
	HDP_COL_ARTIST_SJIS,
	HDP_COL_LENGTH,
	HDP_COL_URL,
	HDP_COL_DATASIZE,
	HDP_COL_FORMAT,
	HDP_COL_USAGERULE,
	HDP_COL_TITLE,
	HDP_COL_ARTIST,
};

/* What the front end asks of the compression thread (HDP_COMP_STATUS.request). */
enum {
	HDP_COMP_HOLD = -1,
	HDP_COMP_RUN = 0,
	HDP_COMP_EXIT = 1,
};

typedef struct {
	int state;       /* HDP_STATE_*: the state asked for, HDP_STATE_NONE once the thread has taken it */
	int busy;        /* the player thread is carrying out state: it takes no command */
	int threadState; /* HDP_STATE_PLAY, HDP_STATE_STOP or HDP_STATE_PAUSE */
	int search;      /* HDP_STATE_FORWARD, HDP_STATE_REWIND, or HDP_STATE_NONE */
	int exit;        /* asks the player thread to end */

	int listMode;    /* HDP_LIST_* */
	int playMode;    /* HDP_PLAY_* */
	int *playList;   /* the track numbers in playing order */
	int playIndex;   /* the current entry of playList */
	HDP_TOC *toc;
	unsigned int tocNum;

	HDP_TIME time;   /* the position of play in the track, */
	int position;    /* and the same in CD frames */
	int searchPos; /* the CD frame fast forward or rewind has reached: 0 to start from the playing one, or HDP_SEARCH_ENDED */
	unsigned int trackSize; /* in CD frames */
	int fd; /* the PCM file of the track, open while it plays */
	char pcmPath[0x400]; /* the track as a PCM file */
	char mqtPath[0x400]; /* the track as an OpenMG file */

	PLAYER_QUEUE queue; /* the commands of the front end */
	PLAYER_QUEUE innerQueue; /* the ones the player gives itself, which go first */

	char url[0x400]; /* the folder of the tracks */
	int favorite; /* play the favorites of a color instead of a folder */
	int area; /* HDP_AREA_* */
	int omgState; /* HDP_OMG_* */
	int quality; /* of the compression, 0 to 2 */
	int compressing; /* HDP_CMD_COMPRESS is running: PcmToMQTProgress does not raise its priority */

	int jobStatus; /* HDP_JOB_* */
	int result; /* HDP_RESULT_*, or a tc_result_t */
	int jobStep; /* HDP_STEP_* */
	int jobDone; /* the progress of a conversion or a transfer: jobDone of jobTotal */
	int jobTotal;

	int pdTracks; /* the tracks of the portable device */
	int pdBusy; /* HDP_PD_* */
	unsigned int pdInfo; /* HDP_PD_INFO_* */

	tc_right_status_t rightStatus; /* what HDP_CMD_TRACK_INFO reads of a track: MQTGetRightInfo, */
	tc_audio_info_t audioInfo; /* MQTGetATRAC3Info, */
	int fileSize; /* and the size of the MQT file */
} HDP_COMMON;

/* The state of the compression thread hdpCompressThread. */
typedef struct {
	int running;
	int request; /* HDP_COMP_* */
	int busy; /* a track is being compressed */
	char pcmPath[0x400]; /* the track, as a PCM file */
	char mqtPath[0x400]; /* and as an OpenMG file */
	char path[0x400]; /* its folder */
} HDP_COMP_STATUS;

extern HDP_COMMON gHdpCommon;
extern HDP_COMP_STATUS stCompStatus;

/* hdp_commandfunc.c */
extern pthread_mutex_t hdpMutex;
extern pthread_cond_t hdpWakeCond;
extern pthread_cond_t hdpRoomCond;
extern pthread_mutex_t hdpCompMutex;
extern pthread_cond_t hdpCompCond;
int hdpStartThread(void);
int hdpEndThread(void);

/* hdp_playfunc.c */
void hdpSetTocData(void);
void hdpClearTime(void);
void hdpStatsInit(void);
int hdpGetPlayerCommand(void);
void hdpQueueInnerCommand(int command, int param);
void hdpSetTrackPaths(int index);

/* hdp_playthread.c */
void hdpWakePlayThread(void);
void hdpWakeForRoom(int space);
void hdpStopPlayThread(void);
void *hdpPlayThread(void *arg);
void *hdpCompressThread(void *arg);

#ifdef __cplusplus
}
#endif

#endif
