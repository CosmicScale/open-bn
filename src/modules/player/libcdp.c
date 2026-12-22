/*
 * The command interface of the CD player: the front end queues the commands here for the play thread.
 */

#include "cdp_common.h"

/* Queues a command, in place of the oldest one when the queue is full. Returns 0. */
static int QueueCommand(int type, int command, int param)
{
	PLAYER_COMMAND oldest;

	while (PlayerQueuePut(&stats.queue, type, command, param) != 0)
		PlayerQueueGet(&stats.queue, &oldest);
	return 0;
}

/*
 * Queues a play command. With commands waiting, it refuses fast forward and rewind, and a resume after a resume.
 * Returns 0, PLAYER_ERR_QUEUE if the command is refused, or PLAYER_ERR_PARAM.
 */
int cdpSetPlayCommand(int command, int param)
{
	static int last = CDP_CMD_STOP; /* the last command queued */

	if (command < 0 || command > CDP_CMD_LIST_TOC || param < 0 || param > CDP_LIST_MAX)
		return PLAYER_ERR_PARAM;
	if (stats.queue.count >= 2
	    && (command == CDP_CMD_FORWARD || command == CDP_CMD_REWIND
	        || (command == CDP_CMD_RESUME && last == CDP_CMD_RESUME)))
		return PLAYER_ERR_QUEUE;
	last = command;
	return QueueCommand(PLAYER_TYPE_PLAY, command, param);
}

/* Queues a change of the play mode, CDP_PLAY_*. */
int cdpSetPlayMode(int mode)
{
	if (mode != CDP_PLAY_NORMAL && mode != CDP_PLAY_SHUFFLE)
		return PLAYER_ERR_PARAM;
	return QueueCommand(PLAYER_TYPE_PLAY_MODE, mode, 0);
}

/* Queues a change of the repeat mode, CDP_REPEAT_*. */
int cdpSetRepeatMode(int mode)
{
	if (mode < CDP_REPEAT_OFF || mode > CDP_REPEAT_ALL)
		return PLAYER_ERR_PARAM;
	return QueueCommand(PLAYER_TYPE_REPEAT_MODE, mode, 0);
}
