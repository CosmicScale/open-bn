/* Start and end of the threads of the HDD player. */

#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>

#include "hdp_common.h"

static pthread_t playThread = 0;     /* hdpPlayThread */
static pthread_t compressThread = 0; /* hdpCompressThread */
pthread_mutex_t hdpCompMutex = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t hdpCompCond = PTHREAD_COND_INITIALIZER;
pthread_mutex_t hdpMutex;
pthread_cond_t hdpWakeCond;
pthread_cond_t hdpRoomCond;

/* Starts the HDD player. Returns 0 on success. */
int hdpStartThread(void)
{
	gHdpCommon.omgState = HDP_OMG_BUSY;
	hdpStatsInit();
	PlayerQueueInit(&gHdpCommon.queue);
	PlayerQueueInit(&gHdpCommon.innerQueue);
	pthread_mutex_init(&hdpMutex, NULL);
	pthread_cond_init(&hdpWakeCond, NULL);
	pthread_cond_init(&hdpRoomCond, NULL);
	stCompStatus.running = 1;
	stCompStatus.request = HDP_COMP_RUN;
	if (pthread_create(&compressThread, NULL, hdpCompressThread, NULL) != 0)
		compressThread = 0;
	return pthread_create(&playThread, NULL, hdpPlayThread, NULL);
}

int hdpEndThread(void)
{
	if (compressThread != 0) {
		while (stCompStatus.running) {
			pthread_mutex_lock(&hdpCompMutex);
			stCompStatus.request = HDP_COMP_EXIT;
			pthread_cond_signal(&hdpCompCond);
			pthread_mutex_unlock(&hdpCompMutex);
			usleep(1000);
		}
		pthread_join(compressThread, NULL);
		compressThread = 0;
	}
	hdpStopPlayThread();
	if (playThread != 0) {
		hdpWakePlayThread();
		pthread_join(playThread, NULL);
		playThread = 0;
	}
	if (gHdpCommon.fd != -1)
		close(gHdpCommon.fd);
	free(gHdpCommon.playList);
	free(gHdpCommon.toc);
	hdpStatsInit();
	pthread_cond_destroy(&hdpWakeCond);
	pthread_cond_destroy(&hdpRoomCond);
	pthread_mutex_destroy(&hdpMutex);
	pthread_cond_destroy(&hdpCompCond);
	pthread_mutex_destroy(&hdpCompMutex);
	return 1;
}
