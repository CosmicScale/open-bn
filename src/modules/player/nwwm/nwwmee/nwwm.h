/*
 * The API of the Falcon devices (nwwm.c), the Network Walkman players: each call takes the device mutex, sends its
 * command packet, reads the acknowledgement and the reply, and logs its start and end with FlaconLog.
 */
#ifndef NWWM_H
#define NWWM_H

#include "nwwmtypes.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A command of the secure session, as the OpenMG core passes it (FalconSendCommand, FalconReceiveCommand). */
struct falcon_command {
	/* 0x00 */ BYTE type; /* the format: FALCON_AUTH_REQ ... */
	/* 0x04 */ DWORD length; /* bytes of data, big-endian */
	/* 0x08 */ BYTE data[120];
};

/* The formats of the secure session. */
#define FALCON_AUTH_REQ 1
#define FALCON_AUTH_ACK 2
#define FALCON_CONTENTS_KEY_IND 3
#define FALCON_CHECK_CONTENTS_REQ 4
#define FALCON_CHECK_CONTENTS_ACK 5

/* The fields of the data of a command of the secure session. */
#define FALCON_CHALLENGE_SIZE 16 /* the random bytes of a challenge */
#define FALCON_CONTENT_ID_SIZE 20

/* The codec code of a file on the device: the codec in the high byte, the mode in bit 7, the bit rate in bits 4-6. */
#define FALCON_CODEC_ATRAC3 0x100
#define FALCON_CODEC_MODE 0x80 /* FALCON_CHECKOUT.mode */
#define FALCON_CODEC_33K 0x00
#define FALCON_CODEC_47K 0x10
#define FALCON_CODEC_66K 0x20
#define FALCON_CODEC_94K 0x30
#define FALCON_CODEC_105K 0x40
#define FALCON_CODEC_132K 0x50
#define FALCON_CODEC_146K 0x60
#define FALCON_CODEC_176K 0x70

/* The bytes of a title or an artist. */
#define FALCON_NAME_SIZE 256

/* A track: what FalconStartCheckOut writes to the device and FalconGetMusicInfo reads from it. */
typedef struct {
	/* 0x000 */ char codec[4]; /* "AT3" */
	/* 0x004 */ WORD mode; /* 0, or FALCON_CODEC_MODE for LP; FalconGetCodecInfo sets 1 for LP */
	/* 0x006 */ WORD bitrate; /* kbps */
	/* 0x008 */ BYTE content_id[FALCON_CONTENT_ID_SIZE];
	/* 0x01C */ long size; /* bytes of the file */
	/* 0x020 */ DWORD unk_20;
	/* 0x024 */ char title[FALCON_NAME_SIZE];
	/* 0x124 */ char artist[FALCON_NAME_SIZE];
	/* 0x224 */ BYTE apdx[64];
} FALCON_CHECKOUT;

/* What the device says about itself (FalconGetDeviceInfo). */
typedef struct {
	/* 0x00 */ BYTE mgid[16];
	/* 0x10 */ DWORD unk_10[5];
	/* 0x24 */ BYTE version[4]; /* the protocol version of the device, if it has one */
	/* 0x28 */ BYTE unk_28[40];
} /* size = 0x50 */ FALCON_DEVICE_INFO;

extern HANDLE hMapFile;
extern HANDLE hMutex;
extern WORD wTrnsNo;
extern DWORD dwTrackNo;
extern long lFileSizeTmp;
extern long lSendSize;

DWORD WaitForSingleObject(HANDLE handle, DWORD timeout);
BOOL ReleaseMutex(HANDLE handle);
int FalconEnumerateDevice(void);
int FalconGetDeviceName(int index, int *device);
int FalconOpen(char *device, int *fd);
int FalconClose(int fd);
BOOL FalconSetUserName(int fd, char *name);
BOOL FalconGetUserName(int fd, char *name);
BOOL FalconSendCommand(int fd, struct falcon_command *command);
BYTE FalconGetSequreFormat(struct falcon_command *command);
BOOL FalconOpenMgSndAuthReq(int fd, struct falcon_command *command);
BOOL FalconOpenMgSndContentsKeyInd(int fd, struct falcon_command *command);
BOOL FalconOpenMgSndChekContentsReq(int fd, struct falcon_command *command);
BOOL FalconReceiveCommand(int fd, struct falcon_command *command);
BOOL FalconOpenMgRcvAuthAck(int fd, struct falcon_command *command);
BOOL FalconOpenMgRcvCheckContentsAck(int fd, struct falcon_command *command);
int FalconReadFileInfo(int fd, int fno, BYTE *info, DWORD size);
int FalconStartCheckOut(int fd, int fno, FALCON_CHECKOUT *track);
int FalconGetCodecCode(WORD *code, char *codec, WORD mode, WORD bitrate);
int FalconWriteFileLength(int fd, long size, DWORD fno, WORD codec, BYTE *apdx);
BOOL FalconReadWriteComp(int fd);
BOOL FalconReadWriteStop(int fd);
long FalconWriteFile(int fd, BYTE *data, long size, int last);
int FalconDeleteFile(int fd, DWORD fno);
int FalconFileCount(int fd);
int FalconFileSpace(int fd);
BOOL FalconReadCodecInfo(int fd, DWORD fno, WORD *codec);
BOOL FalconReadMusicTitle(int fd, DWORD fno, char *title, DWORD size);
BOOL FalconReadMusicArtist(int fd, DWORD fno, char *artist, DWORD size);
BOOL FalconWriteCodecInfo(int fd, DWORD fno, WORD codec);
BOOL FalconWriteMusicTitle(int fd, DWORD fno, char *title, DWORD size);
BOOL FalconWriteMusicArtist(int fd, DWORD fno, char *artist, DWORD size);
void FalconErrorReset(int fd);
int FalconExchangeTrack(int fd, DWORD fno1, DWORD fno2);
BOOL FalconStartFormat(int fd);
int FalconGetFormatProgress(int fd);
BOOL FalconGetDeviceInfo(int fd, FALCON_DEVICE_INFO *info);
BOOL FalconProtocolVer(int fd, BYTE *version);
int FalconReadMusicAttlib(int fd, DWORD fno, FALCON_CHECKOUT *track);
void FalconGetCodecInfo(WORD code, char *codec, WORD *mode, WORD *bitrate);
int FalconGetMusicInfo(int fd, DWORD fno, FALCON_CHECKOUT *track);
long FalconCalcFileSizeOnFalcon(DWORD size, DWORD block, char *codec, WORD mode, WORD bitrate);
void FlaconLog(int function, int end, int result, int line);

#ifdef __cplusplus
}
#endif

#endif /* NWWM_H */
