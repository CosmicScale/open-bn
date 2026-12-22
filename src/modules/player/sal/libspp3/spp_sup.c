/*
 * Support routines of the SAL parameter protocol: the caller packs the arguments of a secure module call into a
 * byte buffer, and decodes the BER encoded values the module returns.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "spp_sup.h"
#include "../utils/ber.h"

/* BER identifier octet. */
typedef union asn_tag {
	u_char octet;
	struct {
		u_int number : 5;
		u_int constructed : 1;
		u_int cls : 2;
	} id;
} asn_tag_t;

#define ASN_INTEGER 2
#define ASN_SEQUENCE 16
#define ASN_SET 17
#define ASN_UTC_TIME 23
#define ASN_GENERALIZED_TIME 24

/* A constructed SEQUENCE or SET identifier. */
#define ASN_IS_STRUCTURE(t) (((t) & 0x30) == 0x30)

static void parse_vect(u_char **pp);
static int get_vect_size(u_char *p, int len);
static int check_immediate(u_char *p, int len);
static int string_to_immediate(u_char *p, int len, int is_signed);
static sal_value_t get_vect_element(u_char **pp);

/* Allocates size bytes of the SAL kernel's memory through its entry table. */
static inline void *getmem(int size)
{
	return libent.getmem(size);
}

void print_string(char *name, sal_value_t str)
{
	u_char *data;
	int i;

	printf("%s", name);
	data = ((sal_string_t *)SAL_OBJECT(str))->data;
	for (i = 0; i < ((sal_string_t *)SAL_OBJECT(str))->len; i++) {
		if (i % 8 == 0) {
			printf("\n\t\t");
		}
		if (i >= 24) {
			printf("...");
			break;
		}
		printf("\\x%02x", data[i]);
	}
	printf("\n");
}

/* Returns the whole file at path in a malloc'ed buffer and its size in *size; exits on error. */
u_char *read_contents(char *path, int *size)
{
	FILE *fp;
	u_char *buf;
	int len;

	fp = fopen(path, "r");
	if (fp == NULL) {
		perror(path);
		exit(-1);
	}
	fseek(fp, 0, SEEK_END);
	len = ftell(fp);
	fseek(fp, 0, SEEK_SET);
	buf = malloc(len);
	if (buf == NULL) {
		fprintf(stderr, "Insuffcient memory in main().\n");
		fclose(fp);
		exit(-1);
	}
	fread(buf, 1, len, fp);
	fclose(fp);
	*size = len;
	return buf;
}

/* Packs n with the smallest integer type that holds it; returns the end of the packed value. */
u_char *pack_integer(int n, u_char *p)
{
	if (n >= 0 && n < 0x80) {
		*p++ = SAL_TYPE_INT8;
		*p++ = n & 0x7F;
	} else if ((n >= 0x80 && n < 0x8000) || (n >= -0x8000 && n < 0)) {
		*p++ = SAL_TYPE_INT16;
		*p++ = n >> 8;
		*p++ = n;
	} else {
		*p++ = SAL_TYPE_INTEGER;
		*p++ = 4;
		*p++ = n >> 24;
		*p++ = n >> 16;
		*p++ = n >> 8;
		*p++ = n;
	}
	return p;
}

u_char *pack_pointer(void *addr, int size, u_char *p)
{
	sal_pointer_t ptr;

	ptr.size = size;
	ptr.addr = addr;
	*p = SAL_TYPE_POINTER;
	memcpy(p + 1, &ptr, sizeof(ptr));
	return p + 1 + sizeof(ptr);
}

/* Returns a malloc'ed copy of the bytes of a string value, NULL if str is not a string. */
u_char *new_string(sal_value_t str)
{
	sal_string_t *s;
	u_char *buf;

	if (SAL_TAG(str) != SAL_TAG_STRING) {
		return NULL;
	}
	s = (sal_string_t *)SAL_OBJECT(str);
	buf = malloc(s->len);
	memcpy(buf, s->data, s->len);
	return buf;
}

sal_string_t *new_sal_string(sal_value_t str)
{
	sal_string_t *s;

	if (SAL_TAG(str) == SAL_TAG_STRING) {
		s = malloc(sizeof(sal_string_t));
		if (s != NULL) {
			return set_sal_string(s, str);
		}
	}
	return NULL;
}

/* Copies the bytes of a string value into s; returns s, or NULL if str is not a string or memory is exhausted. */
sal_string_t *set_sal_string(sal_string_t *s, sal_value_t str)
{
	sal_string_t *src;
	u_char *buf;

	if (SAL_TAG(str) == SAL_TAG_STRING) {
		src = (sal_string_t *)SAL_OBJECT(str);
		s->len = src->len;
		buf = malloc(s->len);
		if (buf != NULL) {
			memcpy(buf, src->data, s->len);
			s->data = buf;
			return s;
		}
		s->data = NULL;
	}
	return NULL;
}

void clear_sal_string(sal_string_t *s)
{
	free(s->data);
	s->len = 0;
}

void delete_sal_string(sal_string_t *s)
{
	clear_sal_string(s);
	free(s);
}

int sal_decode_int(u_char *p, int size)
{
	int type;

	type = *p++;
	switch (type) {
	case SAL_TYPE_INT8:
		return *p;
	case SAL_TYPE_INT16:
		return (p[0] << 8) | p[1];
	case SAL_TYPE_INTEGER:
		return sal_decode_arbit_int_to_long(p);
	default:
		fprintf(stderr, "sal_decode_int: Invalid datatype 0x%02x\n", type);
		exit(1);
	}
}

long sal_decode_arbit_int_to_long(u_char *p)
{
	int len;
	long val;
	int i;

	if (*p != SAL_TYPE_INTEGER) {
		fprintf(stderr, "sal_decode_int_to_long: Invalid datatype 0x%02x\n", *p);
		exit(1);
	}
	p++;
	len = get_ber_length(&p);
	if (len < 0) {
		fprintf(stderr, "sal_decode_arbit_int_to_long: malformed input\n");
		exit(1);
	}
	val = 0;
	for (i = 0; i < len; i++) {
		val = (val << 8) + *p++;
	}
	return val;
}

/* Returns a malloc'ed, NUL terminated copy of a packed string and its length in *len. */
char *sal_decode_string(u_char *p, int size, int *len)
{
	char *buf;
	int n;

	if (*p != SAL_TYPE_ASN) {
		fprintf(stderr, "sal_decode_int_to_long: Invalid datatype 0x%02x\n", *p);
		exit(1);
	}
	p++;
	n = get_ber_length(&p);
	buf = malloc(n + 1);
	if (buf == NULL) {
		fprintf(stderr, "sal_decode_int_to_long: memory exausted\n");
		exit(1);
	}
	memcpy(buf, p, n);
	buf[n] = '\0';
	*len = n;
	return buf;
}

/* Decodes a packed SEQUENCE or SET into a malloc'ed array of values; returns it and its size in *count. */
sal_value_t *sal_decode_vector(u_char *p, int size, int *count)
{
	asn_tag_t tag;
	int n = 0;
	sal_value_t *vec = NULL;
	int i;

	if (*p++ != SAL_TYPE_ASN) {
		fprintf(stderr, "TYPE MISMATCH in print_asn_element...\n");
		return NULL;
	}
	if (get_ber_length(&p) < 0) {
		fprintf(stderr, "decode_vector: NOT ASN encode...\n");
		exit(1);
	}
	tag.octet = *p++;
	if (tag.id.constructed == 1) {
		if (tag.id.number != ASN_SEQUENCE && tag.id.number != ASN_SET) {
			fprintf(stderr, "ERR_MALFORMED_INPUT in print_asn_element...\n");
		}
		n = get_vect_size(p, get_ber_length(&p));
		vec = malloc(n * sizeof(sal_value_t));
		for (i = 0; i < n; i++) {
			vec[i] = get_vect_element(&p);
		}
	} else {
		fprintf(stderr, "Not implemented in decode_vector ...\n");
	}
	*count = n;
	return vec;
}

/* Skips the elements of an indefinite length structure up to its end-of-contents octets. */
static void parse_vect(u_char **pp)
{
	u_char *p = *pp;
	int len;
	int tag;

	while (p[0] != 0 || p[1] != 0) {
		tag = *p++;
		if (!ASN_IS_STRUCTURE(tag)) {
			len = get_ber_length(&p);
			if (len < 0) {
				fprintf(stderr, "ERR_MALFORMED_INPUT in parse_vect...\n");
			}
			p += len;
		} else {
			len = get_ber_length(&p);
			if (len < 0) {
				parse_vect(&p);
			} else {
				p += len;
			}
		}
	}
	p += 2;
	*pp = p;
}

/* Returns the number of elements of the structure contents at start; len < 0 for the indefinite form. */
static int get_vect_size(u_char *start, int size)
{
	int n = 0;
	u_char *p = start;
	int len;
	int tag;

	if (size < 0) {
		while (p[0] != 0 || p[1] != 0) {
			if (!ASN_IS_STRUCTURE(*p++)) {
				len = get_ber_length(&p);
				if (len < 0) {
					fprintf(stderr, "ERR_MALFORMED_INPUT in get_vect_size...\n");
				}
				p += len;
			} else {
				len = get_ber_length(&p);
				if (len < 0) {
					parse_vect(&p);
				} else {
					p += len;
				}
			}
			n++;
		}
		p += 2;
	} else {
		while (p - start < size) {
			tag = *p++;
			if (!ASN_IS_STRUCTURE(tag)) {
				len = get_ber_length(&p);
				if (len < 0) {
					fprintf(stderr, "ERR_MALFORMED_INPUT in get_vect_size...\n");
				}
				p += len;
			} else {
				len = get_ber_length(&p);
				if (len < 0) {
					while (p[0] != 0 || p[1] != 0) {
						p++;
					}
					p += 2;
				} else {
					p += len;
				}
			}
			n++;
		}
	}
	return n;
}

/* Returns non-zero if the INTEGER contents fit in an immediate value of 16 bits. */
static int check_immediate(u_char *p, int len)
{
	int ret = 0;
	int neg = *p & 0x80;

	if (len < 3) {
		ret = 1;
	} else {
		while (*p == 0 && len > 0) {
			p++;
			len--;
		}
		if (len < 3) {
			if (neg) {
				ret = 1;
			} else if (!(*p & 0x80)) {
				ret = 1;
			}
		}
	}
	return ret;
}

static int string_to_immediate(u_char *p, int len, int is_signed)
{
	int val = 0;
	int neg = 0;
	u_char zero = 0;

	if (is_signed) {
		neg = *p >> 7;
	}
	while (*p == 0 && len > 0) {
		p++;
		len--;
	}
	if (len == 0) {
		len = 1;
		p = &zero;
	}
	switch (len) {
	case 1:
		if (neg) {
			val = *p | 0xFF00;
		} else {
			val = *p;
		}
		break;
	case 2:
		val = (p[0] << 8) | p[1];
		break;
	}
	return val;
}

/* Decodes the element at *pp into a value, allocating its object, and advances *pp past it. */
static sal_value_t get_vect_element(u_char **pp)
{
	u_char *p = *pp;
	asn_tag_t tag;
	int len;
	sal_value_t val = 0;
	sal_vector_t *vec;
	sal_string_t *s;
	int n;
	int i;
	int indefinite;
	u_char *data;

	tag.octet = *p++;
	switch (tag.id.number) {
	case ASN_INTEGER:
		len = get_ber_length(&p);
		if (len < 0) {
			fprintf(stderr, "ERR_MALFORMED_INPUT in get_vect_element...\n");
		}
		if (check_immediate(p, len)) {
			val = string_to_immediate(p, len, 1);
		} else {
			fprintf(stderr, "Not Implemented in get_vect_element...\n");
		}
		p += len;
		break;
	case ASN_SEQUENCE:
	case ASN_SET:
		len = get_ber_length(&p);
		n = get_vect_size(p, len);
		vec = getmem(n * sizeof(sal_value_t) + 4);
		vec->type = 0;
		vec->count = n;
		memset(vec->elem, 0, n * sizeof(sal_value_t));
		if (len < 0) {
			indefinite = 1;
		} else {
			indefinite = 0;
		}
		for (i = 0; i < n; i++) {
			vec->elem[i] = get_vect_element(&p);
		}
		if (indefinite) {
			p += 2;
		}
		val = SAL_VECTOR_VALUE(vec);
		break;
	case ASN_UTC_TIME:
	case ASN_GENERALIZED_TIME:
		fprintf(stderr, "Not Implemented in get_vect_element...\n");
		break;
	default:
		len = get_ber_length(&p);
		if (len < 0) {
			fprintf(stderr, "ERR_MALFORMED_INPUT in get_vect_element...\n");
		}
		s = getmem(sizeof(sal_string_t));
		s->type = 0;
		s->len = len;
		s->immediate = len < 3;
		if (s->immediate) {
			data = s->buf;
		} else {
			data = getmem(len);
		}
		s->data = data;
		memcpy(data, p, len);
		val = SAL_STRING_VALUE(s);
		p += len;
		break;
	}
	*pp = p;
	return val;
}

/* Decodes a packed SEQUENCE or SET into elem; returns the number of elements. */
int decode_asn_element(u_char *p, sal_value_t *elem)
{
	asn_tag_t tag;
	int n = 0;
	int i;

	if (*p++ != SAL_TYPE_ASN) {
		fprintf(stderr, "TYPE MISMATCH in print_asn_element...\n");
		return 0;
	}
	if (get_ber_length(&p) < 0) {
		fprintf(stderr, "NOT ASN encode...\n");
		return 0;
	}
	tag.octet = *p++;
	if (tag.id.constructed == 1) {
		if (tag.id.number != ASN_SEQUENCE && tag.id.number != ASN_SET) {
			fprintf(stderr, "ERR_MALFORMED_INPUT in print_asn_element...\n");
		}
		n = get_vect_size(p, get_ber_length(&p));
		for (i = 0; i < n; i++) {
			elem[i] = get_vect_element(&p);
		}
	} else {
		fprintf(stderr, "Not implemented in print_asn_element...\n");
	}
	return n;
}

/* Calls entry of the secure module at code with the parameters packed in buf (len bytes so far); returns its
 * result, whose size goes to *size. */
u_char *exec_bc(int entry, void *code, int code_size, u_char *buf, int len, int *size)
{
	u_char *p = buf + len;
	sal_pointer_t ptr;

	ptr.size = code_size;
	ptr.addr = code;
	*p++ = SAL_TYPE_POINTER;
	memcpy(p, &ptr, sizeof(ptr));
	p += sizeof(ptr);
	*p++ = SAL_TYPE_INT8;
	*p++ = entry;
	*p++ = SAL_TYPE_EXEC;
	return sal_proc(buf, p - buf, size);
}
