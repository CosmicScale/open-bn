/*
 * The USB transport of the Net MD recorders on Linux: the devices are the nodes /dev/usbpd, /dev/usbpd1 ...
 * /dev/usbpd15 of the usbpd driver; the AV/C commands go as vendor control requests, the track data through the
 * bulk pipe in blocks of at most 16 KB.
 */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "sonyusb.h"

#define SONYUSB_BLOCK_SIZE 0x4000
#define SONYUSB_TIMEOUT 1500
#define SONYUSB_REQUEST_OUT 0x41 /* vendor, to the interface */
#define SONYUSB_REQUEST_IN 0xC1 /* vendor, from the interface */

/*
 * The connection information NwwmGetConnectInfo fills: byte 0 the number of devices (SONYUSB_MAX_DEVICES), byte 1
 * how many of them opened, then for each device its number, 0xFF when it did not open.
 */
#define NWWM_CONNECT_INFO_SIZE 80

int SonyUsbOpen(char *device, int *fd)
{
	char path[16];

	if (*device == 0) {
		strcpy(path, "/dev/usbpd");
	} else {
		sprintf(path, "/dev/usbpd%d", *device);
	}
	*fd = open(path, O_RDWR);
	return 1;
}

int SonyUsbClose(int fd)
{
	close(fd);
	return 1;
}

static int GetDescriptor(int fd, void *descriptor)
{
	return ioctl(fd, SONYUSB_IOCTL_GET_DESCRIPTOR, descriptor);
}

static int NwwmGetConnectInfo(u_char *info)
{
	char path[16];
	int i;
	int count;
	int fd;

	for (i = 0, count = 0; i < SONYUSB_MAX_DEVICES; i++) {
		if (i == 0) {
			strcpy(path, "/dev/usbpd");
		} else {
			sprintf(path, "/dev/usbpd%d", i);
		}
		fd = open(path, O_RDWR);
		if (fd != -1) {
			info[i + 2] = i;
			count++;
		} else {
			info[i + 2] = 0xFF;
		}
		close(fd);
	}
	info[0] = SONYUSB_MAX_DEVICES;
	info[1] = count;
	return 0;
}

int SonyUsbEnumerateDevices(void)
{
	u_char info[NWWM_CONNECT_INFO_SIZE];

	if (NwwmGetConnectInfo(info) != 0) {
		return 0;
	}
	return info[1];
}

int SonyUsbGetDeviceName(int index, int *device)
{
	u_char info[NWWM_CONNECT_INFO_SIZE];

	if (NwwmGetConnectInfo(info) != 0) {
		return 0;
	}
	*device = info[index + 2];
	return 1;
}

int SonyUsbControlSend(int fd, u_char request, void *data, u_short length)
{
	SonyUsbControlRequest req;

	req.timeout = SONYUSB_TIMEOUT;
	req.request = request;
	req.requesttype = SONYUSB_REQUEST_OUT;
	req.value = 0;
	req.index = 0;
	req.length = length;
	req.data = data;
	return ioctl(fd, SONYUSB_IOCTL_CONTROL_OUT, &req) == 0;
}

int SonyUsbControlRecive(int fd, u_char request, void *data, u_short length)
{
	SonyUsbControlRequest req;

	req.timeout = SONYUSB_TIMEOUT;
	req.request = request;
	req.requesttype = SONYUSB_REQUEST_IN;
	req.value = 0;
	req.index = 0;
	req.length = length;
	req.data = data;
	return ioctl(fd, SONYUSB_IOCTL_CONTROL_IN, &req) == 0;
}

int SonyUsbDataSend(int fd, u_char *data, int size)
{
	int rest = size;
	int len = rest > SONYUSB_BLOCK_SIZE ? SONYUSB_BLOCK_SIZE : rest;
	int sent = 0;
	u_char *p = data;
	int n;

	while (len > 0) {
		n = write(fd, p, len);
		if (n > 0) {
			p += n;
			sent += n;
			rest -= n;
			len = rest > SONYUSB_BLOCK_SIZE ? SONYUSB_BLOCK_SIZE : rest;
		} else {
			printf("SonyUsbDataSend:write error\n");
			break;
		}
	}
	return sent == size;
}

int NwwmGetProductId(int fd, u_short *product_id)
{
	u_short descriptor[16];

	GetDescriptor(fd, descriptor);
	*product_id = descriptor[5];
	return 1;
}
