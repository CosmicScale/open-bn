/* The command interface of the HDD player: the front end queues the commands here for the player thread. */

#include "hdp_common.h"

/*
 * Queues a player command and wakes the player thread. With commands waiting, it refuses fast forward and rewind, and
 * a resume after a resume. Returns 0, PLAYER_ERR_QUEUE if the command is refused, or PLAYER_ERR_PARAM.
 */
int hdpSetPlayCommand(int command, int param)
{
	static int last = HDP_CMD_STOP; /* the last command queued */

	if (command < 0 || command > HDP_CMD_COMPRESS)
		return PLAYER_ERR_PARAM;
	if (gHdpCommon.queue.count >= 2
	    && (command == HDP_CMD_FORWARD || command == HDP_CMD_REWIND
	        || (command == HDP_CMD_RESUME && last == HDP_CMD_RESUME)))
		return PLAYER_ERR_QUEUE;
	last = command;
	if (PlayerQueuePut(&gHdpCommon.queue, PLAYER_TYPE_PLAY, command, param) != 0)
		return PLAYER_ERR_QUEUE;
	hdpWakePlayThread();
	return 0;
}

/* Queues a change of the play list, HDP_LIST_*. */
int hdpSetPlayMode(int mode)
{
	if (mode != HDP_LIST_FOLDER && mode != HDP_LIST_SHUFFLE)
		return PLAYER_ERR_PARAM;
	return PlayerQueuePut(&gHdpCommon.queue, PLAYER_TYPE_PLAY_MODE, mode, 0);
}

/* Queues a change of the repeat mode, HDP_PLAY_IN_ORDER to HDP_PLAY_REPEAT_ALL. */
int hdpSetRepeatMode(int mode)
{
	if (mode < HDP_PLAY_IN_ORDER || mode > HDP_PLAY_REPEAT_ALL)
		return PLAYER_ERR_PARAM;
	return PlayerQueuePut(&gHdpCommon.queue, PLAYER_TYPE_REPEAT_MODE, mode, 0);
}
