/*
 * What the CD player and the HDD player share: their error codes and the binary-coded decimal of their times.
 */

#ifndef PLAYER_COMMON_H
#define PLAYER_COMMON_H

/* The error codes of CDP_STATS.error and HDP_COMMON.error. */
enum {
	CDP_ERROR_SEEK = 0x9902,         /* the stream did not restart at a track */
	CDP_ERROR_LAST_TRACK = 0x9903,   /* the end of the play list */
	CDP_ERROR_DISC_CHANGED = 0x9909, /* the disc changed while the player was not stopped */
	CDP_ERROR_NO_TRACK = 0x990A,     /* the entry of the play list has no track */
	CDP_ERROR_FIRST_TRACK = 0x990B,  /* rewind past the start of the play list */
	CDP_ERROR_DISC_END = 0x990C,     /* fast forward to the end of the disc */
	CDP_ERROR_CLOSED = 0x990D,       /* the player is not open */
	CDP_ERROR_PARAM = 0x990E,        /* a parameter of the command is out of range */
};

/* Binary-coded decimal. */
#define btoi(b) ((b) / 16 * 10 + (b) % 16)
#define itob(i) ((i) / 10 * 16 + (i) % 10)

#endif
