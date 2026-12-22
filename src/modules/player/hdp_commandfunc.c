/* The HDD player as the front end drives it: the threads, the play status and the time to show. */

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>

#include "hdp_common.h"

static pthread_t hdpcore = 0; /* the player thread, _HddPlayTh */
pthread_mutex_t hdpCompMutex = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t hdpCompCond = PTHREAD_COND_INITIALIZER;
static pthread_t hdpcomp = 0; /* the compression thread, _HddCompTh */

pthread_mutex_t hdpMutex;
pthread_cond_t hdpStatusCond;
pthread_cond_t hdpWriteCond;

void hdpInitWorkArea(void)
{
	gHdpCommon.status = HDP_STATE_NONE;
	gHdpCommon.threadState = HDP_STATE_STOP;
	gHdpCommon.playIndexOut = 0;
	gHdpCommon.dispSec = 0;
	gHdpCommon.dispMin = 0;
	gHdpCommon.listMode = HDP_LIST_FOLDER;
	gHdpCommon.playMode = 0;
	gHdpCommon.readBuf = 0;
	gHdpCommon.omgState = -1;
}

int hdpStartThread(int arg)
{
	gHdpCommon.threadArg = arg;
	hdpcore = 0;
	hdpInitWorkArea();
	if (hdpStatsInit() < 0)
		return -1;
	{
		int ret = hdpInitQueue(&gHdpCommon.commandQueue, &gHdpCommon.resultQueue);
		if (ret == 1) {
			if (hdpInitInnerQueue(&gHdpCommon.innerQueue, &gHdpCommon.innerResult) != ret)
				return ret;
			pthread_mutex_init(&hdpMutex, NULL);
			pthread_cond_init(&hdpStatusCond, NULL);
			pthread_cond_init(&hdpWriteCond, NULL);
			if (pthread_create(&hdpcomp, NULL, (void *(*)(void *))_HddCompTh, NULL) == 0)
				stCompStatus.exit = 0;
			pthread_create(&hdpcore, NULL, _HddPlayTh, NULL);
		}
	}
}

int hdpEndThread(void)
{
	void *status;

	if (hdpcomp != 0) {
		do {
			pthread_mutex_lock(&hdpCompMutex);
			stCompStatus.exit = 1;
			pthread_cond_signal(&hdpCompCond);
			pthread_mutex_unlock(&hdpCompMutex);
			if (stCompStatus.running == 0)
				break;
			usleep(1000);
		} while (1);
		pthread_join(hdpcomp, NULL);
		hdpcomp = 0;
	}
	hdpPlayThreadEnd();
	if (hdpcore != 0) {
		hdpStatusCondWait();
		pthread_join(hdpcore, &status);
		hdpcore = 0;
	}
	if (gHdpCommon.fp != NULL)
		fclose(gHdpCommon.fp);
	gHdpCommon.fp = NULL;
	if (gHdpCommon.fd != -1)
		close(gHdpCommon.fd);
	gHdpCommon.fd = -1;
	if (gHdpCommon.playList != NULL)
		free(gHdpCommon.playList);
	gHdpCommon.playList = NULL;
	if (gHdpCommon.toc != NULL)
		free(gHdpCommon.toc);
	gHdpCommon.toc = NULL;
	if (hdpStatsInit() < 0)
		return -1;
	if (hdpcore != 0) {
		hdpStatusCondWait();
		pthread_join(hdpcore, &status);
		hdpcore = 0;
	}
	pthread_cond_destroy(&hdpStatusCond);
	pthread_cond_destroy(&hdpWriteCond);
	pthread_mutex_destroy(&hdpMutex);
	pthread_cond_destroy(&hdpCompCond);
	pthread_mutex_destroy(&hdpCompMutex);
	return 1;
}

void hdpStatusOut(void)
{
	int i;
	int found;

	found = 0;
	if (gHdpCommon.subStatus == 1)
		return;
	for (i = gHdpCommon.playIndex; i < gHdpCommon.playEnd; i++) {
		if (gHdpCommon.playList[i] == gHdpCommon.time.track) {
			found = 1;
			break;
		}
	}
	if (found == 1)
		gHdpCommon.playIndexOut = i + 1;
	if (gHdpCommon.listMode != HDP_LIST_FOLDER)
		gHdpCommon.playIndexOut = gHdpCommon.playList[gHdpCommon.playIndex];
	hdpSetPlayTimeData();
	gHdpCommon.playEndOut = gHdpCommon.playEnd;
}

int hdpGetSPDIF(void)
{
	return 0;
}

void hdpStartPlay(int index, int resume)
{
	if (resume == 0) {
		gHdpCommon.time.track = gHdpCommon.toc[index].track;
		gHdpCommon.time.min = 0;
		gHdpCommon.time.sec = 0;
		gHdpCommon.time.frame = 0;
		gHdpCommon.startTime.track = gHdpCommon.toc[index].track;
		gHdpCommon.startTime.min = 0;
		gHdpCommon.startTime.sec = 0;
		gHdpCommon.startTime.frame = 0;
	} else if (gHdpCommon.time.track != gHdpCommon.startTime.track) {
		gHdpCommon.time.track = gHdpCommon.toc[index].track;
		gHdpCommon.time.min = 0;
		gHdpCommon.time.sec = 0;
		gHdpCommon.time.frame = 0;
		gHdpCommon.startTime.track = gHdpCommon.toc[index].track;
		gHdpCommon.startTime.min = 0;
		gHdpCommon.startTime.sec = 0;
		gHdpCommon.startTime.frame = 0;
	}
	if (hdpGetSPDIF() != 0)
		gHdpCommon.spdifMode = 2;
	else
		gHdpCommon.spdifMode = 15;
}

void hdpExitPlayer(void)
{
	hdpPlayThreadEnd();
}

void hdpSetMasterVolume(int channel, int volume)
{}

void hdpSetDigitalOutput(int on)
{}

void hdpSetDigitalOutDemute(int on)
{}

void hdpSetReverb(void)
{}

int hdpGetTocInfNum(int index)
{
	unsigned int i;
	int found;
	unsigned char track;

	found = -1;
	track = gHdpCommon.playList[index];
	if (track == 0)
		return -2;
	for (i = 0; i < gHdpCommon.tocNum; i++) {
		if (track == gHdpCommon.toc[i].track) {
			found = i;
			break;
		}
	}
	return found;
}

void hdpSetPlayTimeData(void)
{
	int i;
	unsigned int total;
	unsigned int elapsed;

	total = 0;
	switch (gHdpCommon.playTimeMode) {
	case 0: /* the elapsed time of the track */
		gHdpCommon.dispMin = btoi(gHdpCommon.time.min);
		gHdpCommon.dispSec = btoi(gHdpCommon.time.sec);
		break;
	case 1: /* the time left in the track */
		total = gHdpCommon.toc[hdpGetTocInfNum(gHdpCommon.playIndex)].size / CD_FRAMES;
		elapsed = btoi(gHdpCommon.time.min) * CD_SECS + btoi(gHdpCommon.time.sec);
		if (total >= elapsed) {
			total -= elapsed;
			gHdpCommon.dispMin = total / CD_SECS;
			gHdpCommon.dispSec = total % CD_SECS;
		} else {
			gHdpCommon.dispMin = 0;
			gHdpCommon.dispSec = 0;
		}
		break;
	case 2: /* the elapsed time of the list */
		for (i = 0; i < gHdpCommon.playIndex; i++)
			total += gHdpCommon.toc[hdpGetTocInfNum(i)].size;
		total /= CD_FRAMES;
		total += btoi(gHdpCommon.time.min) * CD_SECS + btoi(gHdpCommon.time.sec);
		gHdpCommon.dispMin = total / CD_SECS;
		gHdpCommon.dispSec = total % CD_SECS;
		break;
	case 3: /* the time left in the list */
		for (i = gHdpCommon.playIndex; i < gHdpCommon.playEnd; i++)
			total += gHdpCommon.toc[hdpGetTocInfNum(i)].size;
		total /= CD_FRAMES;
		elapsed = btoi(gHdpCommon.time.min) * CD_SECS + btoi(gHdpCommon.time.sec);
		if (total >= elapsed)
			total -= elapsed;
		gHdpCommon.dispMin = total / CD_SECS;
		gHdpCommon.dispSec = total % CD_SECS;
		break;
	}
}
