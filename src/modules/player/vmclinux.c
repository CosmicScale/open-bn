/*
 * The USB transport of the Memory Card (VMC) on Linux: a command is announced with a vendor request, its data goes
 * through the bulk pipe in blocks of at most 4 KB while the device reports it is ready.
 */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "vmclinux.h"

#define VMC_BLOCK_SIZE 0x1000
#define VMC_REQUEST_TYPE 0x40 /* vendor, to the device */
#define VMC_TIMEOUT 50

static int GetDescriptor(int fd, void *descriptor)
{
	return ioctl(fd, VMC_IOCTL_GET_DESCRIPTOR, descriptor);
}

int VmcGetProductId(int fd, u_short *product_id)
{
	u_short descriptor[16];

	GetDescriptor(fd, descriptor);
	*product_id = descriptor[5];
	return 1;
}

int VmcSendSendData(int fd, u_short command, u_int size)
{
	u_char buf[6];
	VmcControlRequest req;

	buf[0] = command;
	buf[1] = command >> 8;
	buf[2] = size;
	buf[3] = size >> 8;
	buf[4] = size >> 16;
	buf[5] = size >> 24;
	req.timeout = VMC_TIMEOUT;
	req.request = VMC_REQ_SEND_DATA;
	req.requesttype = VMC_REQUEST_TYPE;
	req.value = 0;
	req.index = 0;
	req.length = sizeof(buf);
	req.data = buf;
	return ioctl(fd, VMC_IOCTL_CONTROL_OUT, &req);
}

int VmcSendRecvData(int fd, u_short command, u_int size)
{
	u_char buf[6];
	VmcControlRequest req;

	buf[0] = command;
	buf[1] = command >> 8;
	buf[2] = size;
	buf[3] = size >> 8;
	buf[4] = size >> 16;
	buf[5] = size >> 24;
	req.timeout = VMC_TIMEOUT;
	req.request = VMC_REQ_RECV_DATA;
	req.requesttype = VMC_REQUEST_TYPE;
	req.value = 0;
	req.index = 0;
	req.length = sizeof(buf);
	req.data = buf;
	return ioctl(fd, VMC_IOCTL_CONTROL_OUT, &req);
}

int VmcGetStatus(int fd, u_short *status)
{
	VmcControlRequest req;
	u_short value;
	int result;

	req.timeout = VMC_TIMEOUT;
	req.request = VMC_REQ_GET_STATUS;
	req.requesttype = VMC_REQUEST_TYPE;
	req.value = 0;
	req.index = 0;
	req.length = sizeof(value);
	req.data = &value;
	result = ioctl(fd, VMC_IOCTL_CONTROL_IN, &req);
	if (status) {
		*status = value;
	}
	return result;
}

int VmcGetEnd(int fd, u_short *status)
{
	VmcControlRequest req;
	u_short value;
	int result;

	req.timeout = VMC_TIMEOUT;
	req.request = VMC_REQ_GET_END;
	req.requesttype = VMC_REQUEST_TYPE;
	req.value = 0;
	req.index = 0;
	req.length = sizeof(value);
	req.data = &value;
	result = ioctl(fd, VMC_IOCTL_CONTROL_IN, &req);
	if (status) {
		*status = value;
	}
	return result;
}

int VmcSendTransferStop(int fd, u_short *status)
{
	VmcControlRequest req;
	u_short value;
	int result;

	req.timeout = VMC_TIMEOUT;
	req.request = VMC_REQ_TRANSFER_STOP;
	req.requesttype = VMC_REQUEST_TYPE;
	req.value = 0;
	req.index = 0;
	req.length = sizeof(value);
	req.data = &value;
	result = ioctl(fd, VMC_IOCTL_CONTROL_IN, &req);
	if (status) {
		*status = value;
	}
	return result;
}

int VmcBulkTransferOut(int fd, void *data, u_int size, int *actual)
{
	*actual = write(fd, data, size);
	if (*actual < 0) {
		return 1;
	}
	return 0;
}

int VmcBulkTransferIn(int fd, void *data, u_int size, int *actual)
{
	*actual = read(fd, data, size);
	if (*actual < 0) {
		return 1;
	}
	return 0;
}

int VmcSendData(int fd, u_char *data, u_int size, u_short *status)
{
	u_short stat = VMC_STATUS_READY;
	int actual;
	u_int done = 0;
	u_int len;
	int result;

	while (done < size) {
		len = VMC_BLOCK_SIZE;
		if (size - done < VMC_BLOCK_SIZE) {
			len = size - done;
		}
		if ((result = VmcGetStatus(fd, &stat)) != 0) {
			break;
		}
		if (stat == VMC_STATUS_BUSY) {
			continue;
		}
		if (stat != VMC_STATUS_READY) {
			break;
		}
		if ((result = VmcBulkTransferOut(fd, data + done, len, &actual)) != 0) {
			break;
		}
		done += actual;
	}
	if (result) {
		result = VmcSendTransferStop(fd, &stat);
	}
	if (status) {
		*status = stat;
	}
	return result;
}

int VmcRecvData(int fd, u_char *data, u_int size, u_short *status)
{
	u_short stat = VMC_STATUS_READY;
	int actual;
	u_int done = 0;
	u_int len;
	int result;

	while (done < size) {
		len = VMC_BLOCK_SIZE;
		if (size - done < VMC_BLOCK_SIZE) {
			len = size - done;
		}
		if ((result = VmcGetStatus(fd, &stat)) != 0) {
			break;
		}
		if (stat == VMC_STATUS_BUSY) {
			continue;
		}
		if (stat != VMC_STATUS_READY) {
			break;
		}
		if ((result = VmcBulkTransferIn(fd, data + done, len, &actual)) != 0) {
			break;
		}
		done += actual;
	}
	if (result) {
		result = VmcSendTransferStop(fd, &stat);
	}
	if (status) {
		*status = stat;
	}
	return result;
}

int VmcSendPacket(int fd, u_short command, u_char *data, u_int size, u_short *status)
{
	u_short stat;
	int actual;
	int result;

	if (status) {
		*status = 0;
	}
	if ((result = VmcSendRecvData(fd, command, size)) != 0) {
		return result;
	}
	for (;;) {
		if ((result = VmcGetStatus(fd, &stat)) != 0) {
			break;
		}
		if (stat == VMC_STATUS_BUSY) {
			continue;
		}
		if (stat != VMC_STATUS_READY) {
			result = 1;
		}
		break;
	}
	if (result == 0) {
		result = VmcBulkTransferOut(fd, data, size, &actual);
	}
	if (result != 0) {
		result = VmcSendTransferStop(fd, status);
	} else {
		result = VmcGetEnd(fd, status);
	}
	return result;
}

int VmcReceivePacket(int fd, u_short command, u_char *data, u_int size, u_short *status)
{
	u_short stat;
	int actual;
	u_int done;
	int result;

	if (status) {
		*status = 0;
	}
	if ((result = VmcSendSendData(fd, command, size)) != 0) {
		return result;
	}
	done = 0;
	while (done < size) {
		if ((result = VmcGetStatus(fd, &stat)) != 0) {
			break;
		}
		if (stat == VMC_STATUS_BUSY) {
			continue;
		}
		if (stat != VMC_STATUS_READY) {
			break;
		}
		if ((result = VmcBulkTransferIn(fd, data + done, size - done, &actual)) != 0) {
			break;
		}
		done += actual;
	}
	if (result) {
		result = VmcSendTransferStop(fd, status);
	} else {
		result = VmcGetEnd(fd, status);
	}
	return result;
}

/* Waits for the end of a transfer: here the transfers are synchronous, so it only resets *result to 0. */
int VmcSync(int fd, int timeout, int *result)
{
	if (*result) {
		*result = 0;
	}
	return 0;
}
