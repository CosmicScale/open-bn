/*
 * The SAL kernel: it loads secure modules into its own memory, keeps a table of the loaded modules and registered
 * functions, and runs the parameter programs the user side packs (libspp3/spp_sup.c).
 */
#ifndef SAL_H
#define SAL_H

#include <stdarg.h>
#include <sys/types.h>
#include <time.h>

/* A SAL value: the top two bits are the tag; an immediate holds a 16-bit integer, the other tags the address of
 * their object shifted right by 2. */
typedef u_int sal_value_t;

#define SAL_TAG(v) ((v) >> 30)
#define SAL_TAG_IMMEDIATE 0
#define SAL_TAG_INTEGER 1
#define SAL_TAG_STRING 2
#define SAL_TAG_VECTOR 3
#define SAL_OBJECT(v) ((v) << 2)
#define SAL_INTEGER_VALUE(i) (((u_int)(i) >> 2) | 0x40000000)
#define SAL_STRING_VALUE(s) (((u_int)(s) >> 2) | 0x80000000)
#define SAL_VECTOR_VALUE(v) (((u_int)(v) >> 2) | 0xC0000000)

/* Type bytes of the packed parameters, and the operations of a parameter program. */
#define SAL_TYPE_END 0
#define SAL_TYPE_INT8 1     /* one byte, 0..127 */
#define SAL_TYPE_INT16 2    /* two bytes, big-endian */
#define SAL_TYPE_INTEGER 3  /* BER length, then big-endian bytes */
#define SAL_TYPE_ASN 4      /* BER length, then BER encoded data */
#define SAL_TYPE_POINTER 5  /* a sal_pointer_t */
#define SAL_TYPE_LOAD 6     /* loads the module image on the stack */
#define SAL_TYPE_UNLOAD 7   /* unloads the module numbered on the stack */
#define SAL_TYPE_EXEC 8     /* calls the module or function numbered on the stack */
#define SAL_TYPE_EXEC_STR 9 /* runs the module image on the stack without loading it */
#define SAL_TYPE_FUNCTION 10 /* registers a function under a name */

/* The type byte of an object whose data the kernel does not own. */
#define SAL_OBJECT_FOREIGN 0xFF

/* An integer object: the magnitude in 32-bit words, least significant first. */
typedef struct sal_integer {
	/* 0x00 */ u_char type;
	/* 0x01 */ u_char negative;
	/* 0x02 */ u_short count;
	/* 0x04 */ u_int word[1];
} sal_integer_t;

/* A string object; strings of up to 2 bytes are kept in the object itself. */
typedef struct sal_string {
	/* 0x00 */ u_char type;
	/* 0x01 */ u_char immediate;
	/* 0x02 */ u_char buf[2];
	/* 0x04 */ int len;
	/* 0x08 */ u_char *data;
} sal_string_t;

/* A vector object. */
typedef struct sal_vector {
	/* 0x00 */ u_char type;
	/* 0x02 */ u_short count;
	/* 0x04 */ sal_value_t elem[1];
} sal_vector_t;

/* A memory block handed to a secure module, packed unaligned after its type byte. */
typedef struct sal_pointer {
	/* 0x00 */ int size;
	/* 0x04 */ void *addr;
} sal_pointer_t;

/* The header of a module image; the code follows it. */
struct sal_got {
	/* 0x00 */ u_int offset; /* of the GOT in the image */
	/* 0x04 */ u_int size;
	/* 0x08 */ u_int vaddr;  /* load bias of the image after mod_load() */
	/* 0x0C */ u_int unk_0C[3];
	/* 0x18 */ u_int text;   /* link address of the code */
}; /* size = 0x1C */

struct sal_reloc {
	/* 0x00 */ u_int type : 8;
	/* 0x00 */ u_int offset : 24; /* of the word to relocate in the image */
	/* 0x04 */ u_int unk_04;
}; /* size = 0x8 */

struct sal_module {
	/* 0x00 */ u_char unk_00[0x3E];
	/* 0x3E */ char name[14];
	/* 0x4C */ u_int entry; /* offset of the entry point in the image */
	/* 0x50 */ u_char unk_50[8];
	/* 0x58 */ u_int reloc_offset;
	/* 0x5C */ u_int reloc_size;
	/* 0x60 */ struct sal_got got;
	/* 0x7C */ u_char unk_7C[4];
}; /* size = 0x80 */

/* The entry point of a module or registered function: it takes its arguments from the stack and returns the new
 * stack pointer. */
typedef sal_value_t *(*sal_entry_t)(sal_value_t *sp);

typedef void (*sal_error_handler_t)(int code, int arg, void *data);
typedef void (*sal_message_handler_t)(char *fmt, va_list ap, void *data);

/* The services of the kernel, handed to every module it loads. */
struct sal_libent {
	/* 0x00 */ void *(*alloc_heap)(int size);
	/* 0x04 */ void (*release_heap)(void *p);
	/* 0x08 */ void *(*getmem)(int size);
	/* 0x0C */ void (*freemem)(void *p, int size);
	/* 0x10 */ char *(*getprocname)(u_int n);
	/* 0x14 */ int (*getprocnum)(char *name);
	/* 0x18 */ void *(*getprocbase)(u_int n, int *size);
	/* 0x1C */ void *(*alloc_proc)(int size, int native, char *name, int *n);
	/* 0x20 */ sal_value_t *(*load_prog)(sal_value_t *sp);
	/* 0x24 */ sal_value_t *(*unload_prog)(sal_value_t *sp);
	/* 0x28 */ sal_value_t *(*exec_prog)(sal_value_t *sp);
	/* 0x2C */ sal_value_t *(*exec_str)(sal_value_t *sp);
	/* 0x30 */ sal_value_t *(*load_function)(sal_value_t *sp);
	/* 0x34 */ sal_value_t *(*getstackbase)(void);
	/* 0x38 */ void (*sal_error)(int code, int arg);
	/* 0x3C */ void (*sal_message)(char *fmt, ...);
	/* 0x40 */ void (*read_rtc)(int *t);
	/* 0x44 */ void *(*kern_malloc)(u_long size);
	/* 0x48 */ void (*kern_free)(void *addr);
	/* 0x4C */ void *(*kern_realloc)(void *addr, u_long size);
	/* 0x50 */ struct tm *(*localtime)(const time_t *t);
	/* 0x54 */ time_t (*mktime)(struct tm *tm);
	/* 0x58 */ double (*atof)(const char *s);
	/* 0x5C */ int (*unk_5C)();
	/* 0x60 */ struct tm *(*gmtime)(const time_t *t);
	/* 0x64 */ int (*unk_64[4])();
	/* 0x74 */ void (*mod_load)(struct sal_module *mod, int size);
	/* 0x78 */ int (*mod_verify)(struct sal_module *mod, int *result);
	/* 0x7C */ int (*get_sal_global)(void);
	/* 0x80 */ int (*end)();
}; /* size = 0x84 */

extern struct sal_libent libent;

void sal_set_error_handler(sal_error_handler_t handler, void *data);
void sal_set_message_handler(sal_message_handler_t handler, void *data);
void sal_init(void);
u_char *sal_proc(u_char *buf, int len, int *size);

#endif
