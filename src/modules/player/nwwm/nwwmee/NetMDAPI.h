/*
 * The file API of the Net MD recorders (NetMDAPI.c): the disc, its title and its tracks as files, over the AV/C
 * descriptors of AVC.c and the USB transport of sonyusb.c. Most functions return nonzero on success; the ones
 * that return a count or a size return -1 on failure.
 */
#ifndef NETMDAPI_H
#define NETMDAPI_H

#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The descriptors of the disc subunit. */
#define NETMD_DESC_DISC 0x1000 /* the disc: capacity, write protection */
#define NETMD_DESC_TRACKS 0x1001 /* the list of the audio tracks */
#define NETMD_DESC_DISC_TITLE 0x1801
#define NETMD_DESC_TITLE_HALF 0x1802 /* the titles in half-width (1-byte) characters */
#define NETMD_DESC_TITLE_FULL 0x1803 /* the titles in full-width (2-byte) characters */

/* The recording formats (ReadPlugConfigurationInfoBlock). */
#define NETMD_FORMAT_SP 0x90 /* ATRAC (AT1), stereo or mono */
#define NETMD_FORMAT_LP2 0x92 /* ATRAC3 132 kbps */
#define NETMD_FORMAT_LP4 0x93 /* ATRAC3 66 kbps */

/* The formats of a track to check out (NETMD_RECORD_OBJECT): ATRAC3 at a bit rate; its title has the "LP:" mark. */
#define NETMD_RECORD_ATRAC3_105 0x140
#define NETMD_RECORD_ATRAC3_132 0x150
#define NETMD_RECORD_ATRAC3_66 0x1A0

/* The commands of NetMDSendRecv (AVC.h): the steps of the secure session of a check-out or a check-in. */
#define NETMD_AUTHENTICATION_START 0
#define NETMD_GET_LEAF_ID 1
#define NETMD_SEND_LOCAL_EKB 2
#define NETMD_SESSION_START 3
#define NETMD_SEND_CONTENTS_KEY 4
#define NETMD_RECORD_OBJECT 5
#define NETMD_SEND_CONTENTS_DATA 6 /* a size of 0 sends what is queued, a negative one drops it */
#define NETMD_RECORD_OBJECT_RESPONSE 7
#define NETMD_CHECK_OUT 8
#define NETMD_SESSION_END 9
#define NETMD_AUTHENTICATION_END 10
#define NETMD_MULTI_CHECK_IN 11 /* the tracks of data, 4 bytes each */
#define NETMD_CHECK_IN 12
#define NETMD_STATUS 13

#define NETMD_SESSION_START_SIZE 10 /* the data of NETMD_SESSION_START */

/* The attributes of a Net MD track, as NetMDGetMusicAttribution returns them; NetMDGetMusicInfo adds the title. */
typedef struct {
	/* 0x000 */ char codec[4];
	/* 0x004 */ unsigned short channels;
	/* 0x006 */ unsigned short bitrate;
	/* 0x008 */ unsigned char unk_08[20];
	/* 0x01C */ int groups; /* the length in sound groups, scaled by the codec */
	/* 0x020 */ int length; /* in milliseconds */
	/* 0x024 */ char title[1788];
	/* 0x720 */ int protect;
	/* 0x724 */ unsigned char unk_724[12];
} /* size = 0x730 */ NETMD_ATTR;

/* The capacity of the disc (ReadAVObjectTypeSpecificCapacityInfoBlock), in units of the recording format. */
typedef struct {
	/* 0x00 */ unsigned char unk_00[0x20];
	/* 0x20 */ unsigned int total;
	/* 0x24 */ unsigned int remain;
} /* size = 0x28 */ NETMD_CAPACITY;

int HalfCount(char *str);
int NetMDEnumerateDevice(void);
int NetMDGetDeviceName(int index, int *device);
int NetMDGetDiscCount(int fd);
int NetMDGetRecordingParameters(int fd, char *codec, int *channels, int *bitrate, unsigned char *unknown);
int NetMDOpen(char *device, int *fd);
int NetMDClose(int fd);
int NetMDGetDiscName(int fd, char *name, int kind);
int NetMDGetCharacterCode(int fd, unsigned char *code, int kind);
int NetMDSetDiscName(int fd, char *name, int kind, unsigned char charset);
int NetMDPutCharacterCode(int fd, unsigned char code, int kind);
int NetMDWriteProtected(int fd, int *protect);
int NetMDDeleteFile(int fd, int track);
int NetMDPlayNthAudioTrack(int fd, int track);
int NetMDStopPlay(int fd);
int NetMDStopRecord(int fd);
int NetMDFileCount(int fd);
int NetMDFileSpace(int fd, int kind);
int NetMDGetMusicTitle(int fd, int track, char *title, int kind);
int NetMDGetMusicAttribution(int fd, int track, NETMD_ATTR *attr);
int NetMDGetMusicDuration(int fd, int track, int *duration);
int NetMDGetPlayCounter(int fd, int *track, int *position);
int NetMDWriteMusicTitle(int fd, int track, char *title, int format, int kind, unsigned char charset);
int NetMDChangeMusicTitle(int fd, int track, char *title, int kind, unsigned char charset);
int NetMDGetDeviceInfo(int fd, NETMD_CAPACITY *info);
int NetMDGetMusicInfo(int fd, int track, NETMD_ATTR *info);
int NetMDGetDiscOperatingModeStatus(int fd, int *mode);
int NetMDCalcFileSizeOnNetMD(unsigned int size, int unknown1, char *codec, int unknown3, unsigned short bitrate);
void log_start(void);
void log_end(void);
void avclog_start(void);
void avclog_end(void);

#ifdef __cplusplus
}
#endif

#endif /* NETMDAPI_H */
