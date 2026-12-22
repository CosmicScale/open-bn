/*
 * Start and end of the play thread of the CD player.
 */

#include <unistd.h>
#include <pthread.h>
#include "cdp_common.h"

#define STOP_TRIES 10 /* of 0.1 s, until the player has stopped */

static pthread_t playThread = 0;
pthread_mutex_t cdpMutex;
pthread_cond_t cdpWakeCond;

/* Starts the CD player; stat_fd is /dev/ps2cdvdstat. Returns 0 on success. */
int cdpStartThread(int stat_fd)
{
	stats.stat_fd = stat_fd;
	StatsInitAll();
	stats.fd = -1;
	PlayerQueueInit(&stats.queue);
	PlayerQueueInit(&stats.inner_queue);
	pthread_mutex_init(&cdpMutex, NULL);
	pthread_cond_init(&cdpWakeCond, NULL);
	return pthread_create(&playThread, NULL, cdpPlayThread, NULL);
}

int cdpEndThread(void)
{
	int i;

	if (stats.fd >= 0) {
		close(stats.fd);
		stats.fd = -1;
	}
	if (stats.thread_state != CDP_STATE_STOP)
		stats.state = CDP_STATE_STOP;
	for (i = 0; i < STOP_TRIES && stats.thread_state != CDP_STATE_STOP; i++)
		usleep(100000);
	cdpStopPlayThread();
	pthread_join(playThread, NULL);
	pthread_cond_destroy(&cdpWakeCond);
	pthread_mutex_destroy(&cdpMutex);
	StatsInitAll();
	return 1;
}
