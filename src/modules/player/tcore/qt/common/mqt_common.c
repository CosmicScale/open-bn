/*
 * Common helpers of the QT library: big-endian stores into a buffer, atom writers (to a buffer when fd is 0, to the
 * file otherwise), the atom type tables and the debug dumps.
 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../mqt_types.h"
#include "mqt_common.h"

/* Debug messages, compiled out. */
void dmsg(const char *fmt, ...)
{}

/* Compares the three flag bytes of an atom with the low 24 bits of value. */
int mqtCheckFlags(u_char *flags, u_int value)
{
	return flags[2] == (u_char)value && flags[1] == (u_char)(value >> 8) && flags[0] == (u_char)(value >> 16);
}

/* Reverses s in place. */
void mqt_reverse(char *s)
{
	int i, j;
	char c;

	for (i = 0, j = strlen(s) - 1; i < j; i++, j--) {
		c = s[i];
		s[i] = s[j];
		s[j] = c;
	}
}

/* Converts n to decimal in s. */
void mqt_itoa(int n, char *s)
{
	int i, sign;

	if ((sign = n) < 0) {
		n = -n;
	}
	i = 0;
	do {
		s[i++] = n % 10 + '0';
	} while ((n /= 10) > 0);
	if (sign < 0) {
		s[i++] = '-';
	}
	s[i] = '\0';
	mqt_reverse(s);
}

/* Copies path to out, replacing its last character with the 1-based index followed by ';'. */
int mqtSetIndexToPath(char *path, int index, char *out, u_int outSize)
{
	int len;
	int digits;
	u_int n;

	if (index == -1) {
		return 8;
	}
	len = strlen(path);
	if (outSize < len + 1 && outSize != 0) {
		return 8;
	}
	memmove(out, path, len - 1);
	digits = 1;
	for (n = index + 1; n >= 10; n /= 10) {
		digits++;
	}
	if (outSize < len + 1 + digits) {
		return 8;
	}
	mqt_itoa(index + 1, out + len - 1);
	out[len + digits - 1] = ';';
	out[len + digits] = '\0';
	return 1;
}

void mqtSetUInt32ToStr(u_int value, u_char *p)
{
	p[0] = value >> 24;
	p[1] = value >> 16;
	p[2] = value >> 8;
	p[3] = value;
}

void mqtSetUInt64(unsigned long long value, u_char *p)
{
	p[0] = value >> 56;
	p[1] = value >> 48;
	p[2] = value >> 40;
	p[3] = value >> 32;
	p[4] = value >> 24;
	p[5] = value >> 16;
	p[6] = value >> 8;
	p[7] = value;
}

void mqtSetUInt32(u_int value, u_char *p)
{
	p[0] = value >> 24;
	p[1] = value >> 16;
	p[2] = value >> 8;
	p[3] = value;
}

void mqtSetUInt16(u_short value, u_char *p)
{
	p[0] = value >> 8;
	p[1] = value;
}

void mqtSetUInt8(u_char value, u_char *p)
{
	p[0] = value;
}

void mqtSetNBytes(u_char *p, u_char value, u_int n)
{
	u_int i;

	for (i = 0; i < n; i++) {
		p[i] = value;
	}
}

void mqtSetFlags(u_char *p, u_char f0, u_char f1, u_char f2)
{
	p[0] = f0;
	p[1] = f1;
	p[2] = f2;
}

/* A 16.16 fixed-point number. */
void mqtSetFixed(int integer, u_short fraction, u_int *p)
{
	*p = (integer << 16) | fraction;
}

/* A Pascal string of len bytes counting the length byte. */
int mqtSetStr255(u_char *dst, u_int dstSize, const void *src, u_int len)
{
	if (dstSize < len) {
		return 21;
	}
	dst[0] = len - 1;
	memcpy(dst + 1, src, len - 1);
	return 1;
}

int mqtWriteUInt32(int fd, u_char **pp, u_int value)
{
	u_char buf[16];

	if (fd != 0) {
		mqtSetUInt32(value, buf);
		return write(fd, buf, 4);
	}
	mqtSetUInt32(value, *pp);
	*pp += 4;
	return 4;
}

int mqtWriteUInt16(int fd, u_char **pp, u_short value)
{
	u_char buf[16];

	if (fd != 0) {
		mqtSetUInt16(value, buf);
		return write(fd, buf, 2);
	}
	mqtSetUInt16(value, *pp);
	*pp += 2;
	return 2;
}

int mqtWriteUInt8(int fd, u_char **pp, u_char value)
{
	u_char buf[16];

	if (fd != 0) {
		buf[0] = value;
		return write(fd, buf, 1);
	}
	**pp = value;
	*pp += 1;
	return 1;
}

int mqtWriteNBytes(int fd, u_char **pp, const void *src, u_int n)
{
	if (fd != 0) {
		return write(fd, src, n);
	}
	bytencpy(*pp, src, n);
	*pp += n;
	return n;
}

int mqtWriteFixed(int fd, u_char **pp, u_int value)
{
	return mqtWriteUInt32(fd, pp, value);
}

int mqtWriteStr255(int fd, u_char **pp, u_char *s)
{
	if (fd != 0) {
		return mqtWriteNBytes(fd, pp, s, s[0] + 1);
	}
	bytencpy(*pp, s, s[0] + 1);
	*pp += s[0] + 1;
	return s[0] + 1;
}

void bytencpy(u_char *dst, const u_char *src, u_int n)
{
	u_int i;

	for (i = 0; i < n; i++) {
		dst[i] = src[i];
	}
}

int bytencmp(const u_char *a, const u_char *b, u_int n)
{
	u_int i;

	for (i = 0; i < n; i++, a++, b++) {
		if (*a != *b) {
			return *a - *b;
		}
	}
	return 0;
}

void bytendump(const u_char *p, u_int n)
{
	u_int i;

	for (i = 0; i < n; i++) {
		printf("%02x%s", p[i], ((i + 1) % 16) ? " " : "\n");
	}
	printf("(H)\n");
}

void charndump(const u_char *p, u_int n)
{
	u_int i;

	for (i = 0; i < n; i++) {
		printf("%c", p[i]);
	}
	printf("\n");
}

void printStr255(const u_char *s)
{
	u_int len;

	printf("str255(%d)", s[0]);
	for (len = s[0]; len != 0; len--) {
		printf("%c", *++s);
	}
	printf("\n");
}

/* Hex dump then character dump, 16 bytes a line in groups of 8. */
void mqtDumpHex(const u_char *p, int n)
{
	int i;

	for (i = 0; i < n; i++) {
		printf("%02x%s", p[i], ((i + 1) & 0xf) == 0 ? "\n" : ((i + 1) & 7) ? " " : "   ");
	}
	printf("\n-----\n");
	for (i = 0; i < n; i++) {
		if (p[i] >= ' ' && p[i] < 0x7f) {
			printf(" %c%s", p[i], ((i + 1) & 0xf) == 0 ? "\n" : ((i + 1) & 7) ? " " : "   ");
		} else {
			printf(" .%s", ((i + 1) & 0xf) == 0 ? "\n" : ((i + 1) & 7) ? " " : "   ");
		}
	}
	printf("\n");
}

int mqtIsLeafAtom(u_int type)
{
	int ret = 0;

	if (mqtIsTextUserDataType(type) || type == 'mdat' || type == 'mvhd' || type == 'tkhd' || type == 'elst'
	    || type == 'mdhd' || type == 'hdlr' || type == 'vmhd' || type == 'smhd' || type == 'gmin' || type == 'text'
	    || type == 'dref' || type == 'stts' || type == 'stss' || type == 'stsd' || type == 'stsz' || type == 'stsc'
	    || type == 'stco' || type == 'sdp ' || type == 'EXTD' || type == 'cdur' || type == 'styp' || type == 'trgt'
	    || type == 'sgnr' || type == 'dsig' || type == 'tkpt' || type == 'ftyp' || type == 'prfl') {
		ret = 1;
	}
	return ret;
}

int mqtIsContainerAtom(u_int type)
{
	int ret = 0;

	if (type == 'root' || type == 'moov' || type == 'clip' || type == 'udta' || type == 'trak' || type == 'matt'
	    || type == 'edts' || type == 'mdia' || type == 'minf' || type == 'gmhd' || type == 'dinf' || type == 'stbl'
	    || type == 'hnti' || type == 'sign' || type == 'schp' || type == 'sigs' || type == 'mqds') {
		ret = 1;
	}
	return ret;
}

int mqtIsBaseAttrType(u_int type)
{
	int ret = 0;

	if (type == 'mcpy' || type == 'msid' || type == 'mlbd' || type == 'mart' || type == 'malb' || type == 'mtit'
	    || type == 'mcdr' || type == 'mctr' || type == 'murl' || type == 'msex' || type == 'mgnr' || type == 'meck'
	    || type == 'mrip') {
		ret = 1;
	}
	return ret;
}

/*
 * Returns 1 for the text user data types: the copyright sign (0xA9) followed by isr, mak, mal, nam, nak, snm, snk,
 * prf, prk, prl, com, cok, swt, swk, prd, pdk, arg, ark, lab, lal, dir, wrt, phg, cpy, inf or swr.
 */
int mqtIsTextUserDataType(u_int type)
{
	int ret = 0;

	if (type == 0xa9697372 || type == 0xa96d616b || type == 0xa96d616c || type == 0xa96e616d || type == 0xa96e616b
	    || type == 0xa9736e6d || type == 0xa9736e6b || type == 0xa9707266 || type == 0xa970726b
	    || type == 0xa970726c || type == 0xa9636f6d || type == 0xa9636f6b || type == 0xa9737774
	    || type == 0xa973776b || type == 0xa9707264 || type == 0xa970646b || type == 0xa9617267
	    || type == 0xa961726b || type == 0xa96c6162 || type == 0xa96c616c || type == 0xa9646972
	    || type == 0xa9777274 || type == 0xa9706867 || type == 0xa9637079 || type == 0xa9696e66
	    || type == 0xa9737772) {
		ret = 1;
	}
	return ret;
}

/* The four characters of an atom type. */
void mqtAType2Str(u_int type, char *s)
{
	s[0] = type >> 24;
	s[1] = type >> 16;
	s[2] = type >> 8;
	s[3] = type;
}

/* Status of a read that had to return everything; a short read is undone and counts as the end of the file. */
int mqtFullReadErr(int fd, int n)
{
	u_int64_t offset;

	if (n <= 0) {
		return n != 0 ? MQT_RET_FILE_READ_ERR : MQT_RET_EOF;
	}
	offset = lseek(fd, 0, SEEK_CUR);
	lseek(fd, offset - n, SEEK_SET);
	return MQT_RET_EOF;
}

/* Status of a read that may return less than asked for. */
int mqtBestEffortReadErr(int n)
{
	if (n == 0) {
		return MQT_RET_EOF;
	}
	if (n < 0) {
		return MQT_RET_FILE_READ_ERR;
	}
	return MQT_RET_MALFORMED_INPUT;
}
