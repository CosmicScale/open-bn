/*
 * The command interface of the CD player: the queue of the commands for the play thread and the list of their
 * results.
 */

#include "cdp_common.h"

static CDP_QUEUE *Queue = 0;
static CDP_RESULT *Result = 0;

/* Queues a command and returns its id, or -1 when it is refused. */
int CommandQueueSet(CDP_COMMAND command)
{
	static int oldCom = CDP_CMD_STOP;
	int id;

	if (Queue->count >= 2) {
		if (command.command == CDP_CMD_FORWARD || command.command == CDP_CMD_REWIND) {
			return -1;
		}
		if (command.command == CDP_CMD_RESUME && oldCom == CDP_CMD_RESUME) {
			return -1;
		}
	}
	oldCom = command.command;
	Queue->entry[Queue->write].id = Queue->next_id;
	Queue->entry[Queue->write].type = command.type;
	Queue->entry[Queue->write].command = command.command;
	Queue->entry[Queue->write].param = command.param;
	id = Queue->next_id;
	if (Queue->count != CDP_QUEUE_SIZE) {
		Queue->count++;
		Queue->write++;
	} else {
		Queue->write++;
		if (Queue->read >= CDP_QUEUE_SIZE - 1) {
			Queue->read = 0;
		} else {
			Queue->read++;
		}
	}
	if (Queue->write >= CDP_QUEUE_SIZE) {
		Queue->write = 0;
	}
	if (Queue->next_id == -1) {
		Queue->next_id = 1;
	} else {
		Queue->next_id++;
	}
	SetCommandRusult(id, 1);
	return id;
}

/* Takes the oldest command off the queue and returns its id, or -1 when the queue is empty. */
int CommandQueueGet(CDP_COMMAND *command)
{
	int id;

	if (Queue->count == 0) {
		return -1;
	}
	command->type = Queue->entry[Queue->read].type;
	command->command = Queue->entry[Queue->read].command;
	command->param = Queue->entry[Queue->read].param;
	id = Queue->entry[Queue->read].id;
	Queue->read++;
	if (Queue->read >= CDP_QUEUE_SIZE) {
		Queue->read = 0;
	}
	Queue->count--;
	return id;
}

/* Records the result of the command id, in place of the oldest result when the list is full. */
int SetCommandRusult(int id, int result)
{
	int i, n;

	n = Result->head;
	for (i = 0; i < Result->count; i++) {
		if (Result->entry[n].id == id) {
			Result->entry[n].result = result;
			return 1;
		}
		n = Result->entry[n].next;
	}
	if (Result->count == CDP_QUEUE_SIZE) {
		n = Result->head;
		Result->entry[n].id = id;
		Result->entry[n].result = result;
		Result->head = Result->entry[n].next;
		Result->entry[Result->tail].next = n;
		Result->tail = n;
	} else {
		for (i = 0; i < CDP_QUEUE_SIZE; i++) {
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

/* Sets the queue and the result list the functions of this file work on; returns -1 if others are set. */
int InitQueue(CDP_QUEUE *queue, CDP_RESULT *result)
{
	int i;

	if (Queue != 0) {
		return Queue == queue ? 1 : -1;
	}
	Queue = queue;
	Result = result;
	for (i = 0; i < CDP_QUEUE_SIZE; i++) {
		Queue->entry[i].command = 0;
		Queue->entry[i].param = 0;
		Result->entry[i].id = 0;
		Result->entry[i].result = 0;
		Result->entry[i].next = 0;
	}
	Queue->next_id = 1;
	Queue->read = 0;
	Queue->write = 0;
	Queue->count = 0;
	Result->head = 0;
	Result->tail = 0;
	Result->count = 0;
	return 1;
}

/* Queues a play command; returns its id, -3 if it is refused or -4 if it is out of range. */
int cdpSetPlayCommand(int command, int param)
{
	CDP_COMMAND c;
	int id;

	if ((command >= 0 && command < 36) && (param >= 0 && param <= 256)) {
		c.type = CDP_TYPE_PLAY;
		c.command = command;
		c.param = param;
		id = CommandQueueSet(c);
		return id == -1 ? -3 : id;
	}
	return -4;
}

int cdpSetPlayMode(int mode)
{
	CDP_COMMAND c;
	int id;

	if (mode >= 0 && mode < 3) {
		c.type = CDP_TYPE_PLAY_MODE;
		c.command = mode;
		c.param = 0;
		id = CommandQueueSet(c);
		return id == -1 ? -3 : id;
	}
	return -4;
}

int cdpSetRepeatMode(int mode)
{
	CDP_COMMAND c;
	int id;

	if (mode >= 0 && mode < 3) {
		c.type = CDP_TYPE_REPEAT_MODE;
		c.command = mode;
		c.param = 0;
		id = CommandQueueSet(c);
		return id == -1 ? -3 : id;
	}
	return -4;
}

int cdpSetPlayTimeMode(int mode)
{
	CDP_COMMAND c;
	int id;

	if (mode >= 0 && mode < 4) {
		c.type = CDP_TYPE_PLAY_TIME_MODE;
		c.command = mode;
		c.param = 0;
		id = CommandQueueSet(c);
		return id == -1 ? -3 : id;
	}
	return -4;
}

int cdpSetSpecialCommand(int command, int param)
{
	CDP_COMMAND c;
	int id;

	switch (command) {
	case CDP_CMD_TRAY_OPEN:
	case CDP_CMD_TRAY_CLOSE:
	case CDP_CMD_VOLUME:
	case 51:
	case 64:
	case 255:
		break;
	default:
		return -4;
	}
	c.type = CDP_TYPE_SPECIAL;
	c.command = command;
	c.param = param;
	id = CommandQueueSet(c);
	return id == -1 ? -3 : id;
}

/* Returns the result of the command id, or -2 if it is not in the list. */
int cdpGetCommandCheck(int id)
{
	int i, n, next;

	n = Result->head;
	if (Result->entry[n].id == id) {
		return Result->entry[n].result;
	}
	for (i = 0; i < Result->count - 1; i++) {
		next = Result->entry[n].next;
		if (Result->entry[next].id == id) {
			return Result->entry[next].result;
		}
		n = next;
	}
	return -2;
}
