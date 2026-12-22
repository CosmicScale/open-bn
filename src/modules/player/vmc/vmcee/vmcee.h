/*
 * The protocol of the Memory Card (VMC) (vmcee.c): numbered commands with their data, over the USB transport of
 * vmclinux.c. The functions return nonzero on success unless they return a count, a size or a time.
 */
#ifndef VMCEE_H
#define VMCEE_H

#include <sys/types.h>

/* The numbers of the files are 1 to VMC_MAX_FILES. */
#define VMC_MAX_FILES 99

/* What the device says about itself. */
typedef struct {
	/* 0x000 */ u_char unk_00[0x10];
	/* 0x010 */ u_char mgid[16];
	/* 0x020 */ u_char unk_20[0x1D2];
	/* 0x1F2 */ u_short version; /* the devices from version 2 on take the identifier "vmc_t" */
	/* 0x1F4 */ u_char unk_1F4[0xC];
} /* size = 0x200 */ VMCDeviceInfo;

/* The header of a file on the device; the numbers are big-endian. */
typedef struct {
	/* 0x000 */ u_short format; /* 1 */
	/* 0x002 */ u_char unk_02[2];
	/* 0x004 */ char codec[4];
	/* 0x008 */ u_char unk_08[8];
	/* 0x010 */ u_char content_id[20];
	/* 0x024 */ u_int size; /* the bytes after the header */
	/* 0x028 */ u_char unk_28[4];
	/* 0x02C */ u_int time; /* when the file was written, in the FAT format */
	/* 0x030 */ u_int duration; /* seconds */
	/* 0x034 */ u_short unk_34; /* 0xFFFF */
	/* 0x036 */ u_char unk_36[2];
	/* 0x038 */ u_short kbps;
	/* 0x03A */ u_char unk_3A[2];
	/* 0x03C */ u_short joint_stereo;
	/* 0x03E */ u_short frame_size; /* the bytes of a sound unit of both channels */
	/* 0x040 */ char title[64];
	/* 0x080 */ char artist[64];
	/* 0x0C0 */ char album[64];
	/* 0x100 */ char comment[64];
	/* 0x140 */ char genre[64];
	/* 0x180 */ u_char unk_180[0x80];
} /* size = 0x200 */ VMCFileInfo;

/* A command of the authentication, sent to the device or received from it: an 8-byte header and the data. */
typedef struct {
	/* 0x00 */ u_char type; /* VMC_AUTH_REQ ... */
	/* 0x01 */ u_char result; /* of a received command: 0 = success */
	/* 0x04 */ u_int length; /* of data, big-endian */
	/* 0x08 */ u_char data[120];
} /* size = 0x80 */ VMCCommand;

#define VMC_COMMAND_HEADER_SIZE 8

/* The types of VMCCommand: the requests are sent, the acknowledgements received. */
#define VMC_AUTH_REQ 1
#define VMC_AUTH_ACK 2
#define VMC_CONTENTS_KEY_IND 3
#define VMC_CHECK_CONTENTS_REQ 4
#define VMC_CHECK_CONTENTS_ACK 5

int VMCGetUserName(int fd, char *name);
int VMCSetUserName(int fd, char *name);
int VMCSendCommand(int fd, VMCCommand *command);
int VMCReceiveCommand(int fd, VMCCommand *command);
int VMCReadFileInfo(int fd, u_short fno, VMCFileInfo *info);
int VMCWriteFileStart(int fd, u_short fno, u_int size);
int VMCWriteFileBlock(int fd, u_char *data, int size, int last);
int VMCReadWriteStop(int fd);
int VMCDeleteFile(int fd, u_short fno);
int VMCFileCount(int fd);
u_int VMCFileSpace(int fd);
int VMCDeviceInfoRead(int fd, VMCDeviceInfo *info);
int VMCDeviceInfoWrite(int fd, VMCDeviceInfo *info);
int VMCInstanceInfoRead(int fd, u_char *info);
int VMCInstanceInfoWrite(int fd, u_char *info);
int VMCReadCodecInfo(int fd, u_short codec, u_char *info);
int VMCWriteCodecInfo(int fd, u_short codec, u_char *info);
int VMCCodecDelete(int fd, u_short codec);
int VMCCodecWrite(int fd, u_short codec, u_char *data);
int VMCReadOtherFileInfo(int fd, u_short fno, VMCFileInfo *info);
int VMCReadOtherFileStart(int fd, u_short fno);
int VMCReadOtherFileBlock(int fd, u_char *data, int size, int last);
int VMCWriteOtherFileInfo(int fd, u_short fno, VMCFileInfo *info);
int VMCWriteOtherFileStart(int fd, u_short fno, u_int size);
int VMCWriteOtherFileBlock(int fd, u_char *data, int size, int last);
int VMCDeleteOtherFile(int fd, u_short fno);
int VMCMoveFile(int fd, int from, int to);
int VMCRenameFile(int fd, u_short fno, char *name);
int VMCOtherFileCount(int fd);
int VMCProgramWriteStart(int fd, int type, u_int size);
int VMCProgramWriteBlock(int fd, u_char *data, int size, int last);
int VMCSetClock(int fd, u_int clock);
u_int VMCReadClock(int fd);

#endif /* VMCEE_H */
