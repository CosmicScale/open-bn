/*
 * Start and end of the play thread of the CD player.
 */

#include <unistd.h>
#include <pthread.h>
#include "cdp_common.h"

static pthread_t cdpcore = 0;
pthread_mutex_t cdpMutex;
pthread_cond_t cdpStatusCond;
pthread_cond_t cdpWriteCond;

void CdpInitWorkArea(void)
{
	int i;

	stats.state = CDP_STATE_NONE;
	stats.thread_state = CDP_STATE_STOP;
	stats.disp_track = 0;
	stats.disp_sec = 0;
	stats.disp_min = 0;
	for (i = 0; i < 8; i++) {
		stats.isrc[i] = 0;
	}
	stats.play_mode = 0;
	stats.repeat_mode = 0;
	for (i = 0; i < 256; i++) {
		stats.list[i] = 0;
	}
}

int cdpStartThread(int stat_fd, int arg)
{
	int ret;

	stats.stat_fd = stat_fd;
	stats.thread_arg = arg;
	CdpInitWorkArea();
	StatsInitAll();
	stats.unk_0BF8 = 0;
	stats.prev_open = 0;
	stats.fd = -1;
	InitPlayer();
	ret = InitQueue(&stats.queue, &stats.result);
	if (ret == 1 && InitInnerQueue(&stats.inner_queue, &stats.inner_result) == 1) {
		pthread_mutex_init(&cdpMutex, NULL);
		pthread_cond_init(&cdpStatusCond, NULL);
		pthread_cond_init(&cdpWriteCond, NULL);
		return pthread_create(&cdpcore, NULL, (void *(*)(void *))_CDDAPlayTh, NULL);
	}
	return 1;
}

int cdpEndThread(void)
{
	int i;
	void *status;

	if (stats.fd >= 0) {
		close(stats.fd);
		stats.fd = -1;
	}
	if (stats.thread_state != CDP_STATE_STOP) {
		stats.state = CDP_STATE_STOP;
	}
	for (i = 0; i < 10; i++) {
		if (stats.thread_state == CDP_STATE_STOP) {
			break;
		}
		usleep(100000);
	}
	_CDDAExitTh();
	pthread_join(cdpcore, &status);
	pthread_cond_destroy(&cdpStatusCond);
	pthread_cond_destroy(&cdpWriteCond);
	pthread_mutex_destroy(&cdpMutex);
	StatsInitAll();
	return 1;
}

void cdpStatusOut(void)
{
	int i, found;

	found = 0;
	if (stats.info == 1) {
		return;
	}
	for (i = stats.list_index; i < stats.list_count; i++) {
		if (stats.list[i] == btoi(stats.pos[0])) {
			found = 1;
			break;
		}
	}
	if (found == 1) {
		stats.disp_track = i + 1;
	}
	if (stats.play_mode) {
		stats.disp_track = stats.list[stats.list_index];
	}
	SetPlayTimeData();
	stats.disp_count = stats.list_count;
}
