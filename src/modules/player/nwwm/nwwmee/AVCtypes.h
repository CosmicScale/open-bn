/*
 * The AV/C commands of the Net MD recorders (AVCtypes.c): a command frame built in memory, sent as a vendor control
 * request and read back with its response, and the vendor-dependent commands of Sony on top of it.
 */
#ifndef AVCTYPES_H
#define AVCTYPES_H

#include "nwwmtypes.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The command types and response codes of an AV/C frame. */
#define AVC_CONTROL 0x00
#define AVC_STATUS 0x01
#define AVC_SPECIFIC_INQUIRY 0x02
#define AVC_NOT_IMPLEMENTED 0x08
#define AVC_ACCEPTED 0x09
#define AVC_REJECTED 0x0A
#define AVC_INTERIM 0x0F

/* The header of an AV/C frame: the command type or response code, the subunit and the opcode. */
#define AVC_HEADER_SIZE 3

/* The opcode of the vendor-dependent commands, and the operands they start with. */
#define AVC_VENDOR_DEPENDENT 0x00
#define AVC_COMPANY_ID_SONY 0x080046
#define AVC_VDC_HEADER_SIZE 8 /* the company ID of Sony and the Net MD command header */
#define AVC_VDC_COMMAND (AVC_VDC_HEADER_SIZE - 1) /* the operand of the command, the last of the header */

/*
 * The first operand after the header is the status: a command sends AVC_VDC_STATUS_NONE, and the response carries
 * its status there.
 */
#define AVC_VDC_STATUS_NONE 0xFF

/* An AV/C frame: the header, the operands and the data that follows them. */
typedef struct {
	/* 0x00 */ BYTE cts; /* the command type, or the response code */
	/* 0x01 */ BYTE subunit;
	/* 0x02 */ BYTE opcode;
	/* 0x04 */ WORD opnum; /* bytes of operand */
	/* 0x06 */ WORD dtnum; /* bytes of data */
	/* 0x08 */ BYTE *operand;
	/* 0x0C */ BYTE *data;
} /* size = 0x10 */ AVCCom;

BOOL SetBusy(BOOL busy);
BOOL RecvAVCBufClear(int fd);
BOOL NetMDCtrlRecvEmpty(int fd, BYTE *status);
BOOL NetMDUsbControlSend(int fd, DWORD request, BYTE *data, DWORD length);
BOOL SendAVC(int fd, BYTE *frame, DWORD length);
BOOL RecvAVCNoWait(int fd, BYTE *frame, DWORD *length);
BOOL RecvAVC(int fd, BYTE *frame, DWORD *length);
BOOL NetMDUsbControlRecv(int fd, DWORD request, BYTE *data, DWORD length, DWORD *received);
BOOL AVCCom_Init(AVCCom *com, BYTE cts, BYTE subunit, BYTE opcode, WORD opnum, WORD dtnum);
BOOL AVCCom_Free(AVCCom *com);
void AVCCom_SetOperand(AVCCom *com, WORD index, BYTE value);
BYTE AVCCom_GetCTS(AVCCom *com);
BYTE AVCCom_GetOperand(AVCCom *com, WORD index);
BOOL AVCCom_SetDtNum(AVCCom *com, WORD dtnum);
BYTE AVCCom_GetData(AVCCom *com, WORD index);
BYTE *AVCCom_GetDataAdd(AVCCom *com, WORD index);
BOOL AVCCom_Send(AVCCom *com, int fd);
BOOL AVCCom_Recv(AVCCom *com, int fd);
BOOL AVCVDCom_Init(AVCCom *com, BYTE cts, BYTE subunit, BYTE command, BYTE opnum, WORD dtnum);
BOOL AVCVDCom_Free(AVCCom *com);
void AVCVDCom_SetVdcOperand(AVCCom *com, WORD index, BYTE value);
BYTE AVCVDCom_GetVdcOperand(AVCCom *com, WORD index);
void AVCVDCom_SetOperand(AVCCom *com, WORD index, BYTE value);
BYTE AVCVDCom_GetOperand(AVCCom *com, WORD index);
BOOL AVCVDCom_Recv(AVCCom *com, int fd, BOOL wait);
BOOL AVCVDCom_Send(AVCCom *com, int fd);
BYTE *AVCVDCom_GetDataAdd(AVCCom *com, WORD index);
BOOL AVCVDCom_SetDtNum(AVCCom *com, WORD dtnum);

#ifdef __cplusplus
}
#endif

#endif /* AVCTYPES_H */
