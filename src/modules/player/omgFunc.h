/*
 * omgFunc.c: the OpenMG side of the player (libusbpd.c): the ATRAC3 conversions of the hard disk tracks and the
 * check-out and check-in of the tracks of a portable device, with their progress in gHdpCommon.
 */

#ifndef OMGFUNC_H
#define OMGFUNC_H

#include "modules/player/libusbpd.h"

#ifdef __cplusplus
extern "C" {
#endif

int omgInit(void);
int omgExit(void);
int omgPcmToMqt(char *src, char *dst);
int omgPcmToMqtBitrate(char *src, char *dst, int bitrate);
int omgMqtToPcm(char *src);
int omgCheckOut(char *path, char *usageRule, PD_TRACK_NAME *info);
int omgCheckIn(int track);
int omgCheckInAll(void);

#ifdef __cplusplus
}
#endif

#endif
