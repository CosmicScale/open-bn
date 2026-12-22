/*
 * The USB transport of the Net MD recorders on Linux (sonyusb.c): the usbpd devices, their vendor requests and the
 * bulk transfers, through the ioctls of the driver.
 */
#ifndef SONYUSB_H
#define SONYUSB_H

#include <sys/types.h>

/* The ioctls of the usbpd driver. */
#define SONYUSB_IOCTL_CONTROL_OUT 1 /* a control request with data to the device */
#define SONYUSB_IOCTL_CONTROL_IN 2 /* a control request with data from the device */
#define SONYUSB_IOCTL_GET_DESCRIPTOR 3 /* the device descriptor */

/* The number of usbpd devices: /dev/usbpd, /dev/usbpd1 ... /dev/usbpd15. */
#define SONYUSB_MAX_DEVICES 16

/* A control request to the driver. */
typedef struct {
	/* 0x00 */ u_short length; /* of data */
	/* 0x04 */ int request;
	/* 0x08 */ int requesttype;
	/* 0x0C */ int value;
	/* 0x10 */ int index;
	/* 0x14 */ void *data;
	/* 0x18 */ int timeout;
} /* size = 0x1C */ SonyUsbControlRequest;

int SonyUsbOpen(char *device, int *fd);
int SonyUsbClose(int fd);
int SonyUsbEnumerateDevices(void);
int SonyUsbGetDeviceName(int index, int *device);
int SonyUsbControlSend(int fd, u_char request, void *data, u_short length);
int SonyUsbControlRecive(int fd, u_char request, void *data, u_short length);
int SonyUsbDataSend(int fd, u_char *data, int size);
int NwwmGetProductId(int fd, u_short *product_id);

#endif /* SONYUSB_H */
