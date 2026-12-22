/* The command queue between the front end and the player thread of the HDD player. */

#include <pthread.h>

#include "libhdp.h"
#include "hdp_common.h"

#define HDP_PLAY_COMMAND_MAX HDP_CMD_COMPRESS

static HDP_COMMAND_QUEUE *Queue = NULL;
static HDP_RESULT_QUEUE *Result = NULL;

int hdpCommandQueueSet(HDP_COMMAND command)
{
	static int oldCom = HDP_CMD_STOP;
	int id;

	/* With commands waiting, refuse fast forward and rewind, and a resume after a resume. */
	if (Queue->count >= 2) {
		if (command.command == HDP_CMD_FORWARD || command.command == HDP_CMD_REWIND)
			return -1;
		if (command.command == HDP_CMD_RESUME && oldCom == HDP_CMD_RESUME)
			return -1;
	}
	oldCom = command.command;
	if (Queue->count >= HDP_QUEUE_SIZE)
		return -1;
	Queue->entry[Queue->in].id = Queue->nextId;
	Queue->entry[Queue->in].type = command.type;
	Queue->entry[Queue->in].command = command.command;
	Queue->entry[Queue->in].param = command.param;
	id = Queue->nextId;
	if (++Queue->in >= HDP_QUEUE_SIZE)
		Queue->in = 0;
	Queue->count++;
	if (Queue->nextId == -1)
		Queue->nextId = 1;
	else
		Queue->nextId++;
	hdpSetCommandResult(id, 1);
	return id;
}

int hdpCommandQueueGet(HDP_COMMAND *command)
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

int hdpSetCommandResult(int id, int result)
{
	int i;
	int n;

	n = Result->head;
	for (i = 0; i < Result->count; i++) {
		if (Result->entry[n].id == id) {
			Result->entry[n].result = result;
			return 1;
		}
		n = Result->entry[n].next;
	}
	if (Result->count == HDP_QUEUE_SIZE) {
		/* Reuse the oldest. */
		n = Result->head;
		Result->entry[n].id = id;
		Result->entry[n].result = result;
		Result->head = Result->entry[n].next;
		Result->entry[Result->tail].next = n;
		Result->tail = n;
	} else {
		for (i = 0; i < HDP_QUEUE_SIZE; i++) {
			if (Result->entry[i].id == 0) {
				n = Result->tail;
				Result->entry[n].next = i;
				Result->entry[i].id = id;
				Result->entry[i].result = result;
				Result->tail = i;
				Result->count++;
				break;
			}
		}
	}
	return 1;
}

int hdpInitQueue(HDP_COMMAND_QUEUE *queue, HDP_RESULT_QUEUE *result)
{
	int i;

	if (Queue != NULL)
		return Queue == queue ? 1 : -1;
	Queue = queue;
	Result = result;
	for (i = 0; i < HDP_QUEUE_SIZE; i++) {
		Queue->entry[i].command = 0;
		Queue->entry[i].param = 0;
		Result->entry[i].id = 0;
		Result->entry[i].result = 0;
		Result->entry[i].next = 0;
	}
	Queue->nextId = 1;
	Queue->out = 0;
	Queue->in = 0;
	Queue->count = 0;
	Result->head = 0;
	Result->tail = 0;
	Result->count = 0;
	return 1;
}

int hdpSetPlayCommand(int command, int param)
{
	HDP_COMMAND cmd;
	int id;

	if (command < 0 || command > HDP_PLAY_COMMAND_MAX)
		return HDP_ERR_PARAM;
	cmd.type = HDP_TYPE_PLAY;
	cmd.command = command;
	cmd.param = param;
	id = hdpCommandQueueSet(cmd);
	if (id == -1)
		return HDP_ERR_QUEUE;
	pthread_mutex_lock(&hdpMutex);
	pthread_cond_signal(&hdpStatusCond);
	pthread_mutex_unlock(&hdpMutex);
	return id;
}

int hdpSetPlayMode(int mode)
{
	HDP_COMMAND cmd;
	int id;

	if (mode >= 0 && mode < 3) {
		cmd.type = HDP_TYPE_PLAYMODE;
		cmd.command = mode;
		cmd.param = 0;
		id = hdpCommandQueueSet(cmd);
		return id == -1 ? HDP_ERR_QUEUE : id;
	}
	return HDP_ERR_PARAM;
}

int hdpSetRepeatMode(int mode)
{
	HDP_COMMAND cmd;
	int id;

	if (mode >= 0 && mode < 3) {
		cmd.type = HDP_TYPE_REPEATMODE;
		cmd.command = mode;
		cmd.param = 0;
		id = hdpCommandQueueSet(cmd);
		return id == -1 ? HDP_ERR_QUEUE : id;
	}
	return HDP_ERR_PARAM;
}

int hdpSetPlayTimeMode(int mode)
{
	HDP_COMMAND cmd;
	int id;

	if (mode >= 0 && mode < 4) {
		cmd.type = HDP_TYPE_PLAYTIMEMODE;
		cmd.command = mode;
		cmd.param = 0;
		id = hdpCommandQueueSet(cmd);
		return id == -1 ? HDP_ERR_QUEUE : id;
	}
	return HDP_ERR_PARAM;
}

int hdpSetSpecialCommand(int command, int param)
{
	HDP_COMMAND cmd;
	int id;

	if (command > 53)
		return HDP_ERR_PARAM;
	if (command < 51)
		return HDP_ERR_PARAM;
	cmd.type = HDP_TYPE_SPECIAL;
	cmd.command = command;
	cmd.param = param;
	id = hdpCommandQueueSet(cmd);
	return id == -1 ? HDP_ERR_QUEUE : id;
}

int hdpGetCommandCheck(int id)
{
	int i;
	int n;
	int next;

	n = Result->head;
	if (Result->entry[n].id == id)
		return Result->entry[n].result;
	for (i = 0; i < Result->count - 1; i++) {
		next = Result->entry[n].next;
		if (Result->entry[next].id == id)
			return Result->entry[next].result;
		n = next;
	}
	return -2;
}
