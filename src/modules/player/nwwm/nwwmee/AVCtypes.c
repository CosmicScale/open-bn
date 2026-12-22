/*
 * The AV/C commands of the Net MD recorders: a frame is sent as one vendor control request, and its response is
 * read back once the recorder signals it is ready. bBusy keeps the transport to one command at a time: it is set
 * when a command is sent and cleared when its final response has been read.
 */
#include <stdlib.h>
#include <string.h>

#include "AVCtypes.h"

/* The vendor requests of the recorder. */
#define NETMD_REQUEST_STATUS 0x01 /* 4 bytes: whether a response is waiting, and its length */
#define NETMD_REQUEST_COMMAND 0x80
#define NETMD_REQUEST_RESPONSE 0x81

/* The big-endian 16-bit value at p. */
#define AVC_WORD(p) ((*(p) << 8) + *((p) + 1))

/* The largest frame. */
#define AVC_FRAME_SIZE 512

/* The byte of a vendor-dependent frame that holds its status. */
#define VDC_STATUS (AVC_HEADER_SIZE + AVC_VDC_HEADER_SIZE)

volatile BOOL bBusy = FALSE;

BOOL SetBusy(BOOL busy)
{
	bBusy = busy;
	return bBusy;
}

/* Reads and drops a response left waiting by an earlier command. */
BOOL RecvAVCBufClear(int fd)
{
	BYTE status[4];
	BYTE frame[AVC_FRAME_SIZE];
	DWORD received;
	DWORD length;

	status[0] = 0;
	if (!SonyUsbControlRecive(fd, NETMD_REQUEST_STATUS, status, 4, &received)) {
		return FALSE;
	}
	if (status[0] == 0) {
		return TRUE;
	}
	length = status[2] + (status[3] << 8);
	if (length > AVC_FRAME_SIZE) {
		length = AVC_FRAME_SIZE;
	}
	return SonyUsbControlRecive(fd, NETMD_REQUEST_RESPONSE, frame, length, &received) != 0;
}

BOOL NetMDCtrlRecvEmpty(int fd, BYTE *status)
{
	BYTE ready[4];
	BYTE frame[AVC_FRAME_SIZE];
	DWORD received;
	DWORD length;

	*status = 0;
	ready[0] = 0;
	if (!SonyUsbControlRecive(fd, NETMD_REQUEST_STATUS, ready, 4, &received)) {
		return FALSE;
	}
	if (ready[0] == 0) {
		return TRUE;
	}
	length = ready[2] + (ready[3] << 8);
	if (length > AVC_FRAME_SIZE) {
		length = AVC_FRAME_SIZE;
	}
	if (SonyUsbControlRecive(fd, NETMD_REQUEST_RESPONSE, frame, length, &received) && received > VDC_STATUS) {
		*status = frame[VDC_STATUS];
	}
	return FALSE;
}

BOOL NetMDUsbControlSend(int fd, DWORD request, BYTE *data, DWORD length)
{
	BOOL ret;

	while (bBusy)
		;
	SetBusy(TRUE);
	if (!RecvAVCBufClear(fd)) {
		SetBusy(FALSE);
		return FALSE;
	}
	ret = SonyUsbControlSend(fd, request, data, length);
	if (!ret) {
		SetBusy(FALSE);
	}
	return ret;
}

BOOL SendAVC(int fd, BYTE *frame, DWORD length)
{
	return NetMDUsbControlSend(fd, NETMD_REQUEST_COMMAND, frame, length);
}

/* Reads the response to the command sent last; an interim response leaves the transport busy. */
BOOL RecvAVCNoWait(int fd, BYTE *frame, DWORD *length)
{
	BYTE status[4];
	DWORD received;

	status[0] = 0;
	do {
		if (!SonyUsbControlRecive(fd, NETMD_REQUEST_STATUS, status, 4, &received)) {
			SetBusy(FALSE);
			return FALSE;
		}
	} while (status[0] == 0);
	if (status[1] != NETMD_REQUEST_RESPONSE) {
		return FALSE;
	}
	*length = status[2] + (status[3] << 8);
	if (*length > AVC_FRAME_SIZE) {
		*length = AVC_FRAME_SIZE;
	}
	if (!SonyUsbControlRecive(fd, NETMD_REQUEST_RESPONSE, frame, *length, &received)) {
		SetBusy(FALSE);
		return FALSE;
	}
	if (frame[0] != AVC_INTERIM) {
		SetBusy(FALSE);
	}
	return TRUE;
}

/* Reads responses until the final one. */
BOOL RecvAVC(int fd, BYTE *frame, DWORD *length)
{
	frame[0] = AVC_INTERIM;
	while (frame[0] == AVC_INTERIM) {
		if (!RecvAVCNoWait(fd, frame, length)) {
			return FALSE;
		}
	}
	return TRUE;
}

BOOL NetMDUsbControlRecv(int fd, DWORD request, BYTE *data, DWORD length, DWORD *received)
{
	BOOL ret;

	if (request == 0xFF) {
		ret = SonyUsbControlRecive(fd, 0xFF, data, length, received);
	} else {
		ret = RecvAVC(fd, data, received);
	}
	SetBusy(FALSE);
	return ret;
}

BOOL AVCCom_Init(AVCCom *com, BYTE cts, BYTE subunit, BYTE opcode, WORD opnum, WORD dtnum)
{
	com->cts = cts;
	com->subunit = subunit;
	com->opcode = opcode;
	com->data = NULL;
	com->operand = NULL;
	com->opnum = opnum;
	com->dtnum = dtnum;
	if (com->opnum != 0) {
		com->operand = malloc(com->opnum);
		if (com->operand == NULL) {
			return FALSE;
		}
	}
	if (dtnum != 0) {
		com->data = malloc(com->dtnum);
		if (com->data == NULL) {
			return FALSE;
		}
	}
	return TRUE;
}

BOOL AVCCom_Free(AVCCom *com)
{
	if (com->operand != NULL) {
		free(com->operand);
	}
	if (com->data != NULL) {
		free(com->data);
	}
	return TRUE;
}

void AVCCom_SetOperand(AVCCom *com, WORD index, BYTE value)
{
	com->operand[index] = value;
}

BYTE AVCCom_GetCTS(AVCCom *com)
{
	return com->cts;
}

BYTE AVCCom_GetOperand(AVCCom *com, WORD index)
{
	return com->operand[index];
}

BOOL AVCCom_SetDtNum(AVCCom *com, WORD dtnum)
{
	if (com->data != NULL) {
		free(com->data);
	}
	com->dtnum = dtnum;
	com->data = NULL;
	if (com->dtnum != 0) {
		com->data = malloc(com->dtnum);
		if (com->data == NULL) {
			return FALSE;
		}
	}
	return TRUE;
}

BYTE AVCCom_GetData(AVCCom *com, WORD index)
{
	return com->data[index];
}

BYTE *AVCCom_GetDataAdd(AVCCom *com, WORD index)
{
	return &com->data[index];
}

BOOL AVCCom_Send(AVCCom *com, int fd)
{
	DWORD size;
	BYTE *frame;
	BOOL ret;

	size = AVC_HEADER_SIZE + com->opnum + com->dtnum;
	frame = malloc(size);
	if (frame == NULL) {
		return FALSE;
	}
	frame[0] = com->cts;
	frame[1] = com->subunit;
	frame[2] = com->opcode;
	if (com->opnum != 0) {
		memcpy(frame + AVC_HEADER_SIZE, com->operand, com->opnum);
	}
	if (com->dtnum != 0) {
		memcpy(frame + AVC_HEADER_SIZE + com->opnum, com->data, com->dtnum);
	}
	ret = SendAVC(fd, frame, size);
	free(frame);
	return ret;
}

/*
 * Reads the response to com into com. A response with data may carry less than was asked for: its length is then
 * taken from the last operands.
 */
BOOL AVCCom_Recv(AVCCom *com, int fd)
{
	BYTE frame[AVC_FRAME_SIZE];
	DWORD received;
	WORD size;
	BOOL ret;

	size = AVC_HEADER_SIZE + com->opnum + com->dtnum;
	ret = RecvAVC(fd, frame, &received);
	if (com->dtnum != 0 && (WORD)received > AVC_HEADER_SIZE + com->opnum) {
		if ((WORD)received < AVC_HEADER_SIZE + com->opnum || com->opnum < 4) {
			return FALSE;
		}
		if (com->dtnum < AVC_WORD(frame + AVC_HEADER_SIZE + com->opnum - 4)) {
			return FALSE;
		}
		com->dtnum = AVC_WORD(frame + AVC_HEADER_SIZE + com->opnum - 4);
		size = AVC_HEADER_SIZE + com->opnum + com->dtnum;
	}
	if (received != size) {
		ret = FALSE;
	} else if (frame[0] == AVC_REJECTED) {
		ret = FALSE;
	} else if (frame[2] != com->opcode) {
		ret = FALSE;
	}
	if (ret) {
		com->cts = frame[0];
		com->subunit = frame[1];
		com->opcode = frame[2];
		if (com->opnum != 0) {
			memcpy(com->operand, frame + AVC_HEADER_SIZE, com->opnum);
		}
		if (com->dtnum != 0) {
			memcpy(com->data, frame + AVC_HEADER_SIZE + com->opnum, com->dtnum);
		}
	}
	return ret;
}

BOOL AVCVDCom_Init(AVCCom *com, BYTE cts, BYTE subunit, BYTE command, BYTE opnum, WORD dtnum)
{
	if (!AVCCom_Init(com, cts, subunit, AVC_VENDOR_DEPENDENT, opnum + AVC_VDC_HEADER_SIZE, dtnum)) {
		return FALSE;
	}
	AVCCom_SetOperand(com, 0, AVC_COMPANY_ID_SONY >> 16);
	AVCCom_SetOperand(com, 1, (AVC_COMPANY_ID_SONY >> 8) & 0xFF);
	AVCCom_SetOperand(com, 2, AVC_COMPANY_ID_SONY & 0xFF);
	AVCCom_SetOperand(com, 3, 0xF0); /* the Net MD command header */
	AVCCom_SetOperand(com, 4, 0x03);
	AVCCom_SetOperand(com, 5, 0x01);
	AVCCom_SetOperand(com, 6, 0x03);
	AVCCom_SetOperand(com, AVC_VDC_COMMAND, command);
	return TRUE;
}

BOOL AVCVDCom_Free(AVCCom *com)
{
	return AVCCom_Free(com);
}

/* The operands of a vendor-dependent command are counted after its header. */
void AVCVDCom_SetVdcOperand(AVCCom *com, WORD index, BYTE value)
{
	AVCCom_SetOperand(com, index + AVC_VDC_HEADER_SIZE, value);
}

BYTE AVCVDCom_GetVdcOperand(AVCCom *com, WORD index)
{
	return (com->operand + index)[AVC_VDC_HEADER_SIZE];
}

void AVCVDCom_SetOperand(AVCCom *com, WORD index, BYTE value)
{
	AVCCom_SetOperand(com, index, value);
}

BYTE AVCVDCom_GetOperand(AVCCom *com, WORD index)
{
	return com->operand[index];
}

/*
 * Reads the response to com into com, waiting for the final one if wait is set. When the response is not the
 * expected one, its status byte is left in the first operand after the header.
 */
BOOL AVCVDCom_Recv(AVCCom *com, int fd, BOOL wait)
{
	BYTE frame[AVC_FRAME_SIZE];
	DWORD received;
	WORD size;
	BOOL ret;

	size = AVC_HEADER_SIZE + com->opnum + com->dtnum;
	if (wait) {
		ret = RecvAVC(fd, frame, &received);
	} else {
		ret = RecvAVCNoWait(fd, frame, &received);
	}
	if (received != size) {
		ret = FALSE;
	} else if (frame[0] == AVC_REJECTED) {
		ret = FALSE;
	} else if (frame[2] != com->opcode) {
		ret = FALSE;
	} else if (frame[AVC_HEADER_SIZE + AVC_VDC_COMMAND] != AVCCom_GetOperand(com, AVC_VDC_COMMAND)) {
		ret = FALSE;
	} else if (com->cts == AVC_CONTROL && frame[VDC_STATUS] != 0 && frame[VDC_STATUS] != 1) {
		ret = FALSE;
	}
	if (ret) {
		com->cts = frame[0];
		com->subunit = frame[1];
		com->opcode = frame[2];
		if (com->opnum != 0) {
			memcpy(com->operand, frame + AVC_HEADER_SIZE, com->opnum);
		}
		if (com->dtnum != 0) {
			memcpy(com->data, frame + AVC_HEADER_SIZE + com->opnum, com->dtnum);
		}
	} else {
		AVCVDCom_SetVdcOperand(com, 0, frame[VDC_STATUS]);
	}
	return ret;
}

BOOL AVCVDCom_Send(AVCCom *com, int fd)
{
	return AVCCom_Send(com, fd);
}

BYTE *AVCVDCom_GetDataAdd(AVCCom *com, WORD index)
{
	return AVCCom_GetDataAdd(com, index);
}

BOOL AVCVDCom_SetDtNum(AVCCom *com, WORD dtnum)
{
	return AVCCom_SetDtNum(com, dtnum);
}
