/*
 * The portable devices on USB (Net MD recorders through the usbpd driver) and the OpenMG glue of the
 * player: conversion of the PCM tracks to ATRAC3 (MQT files) and back, check-out of a track to the device and
 * check-in of the device tracks, with the bookkeeping in the jukebox database.
 */

#ifndef LIBUSBPD_H
#define LIBUSBPD_H

#include <time.h>
#include "modules/player/tcore/tc_types.h"
#include "modules/player/tcore/tc_mqt.h"
#include "modules/player/tcore/tc_restore.h"
#include "modules/player/tcore/tc_right_status.h"
#include "modules/player/tcore/tc_setup.h"
#include "modules/player/nwwm/nwwmee/AVC.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A track checked out to the device, as the OpenMG core reports it and the database keeps it. */
typedef struct {
	/* 0x00 */ int pd_type; /* tc_pd_type_t */
	/* 0x04 */ unsigned char mgid[16];
	/* 0x14 */ unsigned char contentid[20];
	/* 0x28 */ unsigned char hashid[8];
	/* 0x30 */ int fileno;
} PD_CHECKOUT_INFO; /* size = 0x34 */

/* A device track to check in. */
typedef struct {
	/* 0x00 */ struct tc_mqt_context *mqt_context; /* the MQT file it was checked out from */
	/* 0x04 */ unsigned int track_no;              /* its ATRAC3 track */
	/* 0x08 */ char *url;                          /* its usage rule file */
	/* 0x0C */ PD_CHECKOUT_INFO *info;
	/* 0x10 */ int pd_track; /* the track number on the device, from 1 */
	/* 0x14 */ int result; /* the tc_result_t of the check-in of this track */
} PD_CHECKIN_TRACK; /* size = 0x18 */

/* The names of a track checked out to the device, given to the OpenMG core. */
typedef struct {
	/* 0x00 */ char *half_title; /* the title in half-width characters, made from title when NULL */
	/* 0x04 */ char *title;
	/* 0x08 */ char *artist;
	/* 0x0C */ char *album;
	/* 0x10 */ char *genre;
	/* 0x14 */ char *comment;
} PD_TRACK_NAME; /* size = 0x18 */

/* A track of the portable device, as PDGetTrackInfo reads it. */
typedef struct {
	/* 0x00 */ char codec[16]; /* "AT1" for ATRAC1, else ATRAC3 */
	/* 0x10 */ int channels;
	/* 0x14 */ int bitrate; /* in kbps */
	/* 0x18 */ int groups; /* the length in sound groups, scaled by the codec */
	/* 0x1C */ int length;     /* in milliseconds */
	/* 0x20 */ unsigned char reserved[0x50];
} PD_TRACK_INFO; /* size = 0x70 */

/* The usage rule of the ripped tracks. */
#define RIPPING_USAGE_RULE "/opt0/bn/openmg/ripping.tur"

/* What PDGetTracks and PDGetMediaStatus return without a disc, besides -1 without a device. */
#define PD_NO_DISC (-4)
#define PD_CONNECTING (-8) /* the disc does not answer yet */

/* The check-out and check-in errors of the player, among those of the core (tc_result_t). */
#define PD_ERR_TOO_SHORT (-405)
#define PD_ERR_WRITE_PROTECTED (-407)

int OpenMGInit(void);
int OpenMGFin(void);
int CheckoutToPDStart(char *path, char *usageRule, PD_TRACK_NAME *name, PD_CHECKOUT_INFO *work, void *id,
    unsigned int *total);
int CheckoutToPDProgress(unsigned int *step);
int CheckoutToPDEnd(PD_CHECKOUT_INFO *work, void *id, int cancel);
int CheckinFromPD(int count, int *tracks);
int PcmToMQTStart(char *src, char *dst, int mode, int stereo, unsigned int *total, unsigned int *done);
int PcmToMQTProgress(unsigned int *total, unsigned int *done);
int PcmToMQTEnd(int cancel);
int MQTtoPCMStart(char *path, char *usageRule, int *blockSize);
int MQTtoPCMProgress(int seek, int ms, unsigned char *buf, unsigned int *size);
int MQTtoPCMEnd(void);
int PDAllDelete(void);
int PDDeleteTrack(int track);
int PDGetTracks(int scan);
int PDGetMediaStatus(int scan);
int MQTGetRightInfo(char *path, char *usageRule, tc_right_status_t *right);
int MQTGetATRAC3Info(char *path, tc_audio_info_t *info);
int PDGetTrackName(char *name, int *track, int kind, int scan);
int PDGetArtistName(char *name, int *track, int kind, int scan);
int PDGetType(int scan);
int PDGetTrackInfo(PD_TRACK_INFO *info, int *track, int scan);

#ifdef __cplusplus
}
#endif

#endif
