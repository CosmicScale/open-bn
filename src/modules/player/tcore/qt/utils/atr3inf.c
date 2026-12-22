/*
 * ATRAC3 parameters of the QT library: the channel mode flags of a track and the table of the supported bit rates.
 */
#include <stdio.h>

#include "atr3inf.h"
#include "../common/mqt_common.h"

/* Converts a channel mode to the flags of the track header. */
int mqtSetAt3Mode(int mode, u_char *flags)
{
	if (mode == 3) {
		*flags = 1;
	} else if (mode == 2) {
		*flags = 3;
	} else if (mode == 1) {
		*flags = 0;
	} else {
		return 14;
	}
	return 1;
}

/* Converts the flags of the track header to a channel mode. */
int mqtGetAt3Mode(u_char flags, int *mode)
{
	if (!(flags & 1)) {
		*mode = 1;
	} else if (!(flags & 2)) {
		*mode = 3;
	} else {
		*mode = 2;
	}
	return 1;
}

static void printAtr3Inf(Atr3Inf *inf)
{
	switch (inf->mode) {
	case 0:
		printf("mode:default ");
		break;
	case 1:
		printf("mode:mono ");
		break;
	case 2:
		printf("mode:stereo ");
		break;
	case 3:
		printf("mode:joint ");
		break;
	default:
		printf("mode:invalid ");
		break;
	}
	printf("bitrate:%d ", inf->bitrate);
	printf("quality:%d ", inf->quality);
	printf("bytes/SU:%d ", inf->bytesPerSU);
	printf("SU/BLOCK:%d\n", inf->suPerBlock);
}

/* Whether sample is the last one of a chunk: at the start of a block or at the end of its first 8 KB. */
int mqtIsAtr3LastSampleInChunk(u_int sample, Atr3Inf *inf)
{
	u_int chunk = (8192 / inf->bytesPerSU) * inf->bytesPerSU;
	u_int blockSize = inf->bytesPerSU * inf->suPerBlock;
	unsigned long long offset = (sample * inf->bytesPerSU) % blockSize;

	if (offset == 0 || offset == chunk) {
		return 1;
	}
	return 0;
}

/* Fills inf with the parameters of the given channel mode and bit rate. */
int mqtGetAtr3Inf(u_int mode, u_int bitrate, Atr3Inf *inf)
{
	if (inf == NULL) {
		return 8;
	}
	switch (bitrate) {
	case 33:
		if (mode != 3) {
			return 14;
		}
		inf->mode = mode;
		inf->bitrate = bitrate;
		inf->quality = 0;
		inf->bytesPerSU = 96;
		inf->suPerBlock = 169;
		break;
	case 47:
		if (mode != 3) {
			return 14;
		}
		inf->mode = mode;
		inf->bitrate = bitrate;
		inf->quality = 1;
		inf->bytesPerSU = 136;
		inf->suPerBlock = 119;
		break;
	case 66:
		if (mode != 3) {
			return 14;
		}
		inf->mode = mode;
		inf->bitrate = bitrate;
		inf->quality = 2;
		inf->bytesPerSU = 192;
		inf->suPerBlock = 84;
		break;
	case 94:
		if (mode != 3) {
			return 14;
		}
		inf->mode = mode;
		inf->bitrate = bitrate;
		inf->quality = 3;
		inf->bytesPerSU = 272;
		inf->suPerBlock = 59;
		break;
	case 105:
		if (mode != 2) {
			return 14;
		}
		inf->mode = mode;
		inf->bitrate = bitrate;
		inf->quality = 4;
		inf->bytesPerSU = 304;
		inf->suPerBlock = 53;
		break;
	case 132:
		if (mode != 2) {
			return 14;
		}
		inf->mode = mode;
		inf->bitrate = bitrate;
		inf->quality = 5;
		inf->bytesPerSU = 384;
		inf->suPerBlock = 42;
		break;
	case 146:
		if (mode != 2) {
			return 14;
		}
		inf->mode = mode;
		inf->bitrate = bitrate;
		inf->quality = 6;
		inf->bytesPerSU = 424;
		inf->suPerBlock = 38;
		break;
	case 176:
		if (mode != 2) {
			return 14;
		}
		inf->mode = mode;
		inf->bitrate = bitrate;
		inf->quality = 7;
		inf->bytesPerSU = 512;
		inf->suPerBlock = 31;
		break;
	default:
		dmsg("ERROR:mqtGetAtr3Inf():%d kbps is not supported\n", bitrate);
		return 14;
	}
	return 1;
}
