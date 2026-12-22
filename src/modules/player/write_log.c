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

/* Derives the DES key from the len bytes of src. */
void make_logkey(const unsigned char *src, unsigned int len, unsigned char *key)
{
	unsigned int i;

	for (i = 0; i < len; i++)
		key[i] = src[i] * 13;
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

void write_log(int level, const char *format, ...)
{
	char buf[2048];
	unsigned char key[8];
	unsigned int size, len;
	char *hex;
	int priority;
	va_list ap;
	const char *ident = "T-Core"; /* openlog() keeps the pointer: a literal outlives the call */

	va_start(ap, format);
	switch (level) {
	case 0:
		priority = LOG_EMERG;
		break;
	case 1:
		priority = LOG_ALERT;
		break;
	case 2:
		priority = LOG_CRIT;
		break;
	case 3:
		priority = LOG_ERR;
		break;
	case 4:
		priority = LOG_WARNING;
		break;
	case 5:
		priority = LOG_NOTICE;
		break;
	case 6:
		priority = LOG_INFO;
		break;
	case 7:
	default:
		priority = LOG_DEBUG;
		break;
	}
	vsprintf(buf, format, ap);
	size = strlen(buf);
	/* DES works on 8-byte blocks */
	if (size % 8 != 0)
		len = size + (8 - size % 8);
	else
		len = size;
	make_logkey("amatako!", 8, key);
	tc_enc_des_cbc(key, buf, len);
	hex = malloc(len * 2 + 1);
	if (hex != NULL) {
		hex_enc(buf, len, hex);
		openlog(ident, LOG_PID | LOG_CONS, LOG_USER);
		syslog(priority, "%s", hex);
		free(hex);
	}
	closelog();
}
