/*
 * What the CD player and the HDD player share: the queues of their commands and the binary-coded decimal of their times.
 */

#ifndef PLAYER_COMMON_H
#define PLAYER_COMMON_H

#ifdef __cplusplus
extern "C" {
#endif

/* The kinds of command (PLAYER_COMMAND.type). */
enum {
	PLAYER_TYPE_PLAY,        /* command is a CDP_CMD_* or HDP_CMD_* */
	PLAYER_TYPE_PLAY_MODE,   /* command is a CDP_PLAY_* or HDP_LIST_* */
	PLAYER_TYPE_REPEAT_MODE, /* command is a CDP_REPEAT_* or HDP_PLAY_* */
};

typedef struct {
	int type;
	int command;
	int param;
} PLAYER_COMMAND;

#define PLAYER_QUEUE_SIZE 10

/* A ring of commands. */
typedef struct {
	PLAYER_COMMAND entry[PLAYER_QUEUE_SIZE];
	int read; /* the oldest entry */
	int count;
} PLAYER_QUEUE;

/* The errors of the functions that queue a command. */
#define PLAYER_ERR_QUEUE (-3) /* the queue is full or refused the command */
#define PLAYER_ERR_PARAM (-4) /* the command is out of range */

/* player_queue.c */
void PlayerQueueInit(PLAYER_QUEUE *queue);
int PlayerQueuePut(PLAYER_QUEUE *queue, int type, int command, int param);
int PlayerQueueGet(PLAYER_QUEUE *queue, PLAYER_COMMAND *command);

/* Binary-coded decimal. */
#define btoi(b) ((b) / 16 * 10 + (b) % 16)
#define itob(i) ((i) / 10 * 16 + (i) % 10)

#ifdef __cplusplus
}
#endif

#endif
