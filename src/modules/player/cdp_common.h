/*
 * The state shared by the files of the CD player.
 */

#ifndef CDP_COMMON_H
#define CDP_COMMON_H

#include <stdio.h>
#include <sys/types.h>
/* included by <linux/cdrom.h> of the PSBBN kernel (2.2.19), not by that of the kit (2.2.1) */
#include <asm/byteorder.h>
#include <linux/cdrom.h>
#include <pthread.h>
#include "dsp_write.h"
#include "libdatabase.h"
#include "player_common.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The commands of cdpSetPlayCommand; the values from 1 to 5 also name the states of CDP_STATS. */
enum {
	CDP_CMD_RESUME = 0, /* ends fast forward or rewind, as any command but those two */
	CDP_CMD_PLAY = 1,
	CDP_CMD_STOP = 2,
	CDP_CMD_PAUSE = 3,
	CDP_CMD_FORWARD = 4,
	CDP_CMD_REWIND = 5,
	CDP_CMD_READ_TOC = 6,
	CDP_CMD_LIST_TOC = 35, /* the play list of the tracks in the order of the TOC */
};

/* The states of the player: CDP_STATS.state is the one asked for, thread_state the one the play thread is in. */
enum {
	CDP_STATE_NONE = 0,
	CDP_STATE_PLAY = CDP_CMD_PLAY,
	CDP_STATE_STOP = CDP_CMD_STOP,
	CDP_STATE_PAUSE = CDP_CMD_PAUSE,
	CDP_STATE_FORWARD = CDP_CMD_FORWARD,
	CDP_STATE_REWIND = CDP_CMD_REWIND,
};

/* The play modes (cdpSetPlayMode). */
enum {
	CDP_PLAY_NORMAL = 0,
	CDP_PLAY_SHUFFLE = 2,
};

/* The repeat modes (cdpSetRepeatMode). */
enum {
	CDP_REPEAT_OFF,
	CDP_REPEAT_ONE,
	CDP_REPEAT_ALL,
};

/* The ioctls of the ps2cdvd driver: /dev/ps2cdvd, and /dev/ps2cdvdstat for the disc type. */
#define PS2CDVDIO_STREAM 0xC0185600      /* a CDP_STREAM_REQ */
#define PS2CDVDIO_READSUBQ 0xC0105601    /* the Q subchannel */
#define PS2CDVDIO_GETDISCTYPE 0x40045602 /* CDP_DISC_*, or a type the player does not play */

/* The disc types of PS2CDVDIO_GETDISCTYPE the player plays. */
#define CDP_DISC_PSCDDA 17   /* a PlayStation CD with audio tracks */
#define CDP_DISC_PS2CDDA 19  /* a PlayStation 2 CD with audio tracks */
#define CDP_DISC_SAWCDDA 112 /* "SAWCDAudio" */
#define CDP_DISC_CDDA 0xFD   /* an audio CD */

#define CDP_TRACKS_MAX DB_TRACKS_MAX
#define CDP_LIST_MAX 256

/* A position on the disc or in a track, in BCD. */
typedef struct {
	u_char track;
	u_char min;
	u_char sec;
	u_char frame;
} CDP_POS;

/* A track of the TOC. */
typedef struct {
	CDP_POS start; /* on the disc */
	CDP_POS time;  /* the length */
	u_int length;  /* in sectors */
	int is_data;   /* not an audio track */
} CDP_TRACK;

/* The state of the CD player, shared by the command interface and the play thread. */
typedef struct {
	int state;            /* CDP_STATE_*: the state asked for, CDP_STATE_NONE once the play thread has taken it */
	int busy;             /* the play thread is carrying out state: it takes no command */
	int thread_state;     /* CDP_STATE_PLAY, CDP_STATE_STOP or CDP_STATE_PAUSE */
	int search;           /* CDP_STATE_FORWARD, CDP_STATE_REWIND, or CDP_STATE_NONE */
	CDP_POS pos;          /* the position of play in the track, */
	CDP_POS disc_pos;     /* and on the disc */
	u_char index;         /* BCD index of the Q subchannel: 0 in the pregap, where the time counts down */
	int play_mode;        /* CDP_PLAY_* */
	int repeat_mode;      /* CDP_REPEAT_* */
	int list[CDP_LIST_MAX]; /* the play list: track numbers, 0 past the end */
	int list_index;
	int list_count;
	CDP_TRACK toc[CDP_TRACKS_MAX];
	volatile int toc_count; /* the entries of toc, data tracks included */
	int track_count;      /* the same, or -1 until the TOC is read */
	int audio_count;      /* the audio tracks among them */
	int lead_out;         /* the start of the lead-out in frames, 0 if unknown */
	char discid[10];      /* the CDDB disc id, in hexadecimal */
	int skip_first;       /* drop the first sector of the stream after a play command */
	int check_disc;       /* CdMediaCheck follows the drive: until the TOC is read, and after CDP_CMD_READ_TOC */
	volatile int disc_type; /* CDP_DISC_*, -1 until the TOC is read */
	int lsn;              /* the sector where the stream starts or seeks to */
	int fd;               /* the drive, open while the player plays */
	int stat_fd;          /* /dev/ps2cdvdstat */
	PLAYER_QUEUE queue;   /* the commands of the front end */
	PLAYER_QUEUE inner_queue; /* the ones the player gives itself, which go first */
} CDP_STATS;

extern CDP_STATS stats;

/* cdp_commandfunc.c */
extern pthread_mutex_t cdpMutex;
extern pthread_cond_t cdpWakeCond;
int cdpStartThread(int stat_fd);
int cdpEndThread(void);

/* cdp_comsubfunc.c */
int PosToFrames(const CDP_POS *pos);
int PosToSector(const CDP_POS *pos);
int MovePos(CDP_POS *pos, int seconds);
void ClearPos(void);
void StartPlay(int index);
void ResumePlay(void);
int GetTocIndex(int index);

/* cdp_playfunc.c */
int CdMediaCheck(void);
void StatsInit(void);
void StatsInitAll(void);
void GetPlayerCommand(void);
void QueueInnerCommand(int command, int param);
void AskStop(void);

/* cdp_playthread.c */
void cdpWakePlayThread(void);
void cdpStopPlayThread(void);
void *cdpPlayThread(void *arg);

/* cdp_tocread.c */
void ShufflePlayList(void);
void SetTocToPlayList(void);
int TocRead(int type);

/* libcdp.c */
int cdpSetPlayCommand(int command, int param);
int cdpSetPlayMode(int mode);
int cdpSetRepeatMode(int mode);

/* cdr_func.c */
int CdRippingStart(char *dir);
int CdRippingActive(void);
void CdRippingGetStat(int *status, int *track, int *progress);
int CdRippingCancel(void);

#ifdef __cplusplus
}
#endif

#endif
