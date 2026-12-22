/*
 * Common helpers of the QT library: big-endian loads and stores, atom writers, atom type tables and debug dumps.
 */
#ifndef MQT_COMMON_H
#define MQT_COMMON_H

#include <sys/types.h>

/* The big-endian 32-bit value at p. */
#define MQT_GET_UINT32(p) (((p)[0] << 24) | ((p)[1] << 16) | ((p)[2] << 8) | (p)[3])

/* The big-endian 16-bit value at p. */
#define MQT_GET_UINT16(p) (((p)[0] << 8) | (p)[1])

/* Prints a FourCC as its four characters. */
#define MQT_PRINT_TYPE(t) \
	printf("%c%c%c%c", ((t) & 0xff000000) >> 24, ((t) & 0xff0000) >> 16, ((t) & 0xff00) >> 8, (t) & 0xff)

/* n rounded up to a multiple of 4. */
#define MQT_ALIGN4(n) ((n) % 4 ? (n) + (4 - (n) % 4) : (n))

void dmsg(const char *fmt, ...);
int mqtCheckFlags(u_char *flags, u_int value);
void mqt_reverse(char *s);
void mqt_itoa(int n, char *s);
int mqtSetIndexToPath(char *path, int index, char *out, u_int outSize);
void mqtSetUInt32ToStr(u_int value, u_char *p);
void mqtSetUInt64(unsigned long long value, u_char *p);
void mqtSetUInt32(u_int value, u_char *p);
void mqtSetUInt16(u_short value, u_char *p);
void mqtSetUInt8(u_char value, u_char *p);
void mqtSetNBytes(u_char *p, u_char value, u_int n);
void mqtSetFlags(u_char *p, u_char f0, u_char f1, u_char f2);
void mqtSetFixed(int integer, u_short fraction, u_int *p);
int mqtSetStr255(u_char *dst, u_int dstSize, const void *src, u_int len);
int mqtWriteUInt32(int fd, u_char **pp, u_int value);
int mqtWriteUInt16(int fd, u_char **pp, u_short value);
int mqtWriteUInt8(int fd, u_char **pp, u_char value);
int mqtWriteNBytes(int fd, u_char **pp, const void *src, u_int n);
int mqtWriteFixed(int fd, u_char **pp, u_int value);
int mqtWriteStr255(int fd, u_char **pp, u_char *s);
void bytencpy(u_char *dst, const u_char *src, u_int n);
int bytencmp(const u_char *a, const u_char *b, u_int n);
void bytendump(const u_char *p, u_int n);
void charndump(const u_char *p, u_int n);
void printStr255(const u_char *s);
void mqtDumpHex(const u_char *p, int n);
int mqtIsLeafAtom(u_int type);
int mqtIsContainerAtom(u_int type);
int mqtIsBaseAttrType(u_int type);
int mqtIsTextUserDataType(u_int type);
void mqtAType2Str(u_int type, char *s);
int mqtFullReadErr(int fd, int n);
int mqtBestEffortReadErr(int n);

#endif
