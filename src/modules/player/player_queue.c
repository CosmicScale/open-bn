/*
 * The queues of commands of the players: the front end fills them and the play threads empty them.
 */

#include <pthread.h>
#include "player_common.h"

static pthread_mutex_t queueMutex = PTHREAD_MUTEX_INITIALIZER;

void PlayerQueueInit(PLAYER_QUEUE *queue)
{
	queue->read = 0;
	queue->count = 0;
}

/* Adds a command to the queue. Returns 0, or PLAYER_ERR_QUEUE when the queue is full. */
int PlayerQueuePut(PLAYER_QUEUE *queue, int type, int command, int param)
{
	PLAYER_COMMAND *entry;
	int ret = PLAYER_ERR_QUEUE;

	pthread_mutex_lock(&queueMutex);
	if (queue->count < PLAYER_QUEUE_SIZE) {
		entry = &queue->entry[(queue->read + queue->count) % PLAYER_QUEUE_SIZE];
		entry->type = type;
		entry->command = command;
		entry->param = param;
		queue->count++;
		ret = 0;
	}
	pthread_mutex_unlock(&queueMutex);
	return ret;
}

/* Takes the oldest command off the queue. Returns 1, or 0 when the queue is empty. */
int PlayerQueueGet(PLAYER_QUEUE *queue, PLAYER_COMMAND *command)
{
	int ret = 0;

	pthread_mutex_lock(&queueMutex);
	if (queue->count > 0) {
		*command = queue->entry[queue->read];
		queue->read = (queue->read + 1) % PLAYER_QUEUE_SIZE;
		queue->count--;
		ret = 1;
	}
	pthread_mutex_unlock(&queueMutex);
	return ret;
}
