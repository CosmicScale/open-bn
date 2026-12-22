/*
 * The Windows types of the nwwm sources, and the USB transport of sonyusb.c as they declare it.
 */
#ifndef NWWMTYPES_H
#define NWWMTYPES_H

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned char BYTE;
typedef unsigned short WORD;
typedef unsigned long DWORD;
typedef int BOOL;
typedef void *HANDLE;

#define FALSE 0
#define TRUE 1

int SonyUsbOpen(char *device, int *fd);
int SonyUsbClose(int fd);
int SonyUsbEnumerateDevices(void);
int SonyUsbGetDeviceName(int index, int *device);
BOOL SonyUsbControlSend(int fd, BYTE request, void *data, WORD length);
BOOL SonyUsbControlRecive(int fd, BYTE request, void *data, WORD length);
BOOL SonyUsbDataSend(int fd, BYTE *data, int size);

#ifdef __cplusplus
}
#endif

#endif /* NWWMTYPES_H */
