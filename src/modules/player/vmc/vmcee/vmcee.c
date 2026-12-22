/*
 * The protocol of the Memory Card (VMC): each operation is a numbered command whose parameters, data and answer go
 * through the packets of the USB transport; most answers are a 2-byte big-endian status, 0 = success.
 */
#include <sys/types.h>
#include <string.h>

#include "../../vmclinux.h"
#include "vmcee.h"

/* The commands; a command and the next number form the two steps of one operation. */
#define VMC_CMD_USER_NAME_GET 0x0000
#define VMC_CMD_USER_NAME_SET 0x0010
#define VMC_CMD_SEND_COMMAND 0x1000
#define VMC_CMD_RECEIVE_COMMAND 0x1010
#define VMC_CMD_FILE_INFO 0x2000
#define VMC_CMD_FILE_WRITE 0x2020
#define VMC_CMD_FILE_DELETE 0x2030
#define VMC_CMD_FILE_COUNT 0x2040
#define VMC_CMD_FILE_SPACE 0x2050
#define VMC_CMD_FILE_MOVE 0x2060
#define VMC_CMD_FILE_RENAME 0x2090
#define VMC_CMD_DEVICE_INFO_READ 0x3000
#define VMC_CMD_DEVICE_INFO_WRITE 0x3010
#define VMC_CMD_INSTANCE_INFO_READ 0x4000
#define VMC_CMD_INSTANCE_INFO_WRITE 0x4010
#define VMC_CMD_CODEC_INFO_READ 0x5000
#define VMC_CMD_CODEC_INFO_WRITE 0x5010
#define VMC_CMD_CODEC_DELETE 0x5020
#define VMC_CMD_CODEC_WRITE 0x5030
#define VMC_CMD_OTHER_FILE_INFO_READ 0x8000
#define VMC_CMD_OTHER_FILE_READ 0x8010
#define VMC_CMD_OTHER_FILE_WRITE 0x8020
#define VMC_CMD_OTHER_FILE_DELETE 0x8030
#define VMC_CMD_OTHER_FILE_COUNT 0x8040
#define VMC_CMD_OTHER_FILE_INFO_WRITE 0x8050
#define VMC_CMD_PROGRAM_WRITE 0xA000
#define VMC_CMD_CLOCK_SET 0xB000
#define VMC_CMD_CLOCK_READ 0xB001

#define VMC_USER_NAME_SIZE 32
#define VMC_INFO_SIZE 0x200
#define VMC_CODEC_INFO_SIZE 8
#define VMC_CODEC_SIZE 64
#define VMC_FILE_NAME_SIZE 64

#define VMC_STATUS(buf) ((buf)[1] | ((buf)[0] << 8))
#define VMC_VALID_FNO(fno) ((fno) >= 1 && (fno) <= VMC_MAX_FILES)

static int VMCReceiveInfo(int fd, u_short command, void *data, int size);
static int VMCSendInfo(int fd, u_short command, void *data, int size);

int VMCGetUserName(int fd, char *name)
{
	if (name == NULL) {
		return 0;
	}
	return VMCReceiveInfo(fd, VMC_CMD_USER_NAME_GET, name, VMC_USER_NAME_SIZE);
}

int VMCSetUserName(int fd, char *name)
{
	if (name == NULL) {
		return 0;
	}
	return VMCSendInfo(fd, VMC_CMD_USER_NAME_SET, name, VMC_USER_NAME_SIZE);
}

int VMCSendCommand(int fd, VMCCommand *command)
{
	u_char buf[16];
	u_char *header;
	int size;

	header = (u_char *)command;
	switch (command->type) {
	case VMC_AUTH_REQ:
	case VMC_CONTENTS_KEY_IND:
	case VMC_CHECK_CONTENTS_REQ:
		size = VMC_COMMAND_HEADER_SIZE + (header[4] << 24) + (header[5] << 16) + (header[6] << 8) + header[7];
		break;
	default:
		return 0;
	}
	if (!VMCSendInfo(fd, VMC_CMD_SEND_COMMAND, command, size)) {
		return 0;
	}
	if (!VMCReceiveInfo(fd, VMC_CMD_SEND_COMMAND, buf, 2)) {
		return 0;
	}
	return VMC_STATUS(buf) == 0;
}

int VMCReceiveCommand(int fd, VMCCommand *command)
{
	u_char *header;
	int size;

	header = (u_char *)command;
	switch (command->type) {
	case VMC_AUTH_ACK:
	case VMC_CHECK_CONTENTS_ACK:
		size = VMC_COMMAND_HEADER_SIZE + (header[4] << 24) + (header[5] << 16) + (header[6] << 8) + header[7];
		break;
	default:
		return 0;
	}
	if (!VMCSendInfo(fd, VMC_CMD_RECEIVE_COMMAND, command, VMC_COMMAND_HEADER_SIZE)) {
		return 0;
	}
	if (!VMCReceiveInfo(fd, VMC_CMD_RECEIVE_COMMAND, command, size)) {
		return 0;
	}
	return command->result == 0;
}

int VMCReadFileInfo(int fd, u_short fno, VMCFileInfo *info)
{
	u_char buf[16];

	if (!VMC_VALID_FNO(fno)) {
		return 0;
	}
	if (info == NULL) {
		return 0;
	}
	buf[0] = fno >> 8;
	buf[1] = fno;
	if (!VMCSendInfo(fd, VMC_CMD_FILE_INFO, buf, 2)) {
		return 0;
	}
	if (!VMCReceiveInfo(fd, VMC_CMD_FILE_INFO, buf, 2)) {
		return 0;
	}
	if (VMC_STATUS(buf) != 0) {
		return 0;
	}
	if (!VMCReceiveInfo(fd, VMC_CMD_FILE_INFO + 1, info, VMC_INFO_SIZE)) {
		return 0;
	}
	return 1;
}

int VMCWriteFileStart(int fd, u_short fno, u_int size)
{
	u_char buf[16];
	int result;

	buf[0] = size >> 24;
	buf[1] = size >> 16;
	buf[2] = size >> 8;
	buf[3] = size;
	buf[4] = fno >> 8;
	buf[5] = fno;
	if (!(result = VMCSendInfo(fd, VMC_CMD_FILE_WRITE, buf, 6))) {
		return 0;
	}
	if (!(result = VMCReceiveInfo(fd, VMC_CMD_FILE_WRITE, buf, 2))) {
		return 0;
	}
	if (VMC_STATUS(buf) != 0) {
		return 0;
	}
	if ((result = VmcSendRecvData(fd, VMC_CMD_FILE_WRITE + 1, size)) != 0) {
		return 0;
	}
	VmcSync(0, 0, &result);
	return result == 0;
}

int VMCWriteFileBlock(int fd, u_char *data, int size, int last)
{
	u_short status;
	int result;

	if ((result = VmcSendData(fd, data, size, &status)) != 0) {
		return 0;
	}
	VmcSync(0, 0, &result);
	if (result != 0) {
		return 0;
	}
	if (status != 0) {
		return 0;
	}
	if (last) {
		if ((result = VmcGetEnd(fd, &status)) != 0) {
			return 0;
		}
		VmcSync(0, 0, &result);
		if (result != 0) {
			return 0;
		}
		if (status != 0) {
			return 0;
		}
	}
	return 1;
}

int VMCReadWriteStop(int fd)
{
	u_short status;
	int result;

	if ((result = VmcSendTransferStop(fd, &status)) != 0) {
		return 0;
	}
	VmcSync(0, 0, &result);
	return 1;
}

int VMCDeleteFile(int fd, u_short fno)
{
	u_char buf[16];

	if (!VMC_VALID_FNO(fno)) {
		return 0;
	}
	buf[0] = fno >> 8;
	buf[1] = fno;
	if (!VMCSendInfo(fd, VMC_CMD_FILE_DELETE, buf, 2)) {
		return 0;
	}
	if (!VMCReceiveInfo(fd, VMC_CMD_FILE_DELETE, buf, 2)) {
		return 0;
	}
	return VMC_STATUS(buf) == 0;
}

int VMCFileCount(int fd)
{
	u_char buf[16];

	if (!VMCReceiveInfo(fd, VMC_CMD_FILE_COUNT, buf, 2)) {
		return -1;
	}
	return VMC_STATUS(buf);
}

u_int VMCFileSpace(int fd)
{
	u_char buf[16];

	if (!VMCReceiveInfo(fd, VMC_CMD_FILE_SPACE, buf, 4)) {
		return -1;
	}
	return (buf[0] << 24) | (buf[1] << 16) | (buf[2] << 8) | buf[3];
}

int VMCDeviceInfoRead(int fd, VMCDeviceInfo *info)
{
	if (info == NULL) {
		return 0;
	}
	return VMCReceiveInfo(fd, VMC_CMD_DEVICE_INFO_READ, info, VMC_INFO_SIZE);
}

int VMCDeviceInfoWrite(int fd, VMCDeviceInfo *info)
{
	return VMCSendInfo(fd, VMC_CMD_DEVICE_INFO_WRITE, info, VMC_INFO_SIZE);
}

int VMCInstanceInfoRead(int fd, u_char *info)
{
	return VMCReceiveInfo(fd, VMC_CMD_INSTANCE_INFO_READ, info, VMC_INFO_SIZE);
}

int VMCInstanceInfoWrite(int fd, u_char *info)
{
	return VMCSendInfo(fd, VMC_CMD_INSTANCE_INFO_WRITE, info, VMC_INFO_SIZE);
}

int VMCReadCodecInfo(int fd, u_short codec, u_char *info)
{
	u_char buf[16];

	buf[0] = codec >> 8;
	buf[1] = codec;
	if (!VMCSendInfo(fd, VMC_CMD_CODEC_INFO_READ, buf, 2)) {
		return 0;
	}
	if (!VMCReceiveInfo(fd, VMC_CMD_CODEC_INFO_READ, info, VMC_CODEC_INFO_SIZE)) {
		return 0;
	}
	return 1;
}

int VMCWriteCodecInfo(int fd, u_short codec, u_char *info)
{
	u_char buf[16];

	buf[0] = codec >> 8;
	buf[1] = codec;
	if (!VMCSendInfo(fd, VMC_CMD_CODEC_INFO_WRITE, buf, 2)) {
		return 0;
	}
	if (!VMCSendInfo(fd, VMC_CMD_CODEC_INFO_WRITE + 1, info, VMC_CODEC_INFO_SIZE)) {
		return 0;
	}
	return 1;
}

int VMCCodecDelete(int fd, u_short codec)
{
	u_char buf[16];

	buf[0] = codec >> 8;
	buf[1] = codec;
	if (!VMCSendInfo(fd, VMC_CMD_CODEC_DELETE, buf, 2)) {
		return 0;
	}
	if (!VMCReceiveInfo(fd, VMC_CMD_CODEC_DELETE, buf, 2)) {
		return 0;
	}
	return VMC_STATUS(buf) == 0;
}

int VMCCodecWrite(int fd, u_short codec, u_char *data)
{
	u_char buf[16];

	buf[0] = codec >> 8;
	buf[1] = codec;
	if (!VMCSendInfo(fd, VMC_CMD_CODEC_WRITE, buf, 2)) {
		return 0;
	}
	if (!VMCSendInfo(fd, VMC_CMD_CODEC_WRITE + 1, data, VMC_CODEC_SIZE)) {
		return 0;
	}
	return 1;
}

int VMCReadOtherFileInfo(int fd, u_short fno, VMCFileInfo *info)
{
	u_char buf[16];

	buf[0] = fno >> 8;
	buf[1] = fno;
	if (!VMCSendInfo(fd, VMC_CMD_OTHER_FILE_INFO_READ, buf, 2)) {
		return 0;
	}
	if (!VMCReceiveInfo(fd, VMC_CMD_OTHER_FILE_INFO_READ, buf, 2)) {
		return 0;
	}
	if (VMC_STATUS(buf) != 0) {
		return 0;
	}
	if (!VMCReceiveInfo(fd, VMC_CMD_OTHER_FILE_INFO_READ + 1, info, VMC_INFO_SIZE)) {
		return 0;
	}
	return 1;
}

int VMCReadOtherFileStart(int fd, u_short fno)
{
	u_char buf[16];
	int size;

	buf[0] = fno >> 8;
	buf[1] = fno;
	if (!VMCSendInfo(fd, VMC_CMD_OTHER_FILE_READ, buf, 2)) {
		return -1;
	}
	if (!VMCReceiveInfo(fd, VMC_CMD_OTHER_FILE_READ, buf, 4)) {
		return -1;
	}
	size = (buf[0] << 24) | (buf[1] << 16) | (buf[2] << 8) | buf[3];
	if (VmcSendSendData(fd, VMC_CMD_OTHER_FILE_READ + 1, size) != 0) {
		return -1;
	}
	return size;
}

int VMCReadOtherFileBlock(int fd, u_char *data, int size, int last)
{
	u_short status;
	int result;

	if ((result = VmcRecvData(fd, data, size, &status)) != 0) {
		return 0;
	}
	VmcSync(0, 0, &result);
	if (result != 0) {
		return 0;
	}
	if (status != 0) {
		return 0;
	}
	if (last) {
		if ((result = VmcGetEnd(fd, &status)) != 0) {
			return 0;
		}
		VmcSync(0, 0, &result);
		if (result != 0) {
			return 0;
		}
		if (status != 0) {
			return 0;
		}
	}
	return 1;
}

int VMCWriteOtherFileInfo(int fd, u_short fno, VMCFileInfo *info)
{
	u_char buf[16];

	buf[0] = fno >> 8;
	buf[1] = fno;
	if (!VMCSendInfo(fd, VMC_CMD_OTHER_FILE_INFO_WRITE, buf, 2)) {
		return 0;
	}
	if (!VMCReceiveInfo(fd, VMC_CMD_OTHER_FILE_INFO_WRITE, buf, 2)) {
		return 0;
	}
	if (VMC_STATUS(buf) != 0) {
		return 0;
	}
	if (!VMCSendInfo(fd, VMC_CMD_OTHER_FILE_INFO_WRITE + 1, info, VMC_INFO_SIZE)) {
		return 0;
	}
	return 1;
}

int VMCWriteOtherFileStart(int fd, u_short fno, u_int size)
{
	u_char buf[16];
	int result;

	buf[0] = size >> 24;
	buf[1] = size >> 16;
	buf[2] = size >> 8;
	buf[3] = size;
	buf[4] = fno >> 8;
	buf[5] = fno;
	if (!(result = VMCSendInfo(fd, VMC_CMD_OTHER_FILE_WRITE, buf, 6))) {
		return 0;
	}
	if (!(result = VMCReceiveInfo(fd, VMC_CMD_OTHER_FILE_WRITE, buf, 2))) {
		return 0;
	}
	if (VMC_STATUS(buf) != 0) {
		return 0;
	}
	if ((result = VmcSendRecvData(fd, VMC_CMD_OTHER_FILE_WRITE + 1, size)) != 0) {
		return 0;
	}
	VmcSync(0, 0, &result);
	return result == 0;
}

int VMCWriteOtherFileBlock(int fd, u_char *data, int size, int last)
{
	return VMCWriteFileBlock(fd, data, size, last);
}

int VMCDeleteOtherFile(int fd, u_short fno)
{
	u_char buf[16];

	buf[0] = fno >> 8;
	buf[1] = fno;
	if (!VMCSendInfo(fd, VMC_CMD_OTHER_FILE_DELETE, buf, 2)) {
		return 0;
	}
	if (!VMCReceiveInfo(fd, VMC_CMD_OTHER_FILE_DELETE, buf, 2)) {
		return 0;
	}
	return VMC_STATUS(buf) == 0;
}

/* A number of -1 stands for no file. */
int VMCMoveFile(int fd, int from, int to)
{
	u_char buf[16];

	if (from != -1 && !VMC_VALID_FNO(from)) {
		return 0;
	}
	if (to != -1 && !VMC_VALID_FNO(to)) {
		return 0;
	}
	buf[0] = from >> 8;
	buf[1] = from;
	buf[2] = to >> 8;
	buf[3] = to;
	if (!VMCSendInfo(fd, VMC_CMD_FILE_MOVE, buf, 4)) {
		return 0;
	}
	if (!VMCReceiveInfo(fd, VMC_CMD_FILE_MOVE, buf, 2)) {
		return 0;
	}
	return VMC_STATUS(buf) == 0;
}

int VMCRenameFile(int fd, u_short fno, char *name)
{
	u_char buf[VMC_FILE_NAME_SIZE];

	if (!VMC_VALID_FNO(fno)) {
		return 0;
	}
	buf[0] = fno >> 8;
	buf[1] = fno;
	if (!VMCSendInfo(fd, VMC_CMD_FILE_RENAME, buf, 2)) {
		return 0;
	}
	if (!VMCReceiveInfo(fd, VMC_CMD_FILE_RENAME, buf, 2)) {
		return 0;
	}
	if (VMC_STATUS(buf) != 0) {
		return 0;
	}
	memset(buf, 0, sizeof(buf));
	strcpy(buf, name);
	if (!VMCSendInfo(fd, VMC_CMD_FILE_RENAME + 1, buf, sizeof(buf))) {
		return 0;
	}
	return 1;
}

int VMCOtherFileCount(int fd)
{
	u_char buf[16];

	if (!VMCReceiveInfo(fd, VMC_CMD_OTHER_FILE_COUNT, buf, 2)) {
		return -1;
	}
	return VMC_STATUS(buf);
}

int VMCProgramWriteStart(int fd, int type, u_int size)
{
	u_char buf[16];
	int result;

	buf[0] = size >> 24;
	buf[1] = size >> 16;
	buf[2] = size >> 8;
	buf[3] = size;
	buf[4] = type >> 8;
	buf[5] = type;
	if (!(result = VMCSendInfo(fd, VMC_CMD_PROGRAM_WRITE, buf, 6))) {
		return 0;
	}
	if ((result = VmcSendRecvData(fd, VMC_CMD_PROGRAM_WRITE + 1, size)) != 0) {
		return 0;
	}
	VmcSync(0, 0, &result);
	return result == 0;
}

int VMCProgramWriteBlock(int fd, u_char *data, int size, int last)
{
	return VMCWriteFileBlock(fd, data, size, last);
}

int VMCSetClock(int fd, u_int clock)
{
	u_char buf[16];

	buf[0] = clock >> 24;
	buf[1] = clock >> 16;
	buf[2] = clock >> 8;
	buf[3] = clock;
	if (!VMCSendInfo(fd, VMC_CMD_CLOCK_SET, buf, 4)) {
		return 0;
	}
	if (!VMCReceiveInfo(fd, VMC_CMD_CLOCK_SET, buf, 2)) {
		return 0;
	}
	return VMC_STATUS(buf) == 0;
}

u_int VMCReadClock(int fd)
{
	u_char buf[16];

	if (!VMCReceiveInfo(fd, VMC_CMD_CLOCK_READ, buf, 4)) {
		return -1;
	}
	return (buf[0] << 24) | (buf[1] << 16) | (buf[2] << 8) | buf[3];
}

static int VMCReceiveInfo(int fd, u_short command, void *data, int size)
{
	u_short status;
	int result;

	if ((result = VmcReceivePacket(fd, command, data, size, &status)) != 0) {
		return 0;
	}
	VmcSync(0, 0, &result);
	return result == 0;
}

static int VMCSendInfo(int fd, u_short command, void *data, int size)
{
	u_short status;
	int result;

	if ((result = VmcSendPacket(fd, command, data, size, &status)) != 0) {
		return 0;
	}
	VmcSync(0, 0, &result);
	return result == 0;
}
