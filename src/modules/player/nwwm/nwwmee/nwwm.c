/*
 * The Falcon devices, the Network Walkman players, over the USB transport of sonyusb.c. A command goes as one vendor
 * request; the device answers with an acknowledgement and, for the commands that read, a reply. Each step is tried
 * three times. The Windows mutex that kept two programs off the device is a stub here.
 */
#include <stdlib.h>
#include <string.h>

#include "nwwm.h"

#define NWWM_TIMEOUT 60000 /* ms */
#define NWWM_RETRY 3

/* What WaitForSingleObject returns when the mutex is taken. */
#define WAIT_OBJECT_0 0
#define WAIT_ABANDONED 1

/* The vendor request of the packets. */
#define FALCON_REQUEST 0xAB

/* The commands; the reply to a command has bit 15 set. */
#define FALCON_CMD_START_FORMAT 0x10100
#define FALCON_CMD_FILE_SPACE 0x10101
#define FALCON_CMD_GET_FORMAT_PROGRESS 0x10102
#define FALCON_CMD_GET_DEVICE_INFO 0x10103
#define FALCON_CMD_ERROR_RESET 0x10104
#define FALCON_CMD_PROTOCOL_VER 0x18001
#define FALCON_CMD_AUTH_REQ 0x20001
#define FALCON_CMD_AUTH_ACK 0x20002
#define FALCON_CMD_CONTENTS_KEY_IND 0x20003
#define FALCON_CMD_CHECK_CONTENTS_REQ 0x20004
#define FALCON_CMD_CHECK_CONTENTS_ACK 0x20005
#define FALCON_CMD_SET_USER_NAME 0x30001
#define FALCON_CMD_GET_USER_NAME 0x30002
#define FALCON_CMD_FILE_COUNT 0x30003
#define FALCON_CMD_READ_FILE_INFO 0x30004
#define FALCON_CMD_WRITE_FILE_LENGTH 0x30005
#define FALCON_CMD_READ_WRITE_COMP 0x30007
#define FALCON_CMD_READ_WRITE_STOP 0x30008
#define FALCON_CMD_DELETE_FILE 0x30009
#define FALCON_CMD_READ_CODEC_INFO 0x3000C
#define FALCON_CMD_READ_MUSIC_TITLE 0x3000D
#define FALCON_CMD_READ_MUSIC_ARTIST 0x3000E
#define FALCON_CMD_WRITE_CODEC_INFO 0x3000F
#define FALCON_CMD_WRITE_MUSIC_TITLE 0x30010
#define FALCON_CMD_WRITE_MUSIC_ARTIST 0x30011
#define FALCON_CMD_EXCHANGE_TRACK 0x30012
#define FALCON_CMD_READ_MUSIC_ATTLIB 0x30013
#define FALCON_REPLY 0x8000

/* The functions as FlaconLog numbers them, in the order of nwwm.h. */
enum {
	FALCON_LOG_ENUMERATE_DEVICE,
	FALCON_LOG_GET_DEVICE_NAME,
	FALCON_LOG_OPEN,
	FALCON_LOG_CLOSE,
	FALCON_LOG_SET_USER_NAME,
	FALCON_LOG_GET_USER_NAME,
	FALCON_LOG_SEND_COMMAND,
	FALCON_LOG_GET_SEQURE_FORMAT,
	FALCON_LOG_OPENMG_SND_AUTH_REQ,
	FALCON_LOG_OPENMG_SND_CONTENTS_KEY_IND,
	FALCON_LOG_OPENMG_SND_CHEK_CONTENTS_REQ,
	FALCON_LOG_RECEIVE_COMMAND,
	FALCON_LOG_OPENMG_RCV_AUTH_ACK,
	FALCON_LOG_OPENMG_RCV_CHECK_CONTENTS_ACK,
	FALCON_LOG_READ_FILE_INFO,
	FALCON_LOG_START_CHECK_OUT,
	FALCON_LOG_GET_CODEC_CODE,
	FALCON_LOG_WRITE_FILE_LENGTH,
	FALCON_LOG_READ_WRITE_COMP,
	FALCON_LOG_READ_WRITE_STOP,
	FALCON_LOG_WRITE_FILE,
	FALCON_LOG_DELETE_FILE,
	FALCON_LOG_FILE_COUNT,
	FALCON_LOG_FILE_SPACE,
	FALCON_LOG_READ_CODEC_INFO,
	FALCON_LOG_READ_MUSIC_TITLE,
	FALCON_LOG_READ_MUSIC_ARTIST,
	FALCON_LOG_WRITE_CODEC_INFO,
	FALCON_LOG_WRITE_MUSIC_TITLE,
	FALCON_LOG_WRITE_MUSIC_ARTIST,
	FALCON_LOG_ERROR_RESET,
	FALCON_LOG_EXCHANGE_TRACK,
	FALCON_LOG_START_FORMAT,
	FALCON_LOG_GET_FORMAT_PROGRESS,
	FALCON_LOG_GET_DEVICE_INFO,
	FALCON_LOG_PROTOCOL_VER,
	FALCON_LOG_READ_MUSIC_ATTLIB
};

/* The second argument of FlaconLog. */
#define FALCON_LOG_START 0
#define FALCON_LOG_END 1

/* The errors of FalconWriteFile besides -1. */
#define FALCON_ERR_SIZE (-2) /* the parts sent do not add up to the size announced */
#define FALCON_ERR_SEND (-3) /* the data transfer failed */

/* FalconWriteFile sends whole blocks of this size. */
#define FALCON_WRITE_BLOCK 1024

/* The number of the next transaction. */
#define FALCON_TRNS_NO() ((wTrnsNo++ & 0xF) | 0x10)

/* The header of a packet. */
typedef struct {
	DWORD dwTrnsNo; /* the transaction: the reply and the acknowledgement repeat it */
	DWORD dwCommand;
	DWORD dwLength; /* bytes of the parameters that follow */
} FALCON_HEADER;

/* The acknowledgement of a command. */
typedef struct {
	DWORD dwTrnsNo;
	DWORD dwAccept; /* nonzero when the command is accepted */
	DWORD dwError;
} FALCON_ACK;

HANDLE hMapFile;
HANDLE hMutex;
WORD wTrnsNo = 0;
DWORD dwTrackNo = 0; /* the file being written */
long lFileSizeTmp = 0; /* its size */
long lSendSize = 0; /* the bytes of it sent so far */

DWORD WaitForSingleObject(HANDLE handle, DWORD timeout)
{
	return WAIT_OBJECT_0;
}

BOOL ReleaseMutex(HANDLE handle)
{
	return TRUE;
}

int FalconEnumerateDevice(void)
{
	int ret = 0;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) <= WAIT_ABANDONED) {
		FlaconLog(FALCON_LOG_ENUMERATE_DEVICE, FALCON_LOG_START, 0, __LINE__);
		ret = SonyUsbEnumerateDevices();
	}
	FlaconLog(FALCON_LOG_ENUMERATE_DEVICE, FALCON_LOG_END, ret, __LINE__);
	ReleaseMutex(hMutex);
	return ret;
}

int FalconGetDeviceName(int index, int *device)
{
	int ret = 0;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) <= WAIT_ABANDONED) {
		FlaconLog(FALCON_LOG_GET_DEVICE_NAME, FALCON_LOG_START, 0, __LINE__);
		if (device != NULL) {
			ret = SonyUsbGetDeviceName(index, device);
		}
	}
	FlaconLog(FALCON_LOG_GET_DEVICE_NAME, FALCON_LOG_END, ret, __LINE__);
	ReleaseMutex(hMutex);
	return ret;
}

int FalconOpen(char *device, int *fd)
{
	int ret = 0;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) <= WAIT_ABANDONED) {
		FlaconLog(FALCON_LOG_OPEN, FALCON_LOG_START, 0, __LINE__);
		if (device != NULL && fd != NULL) {
			ret = SonyUsbOpen(device, fd);
		}
	}
	FlaconLog(FALCON_LOG_OPEN, FALCON_LOG_END, ret, __LINE__);
	ReleaseMutex(hMutex);
	return ret;
}

int FalconClose(int fd)
{
	int ret = 0;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) <= WAIT_ABANDONED) {
		FlaconLog(FALCON_LOG_CLOSE, FALCON_LOG_START, 0, __LINE__);
		ret = SonyUsbClose(fd);
	}
	FlaconLog(FALCON_LOG_CLOSE, FALCON_LOG_END, ret, __LINE__);
	ReleaseMutex(hMutex);
	return ret;
}

/* Sets the name of the owner of the device (32 bytes). */
BOOL FalconSetUserName(int fd, char *name)
{
	struct {
		FALCON_HEADER head;
		DWORD dwSize;
		char name[32];
	} cmd;
	FALCON_ACK ack;
	DWORD len;
	short i, j;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_SET_USER_NAME, FALCON_LOG_START, 0, __LINE__);
	if (name == NULL) {
		FlaconLog(FALCON_LOG_SET_USER_NAME, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	memset(&cmd, 0, sizeof(cmd));
	cmd.head.dwTrnsNo = FALCON_TRNS_NO();
	cmd.head.dwCommand = FALCON_CMD_SET_USER_NAME;
	cmd.head.dwLength = sizeof(cmd) - sizeof(cmd.head);
	cmd.dwSize = sizeof(cmd.name);
	memcpy(cmd.name, name, sizeof(cmd.name));
	for (j = 0; j < NWWM_RETRY; j++) {
		for (i = 0; i < NWWM_RETRY; i++) {
			if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
				break;
			}
		}
		if (i >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_SET_USER_NAME, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
		memset(&ack, 0, sizeof(ack));
		len = 0;
		if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
			break;
		}
	}
	if (j >= NWWM_RETRY) {
		FlaconLog(FALCON_LOG_SET_USER_NAME, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	if (ack.dwTrnsNo != cmd.head.dwTrnsNo || ack.dwError != 0) {
		FlaconLog(FALCON_LOG_SET_USER_NAME, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_SET_USER_NAME, FALCON_LOG_END, TRUE, __LINE__);
	ReleaseMutex(hMutex);
	return TRUE;
}

/* Reads the name of the owner of the device (32 bytes). */
BOOL FalconGetUserName(int fd, char *name)
{
	struct {
		FALCON_HEADER head;
		DWORD dwSize;
	} cmd;
	struct {
		FALCON_HEADER head;
		DWORD dwSize;
		char name[32];
	} reply;
	FALCON_ACK ack;
	DWORD len;
	short i, j, k;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_GET_USER_NAME, FALCON_LOG_START, 0, __LINE__);
	if (name == NULL) {
		FlaconLog(FALCON_LOG_GET_USER_NAME, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	memset(&cmd, 0, sizeof(cmd));
	cmd.head.dwTrnsNo = FALCON_TRNS_NO();
	cmd.head.dwCommand = FALCON_CMD_GET_USER_NAME;
	cmd.head.dwLength = sizeof(cmd) - sizeof(cmd.head);
	cmd.dwSize = sizeof(reply.name);
	for (k = 0; k < NWWM_RETRY; k++) {
		for (j = 0; j < NWWM_RETRY; j++) {
			for (i = 0; i < NWWM_RETRY; i++) {
				if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
					break;
				}
			}
			if (i >= NWWM_RETRY) {
				FlaconLog(FALCON_LOG_GET_USER_NAME, FALCON_LOG_END, FALSE, __LINE__);
				ReleaseMutex(hMutex);
				return FALSE;
			}
			memset(&ack, 0, sizeof(ack));
			len = 0;
			if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
				break;
			}
		}
		if (j >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_GET_USER_NAME, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
		if (ack.dwTrnsNo != cmd.head.dwTrnsNo || ack.dwAccept == 0 || ack.dwError != 0) {
			FlaconLog(FALCON_LOG_GET_USER_NAME, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
		memset(&reply, 0, sizeof(reply));
		len = 0;
		if (SonyUsbControlRecive(fd, FALCON_REQUEST, &reply, sizeof(reply), &len)) {
			break;
		}
	}
	if (k >= NWWM_RETRY) {
		FlaconLog(FALCON_LOG_GET_USER_NAME, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	if (reply.head.dwCommand != (FALCON_CMD_GET_USER_NAME | FALCON_REPLY)
	    || reply.head.dwLength != sizeof(reply) - sizeof(reply.head)) {
		FlaconLog(FALCON_LOG_GET_USER_NAME, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	memcpy(name, reply.name, sizeof(reply.name));
	FlaconLog(FALCON_LOG_GET_USER_NAME, FALCON_LOG_END, TRUE, __LINE__);
	ReleaseMutex(hMutex);
	return TRUE;
}

/* Sends a command of the secure session to the device. */
BOOL FalconSendCommand(int fd, struct falcon_command *command)
{
	if (command == NULL) {
		return FALSE;
	}
	switch (FalconGetSequreFormat(command)) {
	case FALCON_AUTH_REQ:
		return FalconOpenMgSndAuthReq(fd, command);
	case FALCON_CONTENTS_KEY_IND:
		return FalconOpenMgSndContentsKeyInd(fd, command);
	case FALCON_CHECK_CONTENTS_REQ:
		return FalconOpenMgSndChekContentsReq(fd, command);
	default:
		return FALSE;
	}
}

BYTE FalconGetSequreFormat(struct falcon_command *command)
{
	return command->type;
}

/* Sends the challenge of the authentication: 16 random bytes, and the generation in the last of 24. */
BOOL FalconOpenMgSndAuthReq(int fd, struct falcon_command *command)
{
	struct {
		FALCON_HEADER head;
		BYTE param[24];
	} cmd;
	FALCON_ACK ack;
	DWORD len;
	short i, j;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_OPENMG_SND_AUTH_REQ, FALCON_LOG_START, 0, __LINE__);
	memset(&cmd, 0, sizeof(cmd));
	cmd.head.dwTrnsNo = FALCON_TRNS_NO();
	cmd.head.dwCommand = FALCON_CMD_AUTH_REQ;
	cmd.head.dwLength = sizeof(cmd.param);
	memcpy(cmd.param, command->data, FALCON_CHALLENGE_SIZE);
	cmd.param[sizeof(cmd.param) - 1] = command->data[sizeof(cmd.param) - 1];
	for (j = 0; j < NWWM_RETRY; j++) {
		for (i = 0; i < NWWM_RETRY; i++) {
			if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
				break;
			}
		}
		if (i >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_OPENMG_SND_AUTH_REQ, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
		memset(&ack, 0, sizeof(ack));
		len = 0;
		if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
			break;
		}
	}
	if (j >= NWWM_RETRY) {
		FlaconLog(FALCON_LOG_OPENMG_SND_AUTH_REQ, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	if (ack.dwTrnsNo != cmd.head.dwTrnsNo || ack.dwAccept == 0 || ack.dwError != 0) {
		FlaconLog(FALCON_LOG_OPENMG_SND_AUTH_REQ, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_OPENMG_SND_AUTH_REQ, FALCON_LOG_END, TRUE, __LINE__);
	ReleaseMutex(hMutex);
	return TRUE;
}

/* Sends the content ID and the content key (32 bytes). */
BOOL FalconOpenMgSndContentsKeyInd(int fd, struct falcon_command *command)
{
	struct {
		FALCON_HEADER head;
		BYTE param[32];
	} cmd;
	FALCON_ACK ack;
	DWORD len;
	short i, j;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_OPENMG_SND_CONTENTS_KEY_IND, FALCON_LOG_START, 0, __LINE__);
	memset(&cmd, 0, sizeof(cmd));
	cmd.head.dwTrnsNo = FALCON_TRNS_NO();
	cmd.head.dwCommand = FALCON_CMD_CONTENTS_KEY_IND;
	cmd.head.dwLength = sizeof(cmd.param);
	memcpy(cmd.param, command->data, sizeof(cmd.param));
	for (j = 0; j < NWWM_RETRY; j++) {
		for (i = 0; i < NWWM_RETRY; i++) {
			if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
				break;
			}
		}
		if (i >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_OPENMG_SND_CONTENTS_KEY_IND, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
		memset(&ack, 0, sizeof(ack));
		len = 0;
		if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
			break;
		}
	}
	if (j >= NWWM_RETRY) {
		FlaconLog(FALCON_LOG_OPENMG_SND_CONTENTS_KEY_IND, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	if (ack.dwTrnsNo != cmd.head.dwTrnsNo || ack.dwError != 0) {
		FlaconLog(FALCON_LOG_OPENMG_SND_CONTENTS_KEY_IND, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_OPENMG_SND_CONTENTS_KEY_IND, FALCON_LOG_END, TRUE, __LINE__);
	ReleaseMutex(hMutex);
	return TRUE;
}

/* Sends the challenge of the check-in: 16 random bytes and the content ID, and the generation in the last of 40. */
BOOL FalconOpenMgSndChekContentsReq(int fd, struct falcon_command *command)
{
	struct {
		FALCON_HEADER head;
		BYTE param[40];
	} cmd;
	FALCON_ACK ack;
	DWORD len;
	short i, j;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_OPENMG_SND_CHEK_CONTENTS_REQ, FALCON_LOG_START, 0, __LINE__);
	memset(&cmd, 0, sizeof(cmd));
	cmd.head.dwTrnsNo = FALCON_TRNS_NO();
	cmd.head.dwCommand = FALCON_CMD_CHECK_CONTENTS_REQ;
	cmd.head.dwLength = sizeof(cmd.param);
	memcpy(cmd.param, command->data, FALCON_CHALLENGE_SIZE);
	memcpy(cmd.param + FALCON_CHALLENGE_SIZE, command->data + FALCON_CHALLENGE_SIZE, FALCON_CONTENT_ID_SIZE);
	cmd.param[sizeof(cmd.param) - 1] = command->data[sizeof(cmd.param) - 1];
	for (j = 0; j < NWWM_RETRY; j++) {
		for (i = 0; i < NWWM_RETRY; i++) {
			if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
				break;
			}
		}
		if (i >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_OPENMG_SND_CHEK_CONTENTS_REQ, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
		memset(&ack, 0, sizeof(ack));
		len = 0;
		if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
			break;
		}
	}
	if (j >= NWWM_RETRY) {
		FlaconLog(FALCON_LOG_OPENMG_SND_CHEK_CONTENTS_REQ, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	if (ack.dwTrnsNo != cmd.head.dwTrnsNo || ack.dwAccept == 0 || ack.dwError != 0) {
		FlaconLog(FALCON_LOG_OPENMG_SND_CHEK_CONTENTS_REQ, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_OPENMG_SND_CHEK_CONTENTS_REQ, FALCON_LOG_END, TRUE, __LINE__);
	ReleaseMutex(hMutex);
	return TRUE;
}

/* Reads a reply of the secure session from the device into command. */
BOOL FalconReceiveCommand(int fd, struct falcon_command *command)
{
	if (command == NULL) {
		return FALSE;
	}
	switch (FalconGetSequreFormat(command)) {
	case FALCON_AUTH_ACK:
		return FalconOpenMgRcvAuthAck(fd, command);
	case FALCON_CHECK_CONTENTS_ACK:
		return FalconOpenMgRcvCheckContentsAck(fd, command);
	default:
		return FALSE;
	}
}

/* Reads the response to the challenge of the authentication (40 bytes). */
BOOL FalconOpenMgRcvAuthAck(int fd, struct falcon_command *command)
{
	struct {
		FALCON_HEADER head;
		BYTE param[40];
	} reply;
	DWORD len;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_OPENMG_RCV_AUTH_ACK, FALCON_LOG_START, 0, __LINE__);
	memset(&reply, 0, sizeof(reply));
	len = 0;
	if (!SonyUsbControlRecive(fd, FALCON_REQUEST, &reply, sizeof(reply), &len)) {
		FlaconLog(FALCON_LOG_OPENMG_RCV_AUTH_ACK, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	if (reply.head.dwCommand != FALCON_CMD_AUTH_ACK || reply.head.dwLength != sizeof(reply.param)) {
		FlaconLog(FALCON_LOG_OPENMG_RCV_AUTH_ACK, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	memcpy(command->data, reply.param, sizeof(reply.param));
	FlaconLog(FALCON_LOG_OPENMG_RCV_AUTH_ACK, FALCON_LOG_END, TRUE, __LINE__);
	ReleaseMutex(hMutex);
	return TRUE;
}

/* Reads the response to the challenge of the check-in (24 bytes). */
BOOL FalconOpenMgRcvCheckContentsAck(int fd, struct falcon_command *command)
{
	struct {
		FALCON_HEADER head;
		BYTE param[24];
	} reply;
	DWORD len;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_OPENMG_RCV_CHECK_CONTENTS_ACK, FALCON_LOG_START, 0, __LINE__);
	memset(&reply, 0, sizeof(reply));
	len = 0;
	if (!SonyUsbControlRecive(fd, FALCON_REQUEST, &reply, sizeof(reply), &len)) {
		FlaconLog(FALCON_LOG_OPENMG_RCV_CHECK_CONTENTS_ACK, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	if (reply.head.dwCommand != FALCON_CMD_CHECK_CONTENTS_ACK || reply.head.dwLength != sizeof(reply.param)) {
		FlaconLog(FALCON_LOG_OPENMG_RCV_CHECK_CONTENTS_ACK, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	memcpy(command->data, reply.param, sizeof(reply.param));
	FlaconLog(FALCON_LOG_OPENMG_RCV_CHECK_CONTENTS_ACK, FALCON_LOG_END, TRUE, __LINE__);
	ReleaseMutex(hMutex);
	return TRUE;
}

/* Reads the information block of the file fno (512 bytes) into info; returns its size, or -1. */
int FalconReadFileInfo(int fd, int fno, BYTE *info, DWORD size)
{
	struct {
		FALCON_HEADER head;
		DWORD dwSize;
		DWORD dwFno;
	} cmd;
	struct {
		FALCON_HEADER head;
		DWORD dwSize;
		BYTE info[512];
	} reply;
	FALCON_ACK ack;
	DWORD len;
	short i, j, k;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return -1;
	}
	FlaconLog(FALCON_LOG_READ_FILE_INFO, FALCON_LOG_START, 0, __LINE__);
	if (info == NULL || fno < 0 || size < sizeof(reply.info)) {
		FlaconLog(FALCON_LOG_READ_FILE_INFO, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	memset(&cmd, 0, sizeof(cmd));
	cmd.head.dwTrnsNo = FALCON_TRNS_NO();
	cmd.head.dwCommand = FALCON_CMD_READ_FILE_INFO;
	cmd.head.dwLength = sizeof(cmd) - sizeof(cmd.head);
	cmd.dwSize = size;
	cmd.dwFno = fno;
	for (k = 0; k < NWWM_RETRY; k++) {
		for (j = 0; j < NWWM_RETRY; j++) {
			for (i = 0; i < NWWM_RETRY; i++) {
				if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
					break;
				}
			}
			if (i >= NWWM_RETRY) {
				FlaconLog(FALCON_LOG_READ_FILE_INFO, FALCON_LOG_END, -1, __LINE__);
				ReleaseMutex(hMutex);
				return -1;
			}
			memset(&ack, 0, sizeof(ack));
			len = 0;
			if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
				break;
			}
		}
		if (j >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_READ_FILE_INFO, FALCON_LOG_END, -1, __LINE__);
			ReleaseMutex(hMutex);
			return -1;
		}
		if (ack.dwTrnsNo != cmd.head.dwTrnsNo || ack.dwAccept == 0 || ack.dwError != 0) {
			FlaconLog(FALCON_LOG_READ_FILE_INFO, FALCON_LOG_END, -1, __LINE__);
			ReleaseMutex(hMutex);
			return -1;
		}
		memset(&reply, 0, sizeof(reply));
		if (SonyUsbControlRecive(fd, FALCON_REQUEST, &reply, sizeof(reply), &len)) {
			break;
		}
	}
	if (k >= NWWM_RETRY) {
		FlaconLog(FALCON_LOG_READ_FILE_INFO, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	if (reply.head.dwCommand != (FALCON_CMD_READ_FILE_INFO | FALCON_REPLY)
	    || reply.head.dwLength != sizeof(reply) - sizeof(reply.head) || reply.dwSize != sizeof(reply.info)) {
		FlaconLog(FALCON_LOG_READ_FILE_INFO, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	memcpy(info, reply.info, sizeof(reply.info));
	FlaconLog(FALCON_LOG_READ_FILE_INFO, FALCON_LOG_END, reply.dwSize, __LINE__);
	ReleaseMutex(hMutex);
	return reply.dwSize;
}

/* Creates the file fno for track on the device, with its names; returns 0, or a negative error. */
int FalconStartCheckOut(int fd, int fno, FALCON_CHECKOUT *track)
{
	WORD code = 0;
	int ret;

	if (track == NULL) {
		return -1;
	}
	ret = FalconGetCodecCode(&code, track->codec, track->mode, track->bitrate);
	if (ret != 0) {
		return ret;
	}
	ret = FalconWriteFileLength(fd, track->size, fno, code, track->apdx);
	if (ret != 0) {
		return ret;
	}
	if (!FalconWriteMusicTitle(fd, fno, track->title, sizeof(track->title))) {
		return -1;
	}
	if (!FalconWriteMusicArtist(fd, fno, track->artist, sizeof(track->artist))) {
		return -1;
	}
	return 0;
}

/* The codec code of the device for an ATRAC3 track: the mode and the bit rate (kbps); returns 0, or -1. */
int FalconGetCodecCode(WORD *code, char *codec, WORD mode, WORD bitrate)
{
	if (strcmp("AT3", codec) != 0) {
		return -1;
	}
	*code = FALCON_CODEC_ATRAC3;
	if (mode != 0) {
		if (mode != FALCON_CODEC_MODE) {
			return -1;
		}
		*code = FALCON_CODEC_ATRAC3 | FALCON_CODEC_MODE;
	}
	switch (bitrate) {
	case 176:
		*code |= FALCON_CODEC_176K;
		break;
	case 146:
		*code |= FALCON_CODEC_146K;
		break;
	case 132:
		*code |= FALCON_CODEC_132K;
		break;
	case 105:
		*code |= FALCON_CODEC_105K;
		break;
	case 94:
		*code |= FALCON_CODEC_94K;
		break;
	case 66:
		*code |= FALCON_CODEC_66K;
		break;
	case 47:
		*code |= FALCON_CODEC_47K;
		break;
	case 33:
		break;
	default:
		return -1;
	}
	return 0;
}

/* Announces the file fno of size bytes that FalconWriteFile sends next; returns 0, or an error of the device. */
int FalconWriteFileLength(int fd, long size, DWORD fno, WORD codec, BYTE *apdx)
{
	struct {
		FALCON_HEADER head;
		long lSize;
		DWORD dwFno;
		WORD wCodec;
		WORD wReserved;
		BYTE apdx[64];
	} cmd;
	FALCON_ACK ack;
	DWORD len;
	short i, j;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return -1;
	}
	FlaconLog(FALCON_LOG_WRITE_FILE_LENGTH, FALCON_LOG_START, 0, __LINE__);
	if (size <= 0) {
		FlaconLog(FALCON_LOG_WRITE_FILE_LENGTH, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	memset(&cmd, 0, sizeof(cmd));
	cmd.head.dwTrnsNo = FALCON_TRNS_NO();
	cmd.head.dwCommand = FALCON_CMD_WRITE_FILE_LENGTH;
	cmd.head.dwLength = sizeof(cmd) - sizeof(cmd.head);
	cmd.lSize = size;
	cmd.dwFno = fno;
	cmd.wCodec = codec;
	memcpy(cmd.apdx, apdx, sizeof(cmd.apdx));
	for (j = 0; j < NWWM_RETRY; j++) {
		for (i = 0; i < NWWM_RETRY; i++) {
			if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
				break;
			}
		}
		if (i >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_WRITE_FILE_LENGTH, FALCON_LOG_END, -1, __LINE__);
			ReleaseMutex(hMutex);
			return -1;
		}
		memset(&ack, 0, sizeof(ack));
		len = 0;
		if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
			break;
		}
	}
	if (j >= NWWM_RETRY) {
		FlaconLog(FALCON_LOG_WRITE_FILE_LENGTH, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	if (ack.dwTrnsNo != cmd.head.dwTrnsNo) {
		FlaconLog(FALCON_LOG_WRITE_FILE_LENGTH, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	if (ack.dwError != 0) {
		FlaconLog(FALCON_LOG_WRITE_FILE_LENGTH, FALCON_LOG_END, ack.dwError, __LINE__);
		ReleaseMutex(hMutex);
		return ack.dwError;
	}
	lFileSizeTmp = size;
	dwTrackNo = fno;
	lSendSize = 0;
	FlaconLog(FALCON_LOG_WRITE_FILE_LENGTH, FALCON_LOG_END, 0, __LINE__);
	ReleaseMutex(hMutex);
	return 0;
}

/* Tells the device that the file announced by FalconWriteFileLength is complete; the caller holds the mutex. */
BOOL FalconReadWriteComp(int fd)
{
	struct {
		FALCON_HEADER head;
		DWORD dwFno;
	} cmd;
	FALCON_ACK ack;
	DWORD len;
	short i, j;

	FlaconLog(FALCON_LOG_READ_WRITE_COMP, FALCON_LOG_START, 0, __LINE__);
	memset(&cmd, 0, sizeof(cmd));
	cmd.head.dwTrnsNo = FALCON_TRNS_NO();
	cmd.head.dwCommand = FALCON_CMD_READ_WRITE_COMP;
	cmd.head.dwLength = sizeof(cmd) - sizeof(cmd.head);
	cmd.dwFno = dwTrackNo;
	for (j = 0; j < NWWM_RETRY; j++) {
		for (i = 0; i < NWWM_RETRY; i++) {
			if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
				break;
			}
		}
		if (i >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_READ_WRITE_COMP, FALCON_LOG_END, FALSE, __LINE__);
			return FALSE;
		}
		memset(&ack, 0, sizeof(ack));
		len = 0;
		if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
			break;
		}
	}
	if (j >= NWWM_RETRY) {
		FlaconLog(FALCON_LOG_READ_WRITE_COMP, FALCON_LOG_END, FALSE, __LINE__);
		return FALSE;
	}
	if (ack.dwTrnsNo != cmd.head.dwTrnsNo || ack.dwError != 0) {
		FlaconLog(FALCON_LOG_READ_WRITE_COMP, FALCON_LOG_END, FALSE, __LINE__);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_READ_WRITE_COMP, FALCON_LOG_END, TRUE, __LINE__);
	return TRUE;
}

/* Stops the transfer in progress. */
BOOL FalconReadWriteStop(int fd)
{
	FALCON_HEADER cmd;
	FALCON_ACK ack;
	DWORD len;
	short i, j;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_READ_WRITE_STOP, FALCON_LOG_START, 0, __LINE__);
	memset(&cmd, 0, sizeof(cmd));
	cmd.dwTrnsNo = FALCON_TRNS_NO();
	cmd.dwCommand = FALCON_CMD_READ_WRITE_STOP;
	cmd.dwLength = 0;
	for (j = 0; j < NWWM_RETRY; j++) {
		for (i = 0; i < NWWM_RETRY; i++) {
			if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
				break;
			}
		}
		if (i >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_READ_WRITE_STOP, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
		memset(&ack, 0, sizeof(ack));
		len = 0;
		if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
			break;
		}
	}
	if (j >= NWWM_RETRY) {
		FlaconLog(FALCON_LOG_READ_WRITE_STOP, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	if (ack.dwTrnsNo != cmd.dwTrnsNo || ack.dwError != 0) {
		FlaconLog(FALCON_LOG_READ_WRITE_STOP, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_READ_WRITE_STOP, FALCON_LOG_END, TRUE, __LINE__);
	ReleaseMutex(hMutex);
	return TRUE;
}

/*
 * Sends size bytes of the file announced by FalconWriteFileLength, in whole blocks of 1 KB with the bytes of each
 * 16-bit word swapped; last is -1 for the last part. Returns size, or a negative error.
 */
long FalconWriteFile(int fd, BYTE *data, long size, int last)
{
	long alloc;
	BYTE *buf;
	WORD *p;
	BYTE high;
	long i;
	BOOL ret;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_WRITE_FILE, FALCON_LOG_START, 0, __LINE__);
	if (data == NULL || size <= 0) {
		FlaconLog(FALCON_LOG_WRITE_FILE, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	if (size % FALCON_WRITE_BLOCK != 0) {
		alloc = (size / FALCON_WRITE_BLOCK + 1) * FALCON_WRITE_BLOCK;
	} else {
		alloc = size;
	}
	buf = malloc(alloc);
	if (buf == NULL) {
		FlaconLog(FALCON_LOG_WRITE_FILE, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	memcpy(buf, data, size);
	p = (WORD *)buf;
	for (i = 0; i < size / 2; i++) {
		high = *p >> 8;
		*p = (*p << 8 & 0xFF00) | high;
		p++;
	}
	ret = SonyUsbDataSend(fd, buf, alloc);
	free(buf);
	if (!ret) {
		FlaconLog(FALCON_LOG_WRITE_FILE, FALCON_LOG_END, FALCON_ERR_SEND, __LINE__);
		ReleaseMutex(hMutex);
		return FALCON_ERR_SEND;
	}
	lSendSize += size;
	if (last == -1) {
		if (lSendSize != lFileSizeTmp) {
			FalconReadWriteComp(fd);
			FlaconLog(FALCON_LOG_WRITE_FILE, FALCON_LOG_END, FALCON_ERR_SIZE, __LINE__);
			ReleaseMutex(hMutex);
			return FALCON_ERR_SIZE;
		}
		if (!FalconReadWriteComp(fd)) {
			FlaconLog(FALCON_LOG_WRITE_FILE, FALCON_LOG_END, -1, __LINE__);
			ReleaseMutex(hMutex);
			return -1;
		}
	}
	FlaconLog(FALCON_LOG_WRITE_FILE, FALCON_LOG_END, size, __LINE__);
	ReleaseMutex(hMutex);
	return size;
}

/* Deletes the file fno; returns 0, or an error of the device. */
int FalconDeleteFile(int fd, DWORD fno)
{
	struct {
		FALCON_HEADER head;
		DWORD dwFno;
	} cmd;
	FALCON_ACK ack;
	DWORD len;
	short i, j;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return -1;
	}
	FlaconLog(FALCON_LOG_DELETE_FILE, FALCON_LOG_START, 0, __LINE__);
	memset(&cmd, 0, sizeof(cmd));
	cmd.head.dwTrnsNo = FALCON_TRNS_NO();
	cmd.head.dwCommand = FALCON_CMD_DELETE_FILE;
	cmd.head.dwLength = sizeof(cmd) - sizeof(cmd.head);
	cmd.dwFno = fno;
	for (j = 0; j < NWWM_RETRY; j++) {
		for (i = 0; i < NWWM_RETRY; i++) {
			if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
				break;
			}
		}
		if (i >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_DELETE_FILE, FALCON_LOG_END, -1, __LINE__);
			ReleaseMutex(hMutex);
			return -1;
		}
		memset(&ack, 0, sizeof(ack));
		len = 0;
		if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
			break;
		}
	}
	if (j >= NWWM_RETRY) {
		FlaconLog(FALCON_LOG_DELETE_FILE, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	if (ack.dwTrnsNo != cmd.head.dwTrnsNo) {
		FlaconLog(FALCON_LOG_DELETE_FILE, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	if (ack.dwError != 0) {
		FlaconLog(FALCON_LOG_DELETE_FILE, FALCON_LOG_END, ack.dwError, __LINE__);
		ReleaseMutex(hMutex);
		return ack.dwError;
	}
	FlaconLog(FALCON_LOG_DELETE_FILE, FALCON_LOG_END, 0, __LINE__);
	ReleaseMutex(hMutex);
	return 0;
}

/* The number of files on the device, or -1. */
int FalconFileCount(int fd)
{
	FALCON_HEADER cmd;
	struct {
		FALCON_HEADER head;
		DWORD dwCount;
	} reply;
	FALCON_ACK ack;
	DWORD len;
	short i, j, k;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return -1;
	}
	FlaconLog(FALCON_LOG_FILE_COUNT, FALCON_LOG_START, 0, __LINE__);
	memset(&cmd, 0, sizeof(cmd));
	cmd.dwTrnsNo = FALCON_TRNS_NO();
	cmd.dwCommand = FALCON_CMD_FILE_COUNT;
	cmd.dwLength = 0;
	for (k = 0; k < NWWM_RETRY; k++) {
		for (j = 0; j < NWWM_RETRY; j++) {
			for (i = 0; i < NWWM_RETRY; i++) {
				if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
					break;
				}
			}
			if (i >= NWWM_RETRY) {
				FlaconLog(FALCON_LOG_FILE_COUNT, FALCON_LOG_END, -1, __LINE__);
				ReleaseMutex(hMutex);
				return -1;
			}
			memset(&ack, 0, sizeof(ack));
			len = 0;
			if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
				break;
			}
		}
		if (j >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_FILE_COUNT, FALCON_LOG_END, -1, __LINE__);
			ReleaseMutex(hMutex);
			return -1;
		}
		if (ack.dwTrnsNo != cmd.dwTrnsNo || ack.dwAccept == 0 || ack.dwError != 0) {
			FlaconLog(FALCON_LOG_FILE_COUNT, FALCON_LOG_END, -1, __LINE__);
			ReleaseMutex(hMutex);
			return -1;
		}
		memset(&reply, 0, sizeof(reply));
		len = 0;
		if (SonyUsbControlRecive(fd, FALCON_REQUEST, &reply, sizeof(reply), &len)) {
			break;
		}
	}
	if (k >= NWWM_RETRY) {
		FlaconLog(FALCON_LOG_FILE_COUNT, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	if (reply.head.dwCommand != (FALCON_CMD_FILE_COUNT | FALCON_REPLY)
	    || reply.head.dwLength != sizeof(reply) - sizeof(reply.head)) {
		FlaconLog(FALCON_LOG_FILE_COUNT, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	FlaconLog(FALCON_LOG_FILE_COUNT, FALCON_LOG_END, reply.dwCount, __LINE__);
	ReleaseMutex(hMutex);
	return reply.dwCount;
}

/* The free space of the device, or -1. */
int FalconFileSpace(int fd)
{
	FALCON_HEADER cmd;
	struct {
		FALCON_HEADER head;
		DWORD dwSpace;
	} reply;
	FALCON_ACK ack;
	DWORD len;
	short i, j, k;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return -1;
	}
	FlaconLog(FALCON_LOG_FILE_SPACE, FALCON_LOG_START, 0, __LINE__);
	memset(&cmd, 0, sizeof(cmd));
	cmd.dwTrnsNo = FALCON_TRNS_NO();
	cmd.dwCommand = FALCON_CMD_FILE_SPACE;
	cmd.dwLength = 0;
	for (k = 0; k < NWWM_RETRY; k++) {
		for (j = 0; j < NWWM_RETRY; j++) {
			for (i = 0; i < NWWM_RETRY; i++) {
				if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
					break;
				}
			}
			if (i >= NWWM_RETRY) {
				FlaconLog(FALCON_LOG_FILE_SPACE, FALCON_LOG_END, -1, __LINE__);
				ReleaseMutex(hMutex);
				return -1;
			}
			memset(&ack, 0, sizeof(ack));
			len = 0;
			if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
				break;
			}
		}
		if (j >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_FILE_SPACE, FALCON_LOG_END, -1, __LINE__);
			ReleaseMutex(hMutex);
			return -1;
		}
		if (ack.dwTrnsNo != cmd.dwTrnsNo || ack.dwAccept == 0 || ack.dwError != 0) {
			FlaconLog(FALCON_LOG_FILE_SPACE, FALCON_LOG_END, -1, __LINE__);
			ReleaseMutex(hMutex);
			return -1;
		}
		memset(&reply, 0, sizeof(reply));
		len = 0;
		if (SonyUsbControlRecive(fd, FALCON_REQUEST, &reply, sizeof(reply), &len)) {
			break;
		}
	}
	if (k >= NWWM_RETRY) {
		FlaconLog(FALCON_LOG_FILE_SPACE, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	if (reply.head.dwCommand != (FALCON_CMD_FILE_SPACE | FALCON_REPLY)
	    || reply.head.dwLength != sizeof(reply) - sizeof(reply.head)) {
		FlaconLog(FALCON_LOG_FILE_SPACE, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	FlaconLog(FALCON_LOG_FILE_SPACE, FALCON_LOG_END, reply.dwSpace, __LINE__);
	ReleaseMutex(hMutex);
	return reply.dwSpace;
}

/* Reads the codec code of the file fno (see FalconGetCodecCode). */
BOOL FalconReadCodecInfo(int fd, DWORD fno, WORD *codec)
{
	struct {
		FALCON_HEADER head;
		DWORD dwFno;
	} cmd;
	struct {
		FALCON_HEADER head;
		DWORD dwFno;
		WORD wCodec;
		WORD wReserved;
	} reply;
	FALCON_ACK ack;
	DWORD len;
	short i, j, k;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_READ_CODEC_INFO, FALCON_LOG_START, 0, __LINE__);
	memset(&cmd, 0, sizeof(cmd));
	cmd.head.dwTrnsNo = FALCON_TRNS_NO();
	cmd.head.dwCommand = FALCON_CMD_READ_CODEC_INFO;
	cmd.head.dwLength = sizeof(cmd) - sizeof(cmd.head);
	cmd.dwFno = fno;
	for (k = 0; k < NWWM_RETRY; k++) {
		for (j = 0; j < NWWM_RETRY; j++) {
			for (i = 0; i < NWWM_RETRY; i++) {
				if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
					break;
				}
			}
			if (i >= NWWM_RETRY) {
				FlaconLog(FALCON_LOG_READ_CODEC_INFO, FALCON_LOG_END, FALSE, __LINE__);
				ReleaseMutex(hMutex);
				return FALSE;
			}
			memset(&ack, 0, sizeof(ack));
			len = 0;
			if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
				break;
			}
		}
		if (j >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_READ_CODEC_INFO, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
		if (ack.dwTrnsNo != cmd.head.dwTrnsNo || ack.dwAccept == 0 || ack.dwError != 0) {
			FlaconLog(FALCON_LOG_READ_CODEC_INFO, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
		memset(&reply, 0, sizeof(reply));
		len = 0;
		if (SonyUsbControlRecive(fd, FALCON_REQUEST, &reply, sizeof(reply), &len)) {
			break;
		}
	}
	if (k >= NWWM_RETRY) {
		FlaconLog(FALCON_LOG_READ_CODEC_INFO, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	if (reply.head.dwCommand != (FALCON_CMD_READ_CODEC_INFO | FALCON_REPLY)
	    || reply.head.dwLength != sizeof(reply) - sizeof(reply.head)) {
		FlaconLog(FALCON_LOG_READ_CODEC_INFO, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	*codec = reply.wCodec;
	FlaconLog(FALCON_LOG_READ_CODEC_INFO, FALCON_LOG_END, TRUE, __LINE__);
	ReleaseMutex(hMutex);
	return TRUE;
}

/*
 * Reads the title of the file fno, 64 bytes at a time while the device says more follows: title must hold
 * FALCON_NAME_SIZE bytes, size only has to hold the first part.
 */
BOOL FalconReadMusicTitle(int fd, DWORD fno, char *title, DWORD size)
{
	struct {
		FALCON_HEADER head;
		DWORD dwFno;
		DWORD dwSize;
	} cmd;
	struct {
		FALCON_HEADER head;
		DWORD dwFno;
		DWORD dwSize;
		char title[64];
		BYTE bMore;
		BYTE reserved[3];
	} reply;
	FALCON_ACK ack;
	DWORD len;
	int offset = 0;
	BOOL more;
	short i, j, k;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_READ_MUSIC_TITLE, FALCON_LOG_START, 0, __LINE__);
	if (title == NULL || size < sizeof(reply.title)) {
		FlaconLog(FALCON_LOG_READ_MUSIC_TITLE, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	do {
		memset(&cmd, 0, sizeof(cmd));
		cmd.head.dwTrnsNo = FALCON_TRNS_NO();
		cmd.head.dwCommand = FALCON_CMD_READ_MUSIC_TITLE;
		cmd.head.dwLength = sizeof(cmd) - sizeof(cmd.head);
		cmd.dwFno = fno;
		cmd.dwSize = size;
		for (k = 0; k < NWWM_RETRY; k++) {
			for (j = 0; j < NWWM_RETRY; j++) {
				for (i = 0; i < NWWM_RETRY; i++) {
					if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
						break;
					}
				}
				if (i >= NWWM_RETRY) {
					FlaconLog(FALCON_LOG_READ_MUSIC_TITLE, FALCON_LOG_END, FALSE, __LINE__);
					ReleaseMutex(hMutex);
					return FALSE;
				}
				memset(&ack, 0, sizeof(ack));
				len = 0;
				if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
					break;
				}
			}
			if (j >= NWWM_RETRY) {
				FlaconLog(FALCON_LOG_READ_MUSIC_TITLE, FALCON_LOG_END, FALSE, __LINE__);
				ReleaseMutex(hMutex);
				return FALSE;
			}
			if (ack.dwTrnsNo != cmd.head.dwTrnsNo || ack.dwAccept == 0 || ack.dwError != 0) {
				FlaconLog(FALCON_LOG_READ_MUSIC_TITLE, FALCON_LOG_END, FALSE, __LINE__);
				ReleaseMutex(hMutex);
				return FALSE;
			}
			memset(&reply, 0, sizeof(reply));
			len = 0;
			if (SonyUsbControlRecive(fd, FALCON_REQUEST, &reply, sizeof(reply), &len)) {
				break;
			}
		}
		if (k >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_READ_MUSIC_TITLE, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
		if (reply.head.dwCommand != (FALCON_CMD_READ_MUSIC_TITLE | FALCON_REPLY)
		    || reply.head.dwLength != sizeof(reply) - sizeof(reply.head)) {
			FlaconLog(FALCON_LOG_READ_MUSIC_TITLE, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
		memcpy(title + offset, reply.title, sizeof(reply.title));
		if (reply.bMore != 0) {
			offset += sizeof(reply.title);
			more = offset < FALCON_NAME_SIZE;
		} else {
			more = FALSE;
		}
	} while (more);
	FlaconLog(FALCON_LOG_READ_MUSIC_TITLE, FALCON_LOG_END, TRUE, __LINE__);
	ReleaseMutex(hMutex);
	return TRUE;
}

/* Reads the artist of the file fno, as FalconReadMusicTitle reads the title. */
BOOL FalconReadMusicArtist(int fd, DWORD fno, char *artist, DWORD size)
{
	struct {
		FALCON_HEADER head;
		DWORD dwFno;
		DWORD dwSize;
	} cmd;
	struct {
		FALCON_HEADER head;
		DWORD dwFno;
		DWORD dwSize;
		char artist[64];
		BYTE bMore;
		BYTE reserved[3];
	} reply;
	FALCON_ACK ack;
	DWORD len;
	int offset = 0;
	BOOL more;
	short i, j, k;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_READ_MUSIC_ARTIST, FALCON_LOG_START, 0, __LINE__);
	if (artist == NULL || size < sizeof(reply.artist)) {
		FlaconLog(FALCON_LOG_READ_MUSIC_ARTIST, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	do {
		memset(&cmd, 0, sizeof(cmd));
		cmd.head.dwTrnsNo = FALCON_TRNS_NO();
		cmd.head.dwCommand = FALCON_CMD_READ_MUSIC_ARTIST;
		cmd.head.dwLength = sizeof(cmd) - sizeof(cmd.head);
		cmd.dwFno = fno;
		cmd.dwSize = size;
		for (k = 0; k < NWWM_RETRY; k++) {
			for (j = 0; j < NWWM_RETRY; j++) {
				for (i = 0; i < NWWM_RETRY; i++) {
					if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
						break;
					}
				}
				if (i >= NWWM_RETRY) {
					FlaconLog(FALCON_LOG_READ_MUSIC_ARTIST, FALCON_LOG_END, FALSE, __LINE__);
					ReleaseMutex(hMutex);
					return FALSE;
				}
				memset(&ack, 0, sizeof(ack));
				len = 0;
				if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
					break;
				}
			}
			if (j >= NWWM_RETRY) {
				FlaconLog(FALCON_LOG_READ_MUSIC_ARTIST, FALCON_LOG_END, FALSE, __LINE__);
				ReleaseMutex(hMutex);
				return FALSE;
			}
			if (ack.dwTrnsNo != cmd.head.dwTrnsNo || ack.dwAccept == 0 || ack.dwError != 0) {
				FlaconLog(FALCON_LOG_READ_MUSIC_ARTIST, FALCON_LOG_END, FALSE, __LINE__);
				ReleaseMutex(hMutex);
				return FALSE;
			}
			memset(&reply, 0, sizeof(reply));
			len = 0;
			if (SonyUsbControlRecive(fd, FALCON_REQUEST, &reply, sizeof(reply), &len)) {
				break;
			}
		}
		if (k >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_READ_MUSIC_ARTIST, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
		if (reply.head.dwCommand != (FALCON_CMD_READ_MUSIC_ARTIST | FALCON_REPLY)
		    || reply.head.dwLength != sizeof(reply) - sizeof(reply.head)) {
			FlaconLog(FALCON_LOG_READ_MUSIC_ARTIST, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
		memcpy(artist + offset, reply.artist, sizeof(reply.artist));
		if (reply.bMore != 0) {
			offset += sizeof(reply.artist);
			more = offset < FALCON_NAME_SIZE;
		} else {
			more = FALSE;
		}
	} while (more);
	FlaconLog(FALCON_LOG_READ_MUSIC_ARTIST, FALCON_LOG_END, TRUE, __LINE__);
	ReleaseMutex(hMutex);
	return TRUE;
}

/* Sets the codec code of the file fno. */
BOOL FalconWriteCodecInfo(int fd, DWORD fno, WORD codec)
{
	struct {
		FALCON_HEADER head;
		DWORD dwFno;
		WORD wCodec;
		WORD wReserved;
	} cmd;
	FALCON_ACK ack;
	DWORD len;
	short i, j;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_WRITE_CODEC_INFO, FALCON_LOG_START, 0, __LINE__);
	memset(&cmd, 0, sizeof(cmd));
	cmd.head.dwTrnsNo = FALCON_TRNS_NO();
	cmd.head.dwCommand = FALCON_CMD_WRITE_CODEC_INFO;
	cmd.head.dwLength = sizeof(cmd) - sizeof(cmd.head);
	cmd.dwFno = fno;
	cmd.wCodec = codec;
	for (j = 0; j < NWWM_RETRY; j++) {
		for (i = 0; i < NWWM_RETRY; i++) {
			if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
				break;
			}
		}
		if (i >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_WRITE_CODEC_INFO, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
		memset(&ack, 0, sizeof(ack));
		len = 0;
		if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
			break;
		}
	}
	if (j >= NWWM_RETRY) {
		FlaconLog(FALCON_LOG_WRITE_CODEC_INFO, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	if (ack.dwTrnsNo != cmd.head.dwTrnsNo || ack.dwError != 0) {
		FlaconLog(FALCON_LOG_WRITE_CODEC_INFO, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_WRITE_CODEC_INFO, FALCON_LOG_END, TRUE, __LINE__);
	ReleaseMutex(hMutex);
	return TRUE;
}

/* Writes the title of the file fno, 64 bytes at a time; with no title (NULL, or size 0) it writes nothing. */
BOOL FalconWriteMusicTitle(int fd, DWORD fno, char *title, DWORD size)
{
	struct {
		FALCON_HEADER head;
		DWORD dwFno;
		DWORD dwSize;
		char title[64];
		BYTE bMore;
		BYTE bSeq;
		BYTE reserved[2];
	} cmd;
	FALCON_ACK ack;
	DWORD len;
	DWORD left;
	BYTE seq = 0;
	BOOL more;
	short i, j;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_WRITE_MUSIC_TITLE, FALCON_LOG_START, 0, __LINE__);
	if (title == NULL || size == 0) {
		FlaconLog(FALCON_LOG_WRITE_MUSIC_TITLE, FALCON_LOG_END, TRUE, __LINE__);
		ReleaseMutex(hMutex);
		return TRUE;
	}
	left = strlen(title) + 1;
	more = TRUE;
	while (more) {
		memset(&cmd, 0, sizeof(cmd));
		cmd.head.dwTrnsNo = FALCON_TRNS_NO();
		cmd.head.dwCommand = FALCON_CMD_WRITE_MUSIC_TITLE;
		cmd.head.dwLength = sizeof(cmd) - sizeof(cmd.head);
		cmd.dwFno = fno;
		cmd.dwSize = size;
		if (left <= sizeof(cmd.title)) {
			memcpy(cmd.title, title, left);
			cmd.bMore = more = FALSE;
		} else {
			memcpy(cmd.title, title, sizeof(cmd.title));
			cmd.bMore = more = TRUE;
			left -= sizeof(cmd.title);
		}
		title += sizeof(cmd.title);
		cmd.bSeq = ++seq;
		for (j = 0; j < NWWM_RETRY; j++) {
			for (i = 0; i < NWWM_RETRY; i++) {
				if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
					break;
				}
			}
			if (i >= NWWM_RETRY) {
				FlaconLog(FALCON_LOG_WRITE_MUSIC_TITLE, FALCON_LOG_END, FALSE, __LINE__);
				ReleaseMutex(hMutex);
				return FALSE;
			}
			memset(&ack, 0, sizeof(ack));
			len = 0;
			if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
				break;
			}
		}
		if (j >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_WRITE_MUSIC_TITLE, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
		if (ack.dwTrnsNo != cmd.head.dwTrnsNo || ack.dwError != 0) {
			FlaconLog(FALCON_LOG_WRITE_MUSIC_TITLE, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
	}
	FlaconLog(FALCON_LOG_WRITE_MUSIC_TITLE, FALCON_LOG_END, TRUE, __LINE__);
	ReleaseMutex(hMutex);
	return TRUE;
}

/* Writes the artist of the file fno, as FalconWriteMusicTitle writes the title. */
BOOL FalconWriteMusicArtist(int fd, DWORD fno, char *artist, DWORD size)
{
	struct {
		FALCON_HEADER head;
		DWORD dwFno;
		DWORD dwSize;
		char artist[64];
		BYTE bMore;
		BYTE bSeq;
		BYTE reserved[2];
	} cmd;
	FALCON_ACK ack;
	DWORD len;
	DWORD left;
	BYTE seq = 0;
	BOOL more;
	short i, j;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_WRITE_MUSIC_ARTIST, FALCON_LOG_START, 0, __LINE__);
	if (artist == NULL || size == 0) {
		FlaconLog(FALCON_LOG_WRITE_MUSIC_ARTIST, FALCON_LOG_END, TRUE, __LINE__);
		ReleaseMutex(hMutex);
		return TRUE;
	}
	left = strlen(artist) + 1;
	more = TRUE;
	while (more) {
		memset(&cmd, 0, sizeof(cmd));
		cmd.head.dwTrnsNo = FALCON_TRNS_NO();
		cmd.head.dwCommand = FALCON_CMD_WRITE_MUSIC_ARTIST;
		cmd.head.dwLength = sizeof(cmd) - sizeof(cmd.head);
		cmd.dwFno = fno;
		cmd.dwSize = size;
		if (left <= sizeof(cmd.artist)) {
			memcpy(cmd.artist, artist, left);
			cmd.bMore = more = FALSE;
		} else {
			memcpy(cmd.artist, artist, sizeof(cmd.artist));
			cmd.bMore = more = TRUE;
			left -= sizeof(cmd.artist);
		}
		artist += sizeof(cmd.artist);
		cmd.bSeq = ++seq;
		for (j = 0; j < NWWM_RETRY; j++) {
			for (i = 0; i < NWWM_RETRY; i++) {
				if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
					break;
				}
			}
			if (i >= NWWM_RETRY) {
				FlaconLog(FALCON_LOG_WRITE_MUSIC_ARTIST, FALCON_LOG_END, FALSE, __LINE__);
				ReleaseMutex(hMutex);
				return FALSE;
			}
			memset(&ack, 0, sizeof(ack));
			len = 0;
			if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
				break;
			}
		}
		if (j >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_WRITE_MUSIC_ARTIST, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
		if (ack.dwTrnsNo != cmd.head.dwTrnsNo || ack.dwError != 0) {
			FlaconLog(FALCON_LOG_WRITE_MUSIC_ARTIST, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
	}
	FlaconLog(FALCON_LOG_WRITE_MUSIC_ARTIST, FALCON_LOG_END, TRUE, __LINE__);
	ReleaseMutex(hMutex);
	return TRUE;
}

/* Clears the error state of the device; nothing is read back. */
void FalconErrorReset(int fd)
{
	FALCON_HEADER cmd;
	short i;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return;
	}
	FlaconLog(FALCON_LOG_ERROR_RESET, FALCON_LOG_START, 0, __LINE__);
	memset(&cmd, 0, sizeof(cmd));
	cmd.dwTrnsNo = FALCON_TRNS_NO();
	cmd.dwCommand = FALCON_CMD_ERROR_RESET;
	cmd.dwLength = 0;
	for (i = 0; i < NWWM_RETRY; i++) {
		if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
			break;
		}
	}
	FlaconLog(FALCON_LOG_ERROR_RESET, FALCON_LOG_END, 0, __LINE__);
	ReleaseMutex(hMutex);
}

/* Swaps the files fno1 and fno2; returns 0, or an error of the device. */
int FalconExchangeTrack(int fd, DWORD fno1, DWORD fno2)
{
	struct {
		FALCON_HEADER head;
		DWORD dwFno1;
		DWORD dwFno2;
	} cmd;
	FALCON_ACK ack;
	DWORD len;
	short i, j;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return -1;
	}
	FlaconLog(FALCON_LOG_EXCHANGE_TRACK, FALCON_LOG_START, 0, __LINE__);
	if (fno1 == fno2) {
		FlaconLog(FALCON_LOG_EXCHANGE_TRACK, FALCON_LOG_END, -1, __LINE__);
		return -1; /* NOTE: bug: the mutex is not released */
	}
	memset(&cmd, 0, sizeof(cmd));
	cmd.head.dwTrnsNo = FALCON_TRNS_NO();
	cmd.head.dwCommand = FALCON_CMD_EXCHANGE_TRACK;
	cmd.head.dwLength = sizeof(cmd) - sizeof(cmd.head);
	cmd.dwFno1 = fno1;
	cmd.dwFno2 = fno2;
	for (j = 0; j < NWWM_RETRY; j++) {
		for (i = 0; i < NWWM_RETRY; i++) {
			if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
				break;
			}
		}
		if (i >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_EXCHANGE_TRACK, FALCON_LOG_END, -1, __LINE__);
			ReleaseMutex(hMutex);
			return -1;
		}
		memset(&ack, 0, sizeof(ack));
		len = 0;
		if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
			break;
		}
	}
	if (j >= NWWM_RETRY) {
		FlaconLog(FALCON_LOG_EXCHANGE_TRACK, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	if (ack.dwTrnsNo != cmd.head.dwTrnsNo) {
		FlaconLog(FALCON_LOG_EXCHANGE_TRACK, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	if (ack.dwError != 0) {
		FlaconLog(FALCON_LOG_EXCHANGE_TRACK, FALCON_LOG_END, ack.dwError, __LINE__);
		ReleaseMutex(hMutex);
		return ack.dwError;
	}
	FlaconLog(FALCON_LOG_EXCHANGE_TRACK, FALCON_LOG_END, 0, __LINE__);
	ReleaseMutex(hMutex);
	return 0;
}

/* Starts erasing the device; FalconGetFormatProgress follows it. */
BOOL FalconStartFormat(int fd)
{
	struct {
		FALCON_HEADER head;
		DWORD dwMode;
	} cmd;
	FALCON_ACK ack;
	DWORD len;
	short i, j;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_START_FORMAT, FALCON_LOG_START, 0, __LINE__);
	memset(&cmd, 0, sizeof(cmd));
	cmd.head.dwTrnsNo = FALCON_TRNS_NO();
	cmd.head.dwCommand = FALCON_CMD_START_FORMAT;
	cmd.head.dwLength = sizeof(cmd) - sizeof(cmd.head);
	cmd.dwMode = 0;
	for (j = 0; j < NWWM_RETRY; j++) {
		for (i = 0; i < NWWM_RETRY; i++) {
			if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
				break;
			}
		}
		if (i >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_START_FORMAT, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
		memset(&ack, 0, sizeof(ack));
		len = 0;
		if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
			break;
		}
	}
	if (j >= NWWM_RETRY) {
		FlaconLog(FALCON_LOG_START_FORMAT, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	if (ack.dwTrnsNo != cmd.head.dwTrnsNo || ack.dwError != 0) {
		FlaconLog(FALCON_LOG_START_FORMAT, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_START_FORMAT, FALCON_LOG_END, TRUE, __LINE__);
	ReleaseMutex(hMutex);
	return TRUE;
}

/* How far the erasing started by FalconStartFormat has gone, or -1. */
int FalconGetFormatProgress(int fd)
{
	struct {
		FALCON_HEADER head;
		DWORD dwMode;
	} cmd;
	struct {
		FALCON_HEADER head;
		DWORD dwMode;
		DWORD dwProgress;
	} reply;
	FALCON_ACK ack;
	DWORD len;
	short i, j, k;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return -1;
	}
	FlaconLog(FALCON_LOG_GET_FORMAT_PROGRESS, FALCON_LOG_START, 0, __LINE__);
	memset(&cmd, 0, sizeof(cmd));
	cmd.head.dwTrnsNo = FALCON_TRNS_NO();
	cmd.head.dwCommand = FALCON_CMD_GET_FORMAT_PROGRESS;
	cmd.head.dwLength = sizeof(cmd) - sizeof(cmd.head);
	cmd.dwMode = 0;
	for (k = 0; k < NWWM_RETRY; k++) {
		for (j = 0; j < NWWM_RETRY; j++) {
			for (i = 0; i < NWWM_RETRY; i++) {
				if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
					break;
				}
			}
			if (i >= NWWM_RETRY) {
				FlaconLog(FALCON_LOG_GET_FORMAT_PROGRESS, FALCON_LOG_END, -1, __LINE__);
				ReleaseMutex(hMutex);
				return -1;
			}
			memset(&ack, 0, sizeof(ack));
			len = 0;
			if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
				break;
			}
		}
		if (j >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_GET_FORMAT_PROGRESS, FALCON_LOG_END, -1, __LINE__);
			ReleaseMutex(hMutex);
			return -1;
		}
		if (ack.dwTrnsNo != cmd.head.dwTrnsNo || ack.dwAccept == 0 || ack.dwError != 0) {
			FlaconLog(FALCON_LOG_GET_FORMAT_PROGRESS, FALCON_LOG_END, -1, __LINE__);
			ReleaseMutex(hMutex);
			return -1;
		}
		memset(&reply, 0, sizeof(reply));
		len = 0;
		if (SonyUsbControlRecive(fd, FALCON_REQUEST, &reply, sizeof(reply), &len)) {
			break;
		}
	}
	if (k >= NWWM_RETRY) {
		FlaconLog(FALCON_LOG_GET_FORMAT_PROGRESS, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	if (reply.head.dwCommand != (FALCON_CMD_GET_FORMAT_PROGRESS | FALCON_REPLY)
	    || reply.head.dwLength != sizeof(reply) - sizeof(reply.head)) {
		FlaconLog(FALCON_LOG_GET_FORMAT_PROGRESS, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	FlaconLog(FALCON_LOG_GET_FORMAT_PROGRESS, FALCON_LOG_END, reply.dwProgress, __LINE__);
	ReleaseMutex(hMutex);
	return reply.dwProgress;
}

/* Reads the information block of the device, and tells it the version of the protocol when it has one. */
BOOL FalconGetDeviceInfo(int fd, FALCON_DEVICE_INFO *info)
{
	FALCON_HEADER cmd;
	struct {
		FALCON_HEADER head;
		FALCON_DEVICE_INFO info;
	} reply;
	FALCON_ACK ack;
	DWORD len;
	short i, j, k;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return FALSE;
	}
	FlaconLog(FALCON_LOG_GET_DEVICE_INFO, FALCON_LOG_START, 0, __LINE__);
	if (info == NULL) {
		FlaconLog(FALCON_LOG_GET_DEVICE_INFO, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	memset(&cmd, 0, sizeof(cmd));
	cmd.dwTrnsNo = FALCON_TRNS_NO();
	cmd.dwCommand = FALCON_CMD_GET_DEVICE_INFO;
	cmd.dwLength = 0;
	for (k = 0; k < NWWM_RETRY; k++) {
		for (j = 0; j < NWWM_RETRY; j++) {
			for (i = 0; i < NWWM_RETRY; i++) {
				if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
					break;
				}
			}
			if (i >= NWWM_RETRY) {
				FlaconLog(FALCON_LOG_GET_DEVICE_INFO, FALCON_LOG_END, FALSE, __LINE__);
				ReleaseMutex(hMutex);
				return FALSE;
			}
			memset(&ack, 0, sizeof(ack));
			len = 0;
			if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
				break;
			}
		}
		if (j >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_GET_DEVICE_INFO, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
		if (ack.dwTrnsNo != cmd.dwTrnsNo || ack.dwAccept == 0 || ack.dwError != 0) {
			FlaconLog(FALCON_LOG_GET_DEVICE_INFO, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
		memset(&reply, 0, sizeof(reply));
		len = 0;
		if (SonyUsbControlRecive(fd, FALCON_REQUEST, &reply, sizeof(reply), &len)) {
			break;
		}
	}
	if (k >= NWWM_RETRY) {
		FlaconLog(FALCON_LOG_GET_DEVICE_INFO, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	if (reply.head.dwCommand != (FALCON_CMD_GET_DEVICE_INFO | FALCON_REPLY)
	    || reply.head.dwLength != sizeof(reply) - sizeof(reply.head)) {
		FlaconLog(FALCON_LOG_GET_DEVICE_INFO, FALCON_LOG_END, FALSE, __LINE__);
		ReleaseMutex(hMutex);
		return FALSE;
	}
	if (reply.info.version[0] != 0 && reply.info.version[2] != 0) {
		if (!FalconProtocolVer(fd, reply.info.version)) {
			FlaconLog(FALCON_LOG_GET_DEVICE_INFO, FALCON_LOG_END, FALSE, __LINE__);
			ReleaseMutex(hMutex);
			return FALSE;
		}
	}
	memcpy(info, &reply.info, sizeof(reply.info));
	FlaconLog(FALCON_LOG_GET_DEVICE_INFO, FALCON_LOG_END, TRUE, __LINE__);
	ReleaseMutex(hMutex);
	return TRUE;
}

/* Tells the device which version of the protocol the host speaks; the caller holds the mutex. */
BOOL FalconProtocolVer(int fd, BYTE *version)
{
	struct {
		FALCON_HEADER head;
		BYTE version[4];
	} cmd;
	FALCON_ACK ack;
	DWORD len;
	short i, j;

	memset(&cmd, 0, sizeof(cmd));
	cmd.head.dwTrnsNo = FALCON_TRNS_NO();
	cmd.head.dwCommand = FALCON_CMD_PROTOCOL_VER;
	cmd.head.dwLength = sizeof(cmd) - sizeof(cmd.head);
	memcpy(cmd.version, version, sizeof(cmd.version));
	for (j = 0; j < NWWM_RETRY; j++) {
		for (i = 0; i < NWWM_RETRY; i++) {
			if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
				break;
			}
		}
		if (i >= NWWM_RETRY) {
			return FALSE;
		}
		memset(&ack, 0, sizeof(ack));
		len = 0;
		if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
			break;
		}
	}
	if (j >= NWWM_RETRY) {
		return FALSE;
	}
	if (ack.dwTrnsNo != cmd.head.dwTrnsNo) {
		return FALSE;
	}
	return ack.dwError == 0;
}

/* Reads the attributes of the file fno into track: the codec, the size and the apdx; returns 0, or an error. */
int FalconReadMusicAttlib(int fd, DWORD fno, FALCON_CHECKOUT *track)
{
	struct {
		FALCON_HEADER head;
		DWORD dwFno;
	} cmd;
	struct {
		FALCON_HEADER head;
		DWORD dwFno;
		WORD wCodec;
		WORD wReserved;
		BYTE content_id[FALCON_CONTENT_ID_SIZE];
		long lSize;
		DWORD unk_20;
		BYTE apdx[64];
	} reply;
	FALCON_ACK ack;
	DWORD len;
	short i, j, k;

	if (WaitForSingleObject(hMutex, NWWM_TIMEOUT) > WAIT_ABANDONED) {
		ReleaseMutex(hMutex);
		return -1;
	}
	FlaconLog(FALCON_LOG_READ_MUSIC_ATTLIB, FALCON_LOG_START, 0, __LINE__);
	if (track == NULL) {
		FlaconLog(FALCON_LOG_READ_MUSIC_ATTLIB, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	memset(&cmd, 0, sizeof(cmd));
	cmd.head.dwTrnsNo = FALCON_TRNS_NO();
	cmd.head.dwCommand = FALCON_CMD_READ_MUSIC_ATTLIB;
	cmd.head.dwLength = sizeof(cmd) - sizeof(cmd.head);
	cmd.dwFno = fno;
	for (k = 0; k < NWWM_RETRY; k++) {
		for (j = 0; j < NWWM_RETRY; j++) {
			for (i = 0; i < NWWM_RETRY; i++) {
				if (SonyUsbControlSend(fd, FALCON_REQUEST, &cmd, sizeof(cmd))) {
					break;
				}
			}
			if (i >= NWWM_RETRY) {
				FlaconLog(FALCON_LOG_READ_MUSIC_ATTLIB, FALCON_LOG_END, -1, __LINE__);
				ReleaseMutex(hMutex);
				return -1;
			}
			memset(&ack, 0, sizeof(ack));
			len = 0;
			if (SonyUsbControlRecive(fd, FALCON_REQUEST, &ack, sizeof(ack), &len)) {
				break;
			}
		}
		if (j >= NWWM_RETRY) {
			FlaconLog(FALCON_LOG_READ_MUSIC_ATTLIB, FALCON_LOG_END, -1, __LINE__);
			ReleaseMutex(hMutex);
			return -1;
		}
		if (ack.dwTrnsNo != cmd.head.dwTrnsNo || ack.dwAccept == 0) {
			FlaconLog(FALCON_LOG_READ_MUSIC_ATTLIB, FALCON_LOG_END, -1, __LINE__);
			ReleaseMutex(hMutex);
			return -1;
		}
		if (ack.dwError != 0) {
			FlaconLog(FALCON_LOG_READ_MUSIC_ATTLIB, FALCON_LOG_END, ack.dwError, __LINE__);
			ReleaseMutex(hMutex);
			return ack.dwError;
		}
		memset(&reply, 0, sizeof(reply));
		len = 0;
		if (SonyUsbControlRecive(fd, FALCON_REQUEST, &reply, sizeof(reply), &len)) {
			break;
		}
	}
	if (k >= NWWM_RETRY) {
		FlaconLog(FALCON_LOG_READ_MUSIC_ATTLIB, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	if (reply.head.dwCommand != (FALCON_CMD_READ_MUSIC_ATTLIB | FALCON_REPLY)
	    || reply.head.dwLength != sizeof(reply) - sizeof(reply.head)) {
		FlaconLog(FALCON_LOG_READ_MUSIC_ATTLIB, FALCON_LOG_END, -1, __LINE__);
		ReleaseMutex(hMutex);
		return -1;
	}
	FalconGetCodecInfo(reply.wCodec, track->codec, &track->mode, &track->bitrate);
	memcpy(track->content_id, reply.content_id, sizeof(reply.content_id));
	track->size = reply.lSize;
	track->unk_20 = reply.unk_20;
	memcpy(track->apdx, reply.apdx, sizeof(reply.apdx));
	FlaconLog(FALCON_LOG_READ_MUSIC_ATTLIB, FALCON_LOG_END, 0, __LINE__);
	ReleaseMutex(hMutex);
	return 0;
}

/* The inverse of FalconGetCodecCode. */
void FalconGetCodecInfo(WORD code, char *codec, WORD *mode, WORD *bitrate)
{
	if (code >> 8 != FALCON_CODEC_ATRAC3 >> 8) {
		return;
	}
	strncpy(codec, "AT3", 4);
	*mode = code >> 7 & 1;
	switch (code & 0x7F) {
	case FALCON_CODEC_176K:
		*bitrate = 176;
		break;
	case FALCON_CODEC_146K:
		*bitrate = 146;
		break;
	case FALCON_CODEC_132K:
		*bitrate = 132;
		break;
	case FALCON_CODEC_105K:
		*bitrate = 105;
		break;
	case FALCON_CODEC_94K:
		*bitrate = 94;
		break;
	case FALCON_CODEC_66K:
		*bitrate = 66;
		break;
	case FALCON_CODEC_47K:
		*bitrate = 47;
		break;
	case FALCON_CODEC_33K:
		*bitrate = 33;
		break;
	default:
		*bitrate = 0;
		break;
	}
}

/* Reads the attributes, the title and the artist of a track. */
int FalconGetMusicInfo(int fd, DWORD fno, FALCON_CHECKOUT *track)
{
	int ret;

	if (track == NULL) {
		return -1;
	}
	ret = FalconReadMusicAttlib(fd, fno, track);
	if (ret != 0) {
		return ret;
	}
	if (!FalconReadMusicTitle(fd, fno, track->title, sizeof(track->title))) {
		return -1;
	}
	if (!FalconReadMusicArtist(fd, fno, track->artist, sizeof(track->artist))) {
		return -1;
	}
	return 0;
}

/* The space a file of size bytes takes on the device, which stores it in blocks of block bytes. */
long FalconCalcFileSizeOnFalcon(DWORD size, DWORD block, char *codec, WORD mode, WORD bitrate)
{
	DWORD overhead;
	long ret;

	if (strcmp(codec, "AT3") != 0) {
		return -1;
	}
	switch (bitrate) {
	case 176:
		overhead = 512;
		break;
	case 146:
		overhead = 120;
		break;
	case 132:
		overhead = 128;
		break;
	case 105:
		overhead = 240;
		break;
	case 94:
		overhead = 128;
		break;
	case 66:
		overhead = 128;
		break;
	case 47:
		if (mode == 0) {
			return -1;
		}
		overhead = 128;
		break;
	case 33:
		if (mode == 0) {
			return -1;
		}
		overhead = 128;
		break;
	default:
		return -1;
	}
	if (size % (block - overhead) == 0) {
		ret = size / (block - overhead) * block;
	} else {
		ret = (size / (block - overhead) + 1) * block;
	}
	return ret;
}

void FlaconLog(int function, int end, int result, int line)
{}
