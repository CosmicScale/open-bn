/*
 * What the SAL wrappers share through tsalwrap_common.c: the error recovery of a running SAL program, its messages
 * and the reading of its ASN.1 results.
 */
#ifndef TSALWRAP_COMMON_H
#define TSALWRAP_COMMON_H

#include <setjmp.h>
#include <stdarg.h>
#include <sys/types.h>

#include "modules/player/tcore/tsalwrap.h"

/* One element of the result of a SAL program, as read_ret_asn() splits it. */
typedef struct {
	/* 0x00 */ int tag;
	/* 0x04 */ int len;
	/* 0x08 */ u_char *data;
} /* size = 0xC */ ret_asn_t;

extern jmp_buf error_env;
extern void (*tsal_message_handler)(char *fmt, va_list ap, void *data);

u_char *read_ret_asn(u_char *p, ret_asn_t *ret, int n);
tsalwrap_ret_code_t read_ret_asn_ex(u_char *p, ret_asn_t *ret, int n, int *err);
int read_ret_integer(ret_asn_t *ret);
u_char *read_asn_sequence(u_char *p, ret_asn_t *ret, int n);

#endif /* TSALWRAP_COMMON_H */
