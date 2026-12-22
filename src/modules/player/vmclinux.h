/*
 * The USB transport of the Memory Card (VMC) on Linux (vmclinux.c): vendor requests and bulk transfers through the
 * ioctls of the device driver.
 */
#ifndef VMCLINUX_H
#define VMCLINUX_H

#include <sys/types.h>

/* The ioctls of the driver. */
#define VMC_IOCTL_CONTROL_OUT 1 /* a control request with data to the device */
#define VMC_IOCTL_CONTROL_IN 2 /* a control request with data from the device */
#define VMC_IOCTL_GET_DESCRIPTOR 3 /* the device descriptor */

/* The vendor requests; the transfers are named from the side of the device. */
#define VMC_REQ_SEND_DATA 1 /* announces a bulk IN transfer: command and size */
#define VMC_REQ_RECV_DATA 2 /* announces a bulk OUT transfer: command and size */
#define VMC_REQ_GET_STATUS 3
#define VMC_REQ_GET_END 4
#define VMC_REQ_TRANSFER_STOP 5

/* What the device answers to VMC_REQ_GET_STATUS. */
#define VMC_STATUS_READY 0
#define VMC_STATUS_BUSY 3

/* A control request to the driver. */
typedef struct {
	/* 0x00 */ u_short length; /* of data */
	/* 0x04 */ int request;
	/* 0x08 */ int requesttype;
	/* 0x0C */ int value;
	/* 0x10 */ int index;
	/* 0x14 */ void *data;
	/* 0x18 */ int timeout;
} /* size = 0x1C */ VmcControlRequest;

int VmcGetProductId(int fd, u_short *product_id);
int VmcSendSendData(int fd, u_short command, u_int size);
int VmcSendRecvData(int fd, u_short command, u_int size);
int VmcGetStatus(int fd, u_short *status);
int VmcGetEnd(int fd, u_short *status);
int VmcSendTransferStop(int fd, u_short *status);
int VmcBulkTransferOut(int fd, void *data, u_int size, int *actual);
int VmcBulkTransferIn(int fd, void *data, u_int size, int *actual);
int VmcSendData(int fd, u_char *data, u_int size, u_short *status);
int VmcRecvData(int fd, u_char *data, u_int size, u_short *status);
int VmcSendPacket(int fd, u_short command, u_char *data, u_int size, u_short *status);
int VmcReceivePacket(int fd, u_short command, u_char *data, u_int size, u_short *status);
int VmcSync(int fd, int timeout, int *result);

#endif /* VMCLINUX_H */
