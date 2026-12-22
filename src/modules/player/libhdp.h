/* The commands the front end sends to the player thread of the HDD player. */

#ifndef LIBHDP_H
#define LIBHDP_H

#ifdef __cplusplus
extern "C" {
#endif

/* The commands of hdpSetPlayCommand; the values from 1 to 5 also name the states of HDP_COMMON. A
   param "entry" is an entry of the play list, from 1. */
enum {
	HDP_CMD_RESUME = 0, /* ends fast forward or rewind, as any command but those two */
	HDP_CMD_PLAY = 1,   /* from the entry param, or from the first with 0 */
	HDP_CMD_STOP = 2,
	HDP_CMD_PAUSE = 3,
	HDP_CMD_FORWARD = 4,
	HDP_CMD_REWIND = 5,
	HDP_CMD_LIST_TOC = 35,       /* back to the first entry of the play list */
	HDP_CMD_CHECKOUT = 49,       /* checks out the entry param to the portable device, compressed if needed */
	HDP_CMD_CHECKIN = 50,        /* checks in the track param from the portable device, all of them with 0 */
	HDP_CMD_PD_READ = 55,        /* reads the tracks of the portable device into the jukebox database */
	HDP_CMD_TRACK_INFO = 56,     /* reads the rights and the audio format of the entry param */
	HDP_CMD_READ_TOC = 57,       /* reads the tracks of the folder or of the favorites (hdpSetTocData) */
	HDP_CMD_DELETE = 58,         /* deletes the entry param, or with param 0 or below the album of the folder */
	HDP_CMD_PD_DELETE = 59,      /* deletes the track param of the portable device */
	HDP_CMD_PD_DELETE_ALL = 60,
	HDP_CMD_MAKE_AREA = 61,      /* makes the folder of the tracks in its partition */
	HDP_CMD_CHECK_AREA = 64,     /* looks for the folder of the tracks, and opens or closes the OpenMG library */
	HDP_CMD_COMPRESS = 65,       /* compresses the track param of the folder of hdpCompressThread to OpenMG */
};

/* The play lists (hdpSetPlayMode, HDP_COMMON.listMode). */
enum {
	HDP_LIST_FOLDER = 0, /* the tracks of the folder */
	HDP_LIST_SHUFFLE = 2,
};

int hdpSetPlayCommand(int command, int param);
int hdpSetPlayMode(int mode);
int hdpSetRepeatMode(int mode);

#ifdef __cplusplus
}
#endif

#endif
