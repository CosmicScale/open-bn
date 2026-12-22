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

/* A command of the player, queued by the cdpSet* functions. */
typedef struct {
	/* 0x00 */ int id;
	/* 0x04 */ int type;
	/* 0x08 */ int command;
	/* 0x0C */ int param;
} CDP_COMMAND; /* size = 0x10 */

/* The kinds of command (CDP_COMMAND.type). */
enum {
	CDP_TYPE_PLAY = 1,
	CDP_TYPE_PLAY_MODE,
	CDP_TYPE_REPEAT_MODE,
	CDP_TYPE_PLAY_TIME_MODE,
	CDP_TYPE_SPECIAL,
};

/* The commands of CDP_TYPE_PLAY (cdpSetPlayCommand); the values from 1 to 5 also name the states of CDP_STATS. */
enum {
	CDP_CMD_RESUME = 0, /* ends fast forward or rewind, as any command but those two */
	CDP_CMD_PLAY = 1,
	CDP_CMD_STOP = 2,
	CDP_CMD_PAUSE = 3,
	CDP_CMD_FORWARD = 4,
	CDP_CMD_REWIND = 5,
	CDP_CMD_READ_TOC = 6,
	CDP_CMD_NEXT = 16, /* the next entry of the play list */
	CDP_CMD_PREV = 17, /* the start of the entry, or the previous one in its first seconds */
	CDP_CMD_FIRST = 18,
	CDP_CMD_LAST = 19,
	CDP_CMD_SELECT = 20,         /* the entry param, from 1 */
	CDP_CMD_PROGRAM_ADD = 32,    /* adds the track param to the program */
	CDP_CMD_PROGRAM_DELETE = 33, /* removes the entry param, from 1 */
	CDP_CMD_PROGRAM_CLEAR = 34,
	CDP_CMD_LIST_TOC = 35, /* the play list of the tracks in the order of the TOC */
};

/* The commands of CDP_TYPE_SPECIAL (cdpSetSpecialCommand). */
enum {
	CDP_CMD_TRAY_OPEN = 48,
	CDP_CMD_TRAY_CLOSE = 49,
	CDP_CMD_VOLUME = 50,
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
	CDP_PLAY_NORMAL,
	CDP_PLAY_PROGRAM, /* the tracks the user chose, CDP_CMD_PROGRAM_* */
	CDP_PLAY_SHUFFLE,
};

/* The repeat modes (cdpSetRepeatMode). */
enum {
	CDP_REPEAT_OFF,
	CDP_REPEAT_ONE,
	CDP_REPEAT_ALL,
};

/* The time modes (cdpSetPlayTimeMode): what SetPlayTimeData computes. */
enum {
	CDP_TIME_TRACK,
	CDP_TIME_TRACK_LEFT,
	CDP_TIME_LIST,
	CDP_TIME_LIST_LEFT,
};

/* The ioctls of the ps2cdvd driver: /dev/ps2cdvd, and /dev/ps2cdvdstat for the disc type. */
#define PS2CDVDIO_STREAM 0xC0185600      /* a CDP_STREAM_REQ */
#define PS2CDVDIO_READSUBQ 0xC0105601    /* the Q subchannel */
#define PS2CDVDIO_GETDISCTYPE 0x40045602 /* CDP_DISC_*, or a type the player does not play */

/* The disc types of PS2CDVDIO_GETDISCTYPE the player knows: no disc, and the ones it plays. */
#define CDP_DISC_NONE 0
#define CDP_DISC_PSCDDA 17   /* a PlayStation CD with audio tracks */
#define CDP_DISC_PS2CDDA 19  /* a PlayStation 2 CD with audio tracks */
#define CDP_DISC_SAWCDDA 112 /* "SAWCDAudio" */
#define CDP_DISC_CDDA 0xFD   /* an audio CD */

/* The data track bit of the control nibble, in the high bits of CDP_TRACK.ctrl[0]. */
#define CDP_CTRL_DATA (CDROM_DATA_TRACK << 4)

#define CDP_QUEUE_SIZE 10

/* A ring of commands. */
typedef struct {
	/* 0x00 */ CDP_COMMAND entry[CDP_QUEUE_SIZE];
	/* 0xA0 */ int write;
	/* 0xA4 */ int read;
	/* 0xA8 */ int count;
	/* 0xAC */ int next_id;
} CDP_QUEUE; /* size = 0xB0 */

/* The results of the last commands, a list linked by index from head to tail. */
typedef struct {
	/* 0x00 */ int count;
	/* 0x04 */ int head;
	/* 0x08 */ int tail;
	/* 0x0C */ struct {
		int id;
		int result;
		int next;
	} entry[CDP_QUEUE_SIZE];
} CDP_RESULT; /* size = 0x84 */

/* A track of the TOC, or the position of play (CDP_STATS.now). */
typedef struct {
	/* 0x00 */ u_char rel[4]; /* BCD track, minute, second, frame in the track: the length of a TOC track */
	/* 0x04 */ u_int length;  /* in sectors */
	/* 0x08 */ u_char pos[4]; /* BCD track, minute, second, frame on the disc: the start of a TOC track */
	/* 0x0C */ u_char ctrl[4]; /* [0]: the control bits of the TOC entry in the high nibble (CDP_CTRL_DATA) */
} CDP_TRACK; /* size = 0x10 */

/* The state of the CD player, shared by the command interface and the play thread. */
typedef struct {
	/* 0x0000 */ int state; /* CDP_STATE_*: the state asked for, CDP_STATE_NONE once the play thread has taken it */
	/* 0x0004 */ int info;
	/* 0x0008 */ int command_id;
	/* 0x000C */ int error;
	/* 0x0010 */ int unk_0010;
	/* 0x0014 */ int thread_state; /* CDP_STATE_PLAY, CDP_STATE_STOP or CDP_STATE_PAUSE */
	/* 0x0018 */ int search; /* CDP_STATE_FORWARD, CDP_STATE_REWIND, or CDP_STATE_NONE */
	/* 0x001C */ u_char unk_001C[0x100];
	/* 0x011C */ u_char pos[4]; /* BCD track, minute, second, frame in the track: the position of play */
	/* 0x0120 */ u_char mcn[8];
	/* 0x0128 */ u_char isrc[8];
	/* 0x0130 */ int play_mode; /* CDP_PLAY_* */
	/* 0x0134 */ int repeat_mode; /* CDP_REPEAT_* */
	/* 0x0138 */ int time_mode; /* CDP_TIME_* */
	/* 0x013C */ int list[256]; /* the play list: track numbers, 0 past the end */
	/* 0x053C */ int list_index;
	/* 0x0540 */ int list_count;
	/* 0x0544 */ int track_count;
	/* 0x0548 */ int toc_first; /* reported with track_count by PLAYER_CD_GET_TOC */
	/* 0x054C */ CDP_TRACK toc[99];
	/* 0x0B7C */ u_char disc_pos[4]; /* BCD track, minute, second, frame on the disc: the position of play */
	/* 0x0B80 */ u_char index; /* BCD index of the Q subchannel: 0 in the pregap, where the time counts down */
	/* 0x0B81 */ u_char unk_0B81; /* toggled by the play thread while it plays */
	/* 0x0B82 */ u_char unk_0B82[0x2];
	/* 0x0B84 */ int volume_set; /* SetMasterVolume has been called since play (re)started */
	/* 0x0B88 */ int digital_out; /* SetDigitalOutput has been called */
	/* 0x0B8C */ int stream_started; /* the stream of the drive has been started */
	/* 0x0B90 */ int unk_0B90;
	/* 0x0B94 */ int unk_0B94;
	/* 0x0B98 */ int unk_0B98; /* 0x4000 for CDP_DISC_CDDA and CDP_DISC_SAWCDDA, 0 for the others */
	/* 0x0B9C */ int volume; /* CDP_CMD_VOLUME */
	/* 0x0BA0 */ int unk_0BA0; /* special command 51 */
	/* 0x0BA4 */ int unk_0BA4;
	/* 0x0BA8 */ int unk_0BA8; /* toggled by special command 64 */
	/* 0x0BAC */ int skip_first; /* drop the first sector of the stream after a play command */
	/* 0x0BB0 */ int
	    check_disc; /* CdMediaCheck follows the drive: until the TOC is read, and after CDP_CMD_READ_TOC */
	/* 0x0BB4 */ volatile int disc_type; /* the media type of the drive, -1 until the TOC is read */
	/* 0x0BB8 */ volatile int prev_disc_type;
	/* 0x0BBC */ int unk_0BBC; /* only ever cleared: SetMasterVolume runs when the player opens while it is 0 */
	/* 0x0BC0 */ volatile int open; /* set by CPlayControl::InitInstance */
	/* 0x0BC4 */ volatile int prev_open;
	/* 0x0BC8 */ int disp_count; /* what cdpStatusOut computes: the entries of the play list, */
	/* 0x0BCC */ int disp_track; /* the entry being played from 1 (its track in a program or shuffle), */
	/* 0x0BD0 */ int disp_min; /* and the time of time_mode (SetPlayTimeData) */
	/* 0x0BD4 */ int disp_sec;
	/* 0x0BD8 */ u_char unk_0BD8[0x4];
	/* 0x0BDC */ int unk_0BDC; /* set by SetTocToPlayList */
	/* 0x0BE0 */ CDP_TRACK now;
	/* 0x0BF0 */ int lsn; /* the sector where the stream starts or seeks to */
	/* 0x0BF4 */ u_char unk_0BF4[0x4];
	/* 0x0BF8 */ int unk_0BF8;
	/* 0x0BFC */ int fd;
	/* 0x0C00 */ int stat_fd;
	/* 0x0C04 */ int thread_arg; /* the second argument of cdpStartThread */
	/* 0x0C08 */ CDP_QUEUE queue;
	/* 0x0CB8 */ CDP_RESULT result;
	/* 0x0D3C */ CDP_QUEUE inner_queue;
	/* 0x0DEC */ CDP_RESULT inner_result;
	/* 0x0E70 */ int lead_out; /* the start of the lead-out in frames, 0 if unknown */
	/* 0x0E74 */ u_char rawtoc[1024];
	/* 0x1274 */ volatile int toc_count; /* the entries of toc, data tracks included */
	/* 0x1278 */ struct cdrom_tocentry tocentry[100];
	/* 0x1728 */ struct cdrom_tochdr tochdr;
	/* 0x172A */ char discid[10];
} CDP_STATS; /* size = 0x1734 */

extern CDP_STATS stats;

/* debug trace of the CD player, empty in the release build */
#define CDP_DPRINTF(args)

/* cdp_commandfunc.c */
extern pthread_mutex_t cdpMutex;
extern pthread_cond_t cdpStatusCond;
extern pthread_cond_t cdpWriteCond;
void CdpInitWorkArea(void);
int cdpStartThread(int stat_fd, int arg);
int cdpEndThread(void);
void cdpStatusOut(void);

/* cdp_comsubfunc.c */
int GetSPDIF(void);
int InitPlayer(void);
void StartPlay(int track, int resume);
int ExitPlayer(void);
void SetMasterVolume(int mode, int volume);
void SetDigitalOutput(int on);
void SetDigitalOutDemute(int on);
void SetReverb(int mode);
int GetTocInfNum(int index);
void SetPlayTimeData(void);

/* cdp_daread.c */
int _sceCdGetError(void);
int _sceCddaStream(int mode, int sector, int count, u_char *buf);
int _sceCdReadSUBQ(u_char *q, u_char *stat);
int CDDAReadToDev(int sector, int count);
int CddaRead(int sector, int count, u_char *buf);
void CddaDivide(u_char *src, u_int size, u_short *left, u_short *right);
int SeekTrack(int index, int track);
int PlayInfo(int set);
void SetPlayTime(CDP_TRACK now, u_char track, int set);
int GetPlayInfo(u_char *pos, u_char *index);
void LastTrackFind(void);

/* cdp_playfunc.c */
int CdMediaCheck(void);
void StatsInit(void);
void StatsInitAll(void);
void GetPlayerCommand(void);
void PlayModeDivision(CDP_COMMAND c);
void BasicCommandDivision(CDP_COMMAND c);
void SpecialCommandDivision(CDP_COMMAND c);
void SonyStaderd(void);
int InitInnerQueue(CDP_QUEUE *queue, CDP_RESULT *result);
int SetCommandInnerQueue(int type, int command, int param);
int GetCommandInnerQueue(CDP_COMMAND *command);

/* cdp_playthread.c */
extern u_char pcmBuf[32 * CD_FRAMESIZE_RAW];
void readSUBQ(void);
void cdpStatusCondWait(void);
void _CDDAExitTh(void);
void _CDDAPlayTh(void);
int AddStreamBuff(void);
int PlayThreadEnd(void);
int StatusControl(int *step, int *mode);
int CDDAInit(void);
int CDDADataClear(void);

/* cdp_tocread.c */
int cdpGetTOC(char *toc);
int SetTocToPlayListOfShuffle(void);
int SetTocToPlayList(void);
int TocRead(int type);

/* libcdp.c */
int CommandQueueSet(CDP_COMMAND command);
int CommandQueueGet(CDP_COMMAND *command);
int SetCommandRusult(int id, int result);
int InitQueue(CDP_QUEUE *queue, CDP_RESULT *result);
int cdpSetPlayCommand(int command, int param);
int cdpSetPlayMode(int mode);
int cdpSetRepeatMode(int mode);
int cdpSetPlayTimeMode(int mode);
int cdpSetSpecialCommand(int command, int param);
int cdpGetCommandCheck(int id);

/* cdp_control.c */
int _sceCdGetToc(char *toc);
int _sceCdIntToPos(int i, u_char *p);
int _sceCdPosToInt(u_char track, u_char minute, u_char second, u_char frame);
int _sceCdTrayReq(int mode);

/* cdr_func.c */

/* The state of the ripping. */
typedef struct {
	/* 0x00000 */ int fd; /* the drive */
	/* 0x00004 */ int mode; /* as CdRippingStart was given it */
	/* 0x00008 */ int status; /* 1 started, 2 ripping, 0 done or cancelled */
	/* 0x0000C */ int track; /* percent of the current track */
	/* 0x00010 */ int progress; /* percent of the whole job */
	/* 0x00014 */ volatile int cancel;
	/* 0x00018 */ char dir[1024];
	/* 0x00418 */ char path[1024];
	/* 0x00818 */ struct cdrom_read_audio ra;
	/* 0x00828 */ struct cdrom_tochdr tochdr;
	/* 0x0082C */ struct cdrom_tocentry toc[100];
	/* 0x00CDC */ int lba[100];
	/* 0x00E6C */ u_char buf[32 * CD_FRAMESIZE_RAW];
} CDRIP; /* size = 0x1346C */

extern CDRIP cdrip;
int sighandle(int sig);
int GetTOC_LBA(struct cdrom_tochdr *hdr, struct cdrom_tocentry *ent);
int CdRippingThread(void *arg);
int CdRippingStart(int mode, char *dir, int play);
void CdRippingGetStat(int *status, int *track, int *progress);
int CdRippingCancel(void);

#ifdef __cplusplus
}
#endif

#endif
