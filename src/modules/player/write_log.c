/*
 * The encrypted log of the OpenMG core: each message is DES-encrypted with a key derived from a fixed string,
 * hex-encoded and sent to syslog.
 */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>

#include "write_log.h"

#define DES_BLOCK 8 /* bytes, of a block and of the key */
#define KEY_FACTOR 13

/* Derives the DES key from the len bytes of src. */
void make_logkey(const unsigned char *src, unsigned int len, unsigned char *key)
{
	unsigned int i;

	for (i = 0; i < len; i++)
		key[i] = src[i] * KEY_FACTOR;
}

static char to_char(int nibble)
{
	if (nibble < 10)
		return nibble + '0';
	return nibble + 'a' - 10;
}

/* Writes the len bytes of src to dst as lowercase hex digits, followed by a terminating null. */
void hex_enc(const unsigned char *src, unsigned int len, char *dst)
{
	unsigned int i;

	for (i = 0; i < len; i++) {
		dst[i * 2] = to_char(src[i] >> 4);
		dst[i * 2 + 1] = to_char(src[i] & 0xf);
	}
	dst[i * 2] = '\0';
}

void write_log(tc_log_priority_t level, const char *format, ...)
{
	char buf[2048];
	unsigned char key[DES_BLOCK];
	unsigned int len;
	char *hex;
	va_list ap;
	const char *ident = "T-Core"; /* openlog() keeps the pointer: a literal outlives the call */

	va_start(ap, format);
	vsprintf(buf, format, ap);
	len = (strlen(buf) + DES_BLOCK - 1) / DES_BLOCK * DES_BLOCK;
	make_logkey("amatako!", sizeof(key), key);
	tc_enc_des_cbc(key, buf, len);
	hex = malloc(len * 2 + 1);
	if (hex != NULL) {
		hex_enc(buf, len, hex);
		openlog(ident, LOG_PID | LOG_CONS, LOG_USER);
		syslog(level <= LOG_DEBUG ? level : LOG_DEBUG, "%s", hex);
		free(hex);
	}
	closelog();
}
