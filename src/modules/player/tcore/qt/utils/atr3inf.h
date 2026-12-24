/*
 * ATRAC3 parameters of the QT library: channel mode and bit rate of a track.
 */
#ifndef ATR3INF_H
#define ATR3INF_H

#include <sys/types.h>

/* The ATRAC3 parameters of one bit rate. */
typedef struct {
	u_int mode;       /* channel mode: 0 default, 1 mono, 2 stereo, 3 joint stereo */
	u_int bitrate;    /* kbps */
	u_int quality;    /* index of the bit rate, 0 (33 kbps) to 7 (176 kbps) */
	u_int bytesPerSU; /* bytes of one sound unit */
	u_int suPerBlock; /* sound units in one block */
} Atr3Inf;

int mqtSetAt3Mode(int mode, u_char *flags);
int mqtGetAt3Mode(u_char flags, int *mode);
int mqtIsAtr3LastSampleInChunk(u_int sample, Atr3Inf *inf);
int mqtGetAtr3Inf(u_int mode, u_int bitrate, Atr3Inf *inf);

#endif
