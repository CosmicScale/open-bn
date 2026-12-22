/*
 * The OpenMG functions of the player: thin wrappers of the OpenMG calls of libusbpd.c that loop on the progress of a
 * conversion or a transfer, publish it in gHdpCommon (jobDone of jobTotal) and stop when gHdpCommon.jobStatus is set.
 */

#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "modules/player/hdp_common.h"
#include "modules/player/omgFunc.h"

#define PROGRESS_WAIT 10 /* us, between two steps of a job: lets the other threads run */

int omgInit(void)
{
	return OpenMGInit();
}

int omgExit(void)
{
	return OpenMGFin();
}

/* Converts the PCM file src to the ATRAC3 file dst at the bitrate index bitrate (0-7). */
int omgPcmToMqtBitrate(char *src, char *dst, int bitrate)
{
	/* the codec mode and the stereo flag of each bitrate */
	static int codecModes[8][2] = {
		{ 0, 0 },
		{ 1, 0 },
		{ 2, 0 },
		{ 3, 0 },
		{ 4, 1 },
		{ 5, 1 },
		{ 6, 1 },
		{ 7, 1 },
	};
	unsigned int total, done;
	int ret;

	gHdpCommon.jobDone = 0;
	if (gHdpCommon.jobStatus != HDP_JOB_NONE)
		return 0;
	ret = PcmToMQTStart(src, dst, codecModes[bitrate][0], codecModes[bitrate][1], &total, &done);
	if (ret != 0)
		return ret;
	gHdpCommon.jobTotal = total;
	if (gHdpCommon.jobStatus == HDP_JOB_NONE) {
		while (done < total) {
			ret = PcmToMQTProgress(&total, &done);
			gHdpCommon.jobDone = done;
			if (ret != 0)
				return ret;
			usleep(PROGRESS_WAIT);
			if (gHdpCommon.jobStatus != HDP_JOB_NONE)
				break;
		}
	}
	return PcmToMQTEnd(gHdpCommon.jobStatus);
}

/* Checks the track path out to the portable device, with the rights of usageRule and the names of info. */
int omgCheckOut(char *path, char *usageRule, PD_TRACK_NAME *info)
{
	PD_CHECKOUT_INFO work;
	char id[32];
	unsigned int total, step;
	int ret = 0, err = 0, cancel = 0, retries = 0;

	bzero(&work, sizeof(work));
	gHdpCommon.jobDone = 0;
	if (gHdpCommon.jobStatus == HDP_JOB_NONE) {
		ret = CheckoutToPDStart(path, usageRule, info, &work, id, &total);
		if (ret == 0) {
			gHdpCommon.jobTotal = total;
			while (gHdpCommon.jobDone < total) {
				err = CheckoutToPDProgress(&step);
				usleep(PROGRESS_WAIT);
				if (err != 0) {
					cancel = 1;
					break;
				}
				gHdpCommon.jobDone += step;
				if (gHdpCommon.jobStatus != HDP_JOB_NONE) {
					if (retries > 0)
						break;
					retries++;
				}
			}
			if (gHdpCommon.jobStatus != HDP_JOB_NONE && !cancel)
				cancel = 1;
			else
				gHdpCommon.jobDone++;
			ret = CheckoutToPDEnd(&work, id, cancel);
			if (err != 0)
				ret = err;
		}
	}
	sync();
	return ret;
}

/* Checks the track number track of the portable device in. */
int omgCheckIn(int track)
{
	return CheckinFromPD(1, &track);
}

/* Checks every track of the portable device in. */
int omgCheckInAll(void)
{
	int count, i, ret;
	int *tracks;

	count = PDGetTracks(1);
	if (count < 0)
		return -1;
	tracks = malloc(count * sizeof(int));
	if (tracks == NULL)
		return -1;
	for (i = 0; i < count; i++)
		tracks[i] = i + 1;
	ret = CheckinFromPD(count, tracks);
	free(tracks);
	return ret;
}
