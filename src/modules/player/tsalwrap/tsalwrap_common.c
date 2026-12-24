/*
 * Common part of the SAL wrappers: the SAL setup, its error and message handlers, and the readers of the results
 * a SAL program returns.
 */
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>

#include "modules/player/sal/sal/sal.h"
#include "modules/player/tcore/tsalwrap.h"
#include "modules/player/tsalwrap/tsalwrap_common.h"

/* ASN.1 tags of the results. */
#define ASN_INTEGER 0x02
#define ASN_OCTET_STRING 0x04
#define ASN_SEQUENCE 0x30

int salerrno;
int dnk_procnum;
jmp_buf error_env;
u_char *err4cc_data = NULL;
int err4cc_size = 0;
sal_message_handler_t tsal_message_handler = NULL;

static void error_handler(int kind, int ext, void *data);
static void message_handler(char *fmt, va_list ap, void *data);

/* Reads the BER length at p into *len; returns the address after it. */
static inline u_char *get_asn_length(u_char *p, int *len)
{
	int n, i;

	if ((*p & 0x80) == 0) {
		*len = *p;
		return p + 1;
	}
	n = *p++ & 0x7f;
	*len = *p++;
	for (i = 1; i < n; i++) {
		*len = (*len << 8) + *p++;
	}
	return p;
}

/* Reads the INTEGER or OCTET STRING at p into ret; returns the address after it, NULL for another type. */
static inline u_char *get_asn_element(u_char *p, ret_asn_t *ret)
{
	ret->tag = *p;
	if (*p == ASN_INTEGER || *p == ASN_OCTET_STRING) {
		p = get_asn_length(p + 1, &ret->len);
	} else {
		return NULL;
	}
	ret->data = p;
	return p + ret->len;
}

/* Returns the big-endian value of the contents of ret. */
static inline int get_asn_integer(ret_asn_t *ret)
{
	int value;
	int i;

	value = ret->data[0];
	for (i = 1; i < ret->len; i++) {
		value = (value << 8) | ret->data[i];
	}
	return value;
}

/*
 * Splits the result of a SAL program, an ASN.1 string holding a sequence of indefinite length, into its first n
 * elements. Returns the address after them, NULL if the result is malformed.
 */
u_char *read_ret_asn(u_char *p, ret_asn_t *ret, int n)
{
	u_char *q;
	int len;
	int i;

	if (*p++ != SAL_TYPE_ASN) {
		return NULL;
	}
	p = get_asn_length(p, &len);
	if (*p++ != ASN_SEQUENCE || *p++ != 0x80) {
		return NULL;
	}
	q = p;
	for (i = 0; i < n; i++) {
		if ((q = get_asn_element(q, &ret[i])) == NULL) {
			return NULL;
		}
	}
	return q;
}

/*
 * Like read_ret_asn(), for a result whose first element is a status. If the status is not 1 it goes to *err and
 * TC_ERR_SAL is returned; for status 221 ret[0] gets the element after it.
 */
tsalwrap_ret_code_t read_ret_asn_ex(u_char *p, ret_asn_t *ret, int n, int *err)
{
	u_char *q;
	int len;
	int status;
	int i;

	if (*p++ != SAL_TYPE_ASN) {
		return TC_ERR_SAL_INVALID_RETURN;
	}
	p = get_asn_length(p, &len);
	if (*p++ != ASN_SEQUENCE || *p++ != 0x80) {
		return TC_ERR_SAL_INVALID_RETURN;
	}
	if ((p = get_asn_element(p, ret)) == NULL) {
		return TC_ERR_SAL_INVALID_RETURN;
	}
	status = get_asn_integer(ret);
	if (status != 1) {
		*err = status;
		if (status != TUSAGE_MISMATCH_COND) {
			return TC_ERR_SAL;
		}
		q = p;
		ret->tag = *q;
		if (*q != ASN_INTEGER && *q != ASN_OCTET_STRING) {
			return TC_ERR_SAL;
		}
		q = get_asn_length(q + 1, &ret->len);
		ret->data = q;
		return TC_ERR_SAL;
	}
	for (i = 0; i < n; i++) {
		if ((p = get_asn_element(p, &ret[i])) == NULL) {
			return TC_ERR_SAL_INVALID_RETURN;
		}
	}
	return TC_SUCCESS;
}

/* The error handler of the SAL: maps the error to a tsalwrap_ret_code_t and returns it from the setjmp() of the
 * wrapper that ran the program. */
static void error_handler(int kind, int ext, void *data)
{
	tsalwrap_ret_code_t ret;

	tsal_message("sample_error_handler: kind = %d, ext = %d\n", kind, ext);
	switch (kind) {
	case 1:
		tsal_message("    ERR_MALFORMED_INPUT\n");
		ret = TC_ERR_SAL_MALFORMED_INPUT;
		break;
	case 2:
		if (ext == 1) {
			ret = TC_ERR_SAL_DETECT_DEBUGGER;
			tsal_message("    ERR_SAL_DETECT_DEBUGGER\n");
		} else {
			tsal_message("    ERR_NOMEM\n");
			ret = TC_ERR_SAL_NOMEM;
		}
		break;
	case 3:
		tsal_message("    ERR_SAL_NOPROC\n");
		ret = TC_ERR_SAL_NOPROC;
		break;
	case 4:
		tsal_message("    ERR_SAL_UNSUPPORTED\n");
		ret = TC_ERR_SAL_UNSUPPORTED;
		break;
	case 5:
		tsal_message("    ERR_SAL_MODFORMAT\n");
		ret = TC_ERR_SAL_MODFORMAT;
		break;
	case 6:
		tsal_message("    ERR_SAL_STRING\n");
		ret = TC_ERR_SAL_STRING;
		break;
	case 7:
		tsal_message("    ERR_SAL_VECTOR\n");
		ret = TC_ERR_SAL_VECTOR;
		break;
	case 8:
		tsal_message("    ERR_SAL_TYPE\n");
		ret = TC_ERR_SAL_TYPE;
		break;
	case 9:
		tsal_message("    ERR_SAL_DATASTACK\n");
		ret = TC_ERR_SAL_DATASTACK;
		break;
	case 11:
		tsal_message("    ERR_SAL_STACK\n");
		ret = TC_ERR_SAL_STACK;
		break;
	case 12:
		tsal_message("    ERR_SAL_VERSION\n");
		ret = TC_ERR_SAL_VERSION;
		break;
	case 13:
		ret = TC_ERR_SAL_NOAPP;
		break;
	case 14:
		ret = TC_ERR_SAL_CERT;
		break;
	case 15:
		ret = TC_ERR_SAL_EXTRINSICS;
		break;
	case 16:
		switch (ext) {
		case 9001:
			ret = TC_ERR_AT3_ENC_INIT_INVALID_PARAM;
			break;
		case 9002:
			ret = TC_ERR_AT3_ENC_INIT_ENCODING;
			break;
		case 9003:
			ret = TC_ERR_AT3_DEC_INIT_INVALID_PARAM;
			break;
		case 9004:
			ret = TC_ERR_AT3_DEC_INIT_DECODING;
			break;
		case 9005:
			ret = TC_ERR_AT3_ENCODE;
			break;
		case 9006:
			ret = TC_ERR_AT3_DECODE;
			break;
		case 9050:
			ret = TC_ERR_AT3_MALLOC_FAILED;
			break;
		case 9047:
			ret = TC_ERR_AT3_NO_MORE_HANDLE;
			break;
		case 9048:
			ret = TC_ERR_AT3_INVALID_HANDLE;
			break;
		case 9049:
			ret = TC_ERR_AT3_INVALID_DEFAULT_HANDLE;
			break;
		default:
			ret = TC_ERR_UNSUPPORTED;
			break;
		}
		break;
	default:
		ret = TC_ERR_UNSUPPORTED;
		tsal_message("    ERR_SAL_UNSUPPORTED\n");
		break;
	}
	longjmp(error_env, ret);
}

/* Prints a message of the wrappers or the SAL through tsal_message_handler, or to stderr if there is none. */
void tsal_message(char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	if (tsal_message_handler != NULL) {
		tsal_message_handler(fmt, ap, NULL);
	} else {
		vfprintf(stderr, fmt, ap);
	}
	va_end(ap);
}

int read_ret_integer(ret_asn_t *ret)
{
	int value;
	int i;

	value = ret->data[0];
	for (i = 1; i < ret->len; i++) {
		value = (value << 8) | ret->data[i];
	}
	return value;
}

/* Splits the ASN.1 sequence of indefinite length at p into its first n elements. Returns the address after them,
 * NULL if the sequence is malformed. */
u_char *read_asn_sequence(u_char *p, ret_asn_t *ret, int n)
{
	int i;

	if (*p++ != ASN_SEQUENCE || *p++ != 0x80) {
		return NULL;
	}
	for (i = 0; i < n; i++) {
		if ((p = get_asn_element(p, ret + i)) == NULL) {
			return NULL;
		}
	}
	return p;
}

/* Starts the SAL with its handlers and runs the OCM, which loads the DRM programs. */
tsalwrap_ret_code_t tsal_init(u_char *ocm, size_t ocm_size)
{
	int size;

	sal_init();
	sal_set_error_handler(error_handler, NULL);
	sal_set_message_handler(message_handler, NULL);
	tsal_message_handler = message_handler;
	if (ocm == NULL || ocm_size == 0) {
		return TC_ERR_SAL_NOAPP;
	}
	sal_proc(ocm, ocm_size, &size);
	dnk_procnum = 0;
	return TC_SUCCESS;
}

tsalwrap_ret_code_t tsal_fin(void)
{
	return TC_SUCCESS;
}

/* Discards the messages of the SAL. */
static void message_handler(char *fmt, va_list ap, void *data)
{}
