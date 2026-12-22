/*
 * The OpenMG functions of the player: thin wrappers of the OpenMG calls of libusbpd.c that loop on the progress of a
 * conversion or a transfer, publish it in gHdpCommon (pdDone of pdTotal) and stop when gHdpCommon.pdStatus is set.
 */

#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "modules/player/hdp_common.h"
#include "modules/player/omgFunc.h"

int omgInit(void)
{
	return OpenMGInit();
}

int omgExit(void)
{
	return OpenMGFin();
}

int omgPcmToMqt(char *src, char *dst)
{
	return omgPcmToMqtBitrate(src, dst, 4);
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

	gHdpCommon.pdDone = 0;
	if (gHdpCommon.pdStatus != 0)
		return 0;
	ret = PcmToMQTStart(src, dst, codecModes[bitrate][0], codecModes[bitrate][1], &total, &done);
	if (ret != 0)
		return ret;
	gHdpCommon.pdTotal = total;
	if (gHdpCommon.pdStatus == 0) {
		while (done < total) {
			ret = PcmToMQTProgress(&total, &done);
			gHdpCommon.pdDone = done;
			if (ret < 0)
				return ret;
			usleep(10);
			if (gHdpCommon.pdStatus != 0)
				break;
		}
	}
	return PcmToMQTEnd(gHdpCommon.pdStatus);
}

int omgMqtToPcm(char *src)
{
	int size;
	unsigned char *buf;

	MQTtoPCMStart(src, "/opt0/bn/openmg/ripping.tur", &size);
	if (size < 0)
		return -1;
	buf = malloc(size);
	while (MQTtoPCMProgress(0, 0, buf, (unsigned int *)&size) == 0)
		;
	MQTtoPCMEnd();
	free(buf);
	return 0;
}

/* Checks the track path out to the portable device, with the rights of usageRule and the names of info. */
int omgCheckOut(char *path, char *usageRule, PD_TRACK_NAME *info)
{
	PD_CHECKOUT_INFO work;
	char id[32];
	unsigned int total, step;
	int ret = 0, err = 0, cancel = 0, retries = 0;

	bzero(&work, sizeof(work));
	gHdpCommon.pdDone = 0;
	if (gHdpCommon.pdStatus == 0) {
		ret = CheckoutToPDStart(path, usageRule, info, &work, id, &total);
		if (ret == 0) {
			gHdpCommon.pdTotal = total;
			while (gHdpCommon.pdDone < total) {
				err = CheckoutToPDProgress(&work, id, &step);
				usleep(10);
				if (err != 0) {
					cancel = 1;
					break;
				}
				gHdpCommon.pdDone += step;
				if (gHdpCommon.pdStatus != 0) {
					if (retries > 0)
						break;
					retries++;
				}
			}
			if (gHdpCommon.pdStatus != 0 && !cancel)
				cancel = 1;
			else
				gHdpCommon.pdDone++;
			ret = CheckoutToPDEnd(&work, info, id, cancel);
			if (err != 0)
				ret = err;
		}
	}
	sync();
	return ret;
}

/* Checks the track track of the portable device in. */
int omgCheckIn(int track)
{
	char *titles[8];
	int tracks[1];

	tracks[0] = track;
	return CheckinFromPD(1, titles, tracks);
}

/* Checks every track of the portable device in. */
int omgCheckInAll(void)
{
	int count, i, ret = -1;
	int *tracks;
	char **titles = NULL;

	count = PDGetTracks(1);
	if (count < 0)
		return -1;
	tracks = malloc(count * sizeof(int));
	if (tracks == NULL)
		goto end;
	for (i = 0; i < count; i++)
		tracks[i] = i + 1;
	titles = malloc(count * sizeof(char *));
	if (titles == NULL)
		goto end;
	for (i = 0; i < count; i++) {
		titles[i] = NULL;
		titles[i] = malloc(20);
		if (titles[i] == NULL)
			goto end;
	}
	ret = CheckinFromPD(count, titles, tracks);
end:
	if (tracks != NULL)
		free(tracks);
	if (titles != NULL) {
		for (i = 0; i < count; i++) {
			if (titles[i] != NULL)
				free(titles[i]);
			else
				break;
		}
		free(titles);
	}
	return ret;
}
