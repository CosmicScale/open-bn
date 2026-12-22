/* The command queue of the HDD player: the commands the front end sends to the player thread, and the results
   the thread sets for them. */

#ifndef LIBHDP_H
#define LIBHDP_H

#ifdef __cplusplus
extern "C" {
#endif

#define HDP_QUEUE_SIZE 10

/* The kinds of command, HDP_COMMAND.type. */
enum {
	HDP_TYPE_PLAY = 1,     /* a player command, hdpSetPlayCommand */
	HDP_TYPE_PLAYMODE,     /* hdpSetPlayMode */
	HDP_TYPE_REPEATMODE,   /* hdpSetRepeatMode */
	HDP_TYPE_PLAYTIMEMODE, /* hdpSetPlayTimeMode */
	HDP_TYPE_SPECIAL,      /* hdpSetSpecialCommand */
};

/* The commands of HDP_TYPE_PLAY (hdpSetPlayCommand); the values from 1 to 5 also name the states of HDP_COMMON. A
   param "entry" is an entry of the play list, from 1. */
enum {
	HDP_CMD_RESUME = 0, /* ends fast forward or rewind, as any command but those two */
	HDP_CMD_PLAY = 1,   /* from the entry param, or from the first with 0 */
	HDP_CMD_STOP = 2,
	HDP_CMD_PAUSE = 3,
	HDP_CMD_FORWARD = 4,
	HDP_CMD_REWIND = 5,
	HDP_CMD_NEXT = 16, /* the next entry of the play list */
	HDP_CMD_PREV = 17, /* the start of the entry, or the previous one in its first seconds */
	HDP_CMD_FIRST = 18,
	HDP_CMD_LAST = 19,
	HDP_CMD_SELECT = 20,         /* the entry param */
	HDP_CMD_PROGRAM_ADD = 32,    /* adds the track param to the program */
	HDP_CMD_PROGRAM_DELETE = 33, /* removes the entry param */
	HDP_CMD_PROGRAM_CLEAR = 34,
	HDP_CMD_LIST_TOC = 35,       /* back to the first entry of the play list */
	HDP_CMD_COMPRESS_ALL = 48,   /* compresses the PCM tracks of the folder to OpenMG, then deletes them */
	HDP_CMD_CHECKOUT = 49,       /* checks out the entry param to the portable device, compressed if needed */
	HDP_CMD_CHECKIN = 50,        /* checks in the track param from the portable device, all of them with 0 */
	HDP_CMD_PD_READ = 55,        /* reads the tracks of the portable device into the jukebox database */
	HDP_CMD_TRACK_INFO = 56,     /* reads the rights and the audio format of the entry param */
	HDP_CMD_READ_TOC = 57,       /* reads the tracks of the folder or of the favorites (hdpSetTocData) */
	HDP_CMD_DELETE = 58,         /* deletes the entry param, or with param -n the n tracks of the folder */
	HDP_CMD_PD_DELETE = 59,      /* deletes the track param of the portable device */
	HDP_CMD_PD_DELETE_ALL = 60,
	HDP_CMD_MAKE_AREA = 61,      /* creates the partition of the tracks and mounts it on /opt2 */
	HDP_CMD_CHECKOUT_TEST = 62,  /* result 1 if every track of the play list can be checked out, -1 if not */
	HDP_CMD_MOUNT_AREA = 64,     /* mounts the partition of the tracks and opens or closes the OpenMG library */
	HDP_CMD_COMPRESS = 65,       /* compresses the track param of the folder of _HddCompTh to OpenMG */
};

/* The commands of HDP_TYPE_SPECIAL (hdpSetSpecialCommand): 51 to 53. */
enum {
	HDP_CMD_VOLUME = 51,
};

/* The play lists (hdpSetPlayMode, HDP_COMMON.listMode). */
enum {
	HDP_LIST_FOLDER,  /* the tracks of the folder */
	HDP_LIST_PROGRAM, /* the tracks the user chose, HDP_CMD_PROGRAM_* */
	HDP_LIST_SHUFFLE,
};

/* The results of hdpSetPlayCommand and the others. */
#define HDP_ERR_QUEUE (-3) /* the queue is full or refused the command */
#define HDP_ERR_PARAM (-4) /* the command is out of range */

typedef struct {
	/* 0x00 */ int id; /* given by hdpCommandQueueSet */
	/* 0x04 */ int type;
	/* 0x08 */ int command;
	/* 0x0C */ int param;
} HDP_COMMAND; /* size = 0x10 */

typedef struct {
	/* 0x00 */ HDP_COMMAND entry[HDP_QUEUE_SIZE];
	/* 0xA0 */ int in;     /* the next entry written */
	/* 0xA4 */ int out;    /* the next entry read */
	/* 0xA8 */ int count;
	/* 0xAC */ int nextId; /* the id of the next command, 1 to -1 */
} HDP_COMMAND_QUEUE; /* size = 0xB0 */

/* The results of the last HDP_QUEUE_SIZE commands, a list in the order they were queued. */
typedef struct {
	/* 0x00 */ int count;
	/* 0x04 */ int head; /* the oldest */
	/* 0x08 */ int tail; /* the newest */
	struct {
		/* 0x00 */ int id; /* 0: a free entry */
		/* 0x04 */ int result;
		/* 0x08 */ int next;
	} entry[HDP_QUEUE_SIZE]; /* 0x0C */
} HDP_RESULT_QUEUE; /* size = 0x84 */

int hdpCommandQueueSet(HDP_COMMAND command);
int hdpCommandQueueGet(HDP_COMMAND *command);
int hdpSetCommandResult(int id, int result);
int hdpInitQueue(HDP_COMMAND_QUEUE *queue, HDP_RESULT_QUEUE *result);
int hdpSetPlayCommand(int command, int param);
int hdpSetPlayMode(int mode);
int hdpSetRepeatMode(int mode);
int hdpSetPlayTimeMode(int mode);
int hdpSetSpecialCommand(int command, int param);
int hdpGetCommandCheck(int id);

#ifdef __cplusplus
}
#endif

#endif
