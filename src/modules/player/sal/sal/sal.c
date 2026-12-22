/*
 * The SAL kernel: its memory, the table of loaded modules and the interpreter of the parameter programs.
 * The heap grows up from the start of sal_mem, the modules are stacked down from its end, under the kernel globals.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

#include "kern_malloc.h"
#include "sal.h"

static inline int get_ber_length(u_char **pp);
static inline int set_ber_length(u_char *p, u_int len);

#include "../utils/_ber.c"

#define SAL_MEM_SIZE 0x300000
#define NPROC 128
#define STACK_SIZE 288 /* values */

#define PROC_USED 1
#define PROC_NATIVE 2 /* not a module image: nothing to relocate */

/* A GOT slot that holds this is left as it is. */
#define GOT_ABSOLUTE 0x80000000

#define RELOC_GOT 2
#define RELOC_NONE 52

/* One loaded module or registered function. */
struct proc {
	/* 0x00 */ int flags;
	/* 0x04 */ u_int base;
	/* 0x08 */ int size;
	/* 0x0C */ sal_entry_t entry; /* -1 if none */
	/* 0x10 */ char name[8];
}; /* size = 0x18 */

/* The kernel globals, kept at the end of sal_mem. */
struct sal_global {
	/* 0x000 */ struct proc proc[NPROC];
	/* 0xC00 */ u_int heap;  /* first free byte of the heap */
	/* 0xC04 */ u_int top;   /* lowest module base: the heap ends here */
	/* 0xC08 */ u_int frag;  /* end of the highest module unloaded since the last defragment(), or 0 */
	/* 0xC0C */ int unk_C0C; /* unused, but part of the layout */
	/* 0xC10 */ sal_error_handler_t err_handler;
	/* 0xC14 */ void *err_data;
	/* 0xC18 */ sal_message_handler_t msg_handler;
	/* 0xC1C */ void *msg_data;
	/* 0xC20 */ sal_value_t *stackbase;
	/* 0xC24 */ int counter;
}; /* size = 0xC28 */

static char sal_mem[SAL_MEM_SIZE];

#define SALG ((struct sal_global *)(((u_int)sal_mem + SAL_MEM_SIZE - sizeof(struct sal_global)) >> 3 << 3))

#define HEAP_START (((u_int)sal_mem + 7) >> 3 << 3)

/* Returns the bit of objectref of the 8-byte block at p: set while getmem() has it out. */
static inline int objref(void *p)
{
	u_int i = ((caddr_t)p - kmembase) >> 3;

	return (objectref[i >> 3] >> (i & 7)) & 1;
}

static inline void toggle_objref(void *p)
{
	u_int i = ((caddr_t)p - kmembase) >> 3;

	objectref[i >> 3] ^= 1 << (i & 7);
}

static void sal_message(char *fmt, ...)
{
	struct sal_global *g = SALG;
	va_list ap;

	va_start(ap, fmt);
	if (g->msg_handler != (sal_message_handler_t)-1) {
		g->msg_handler(fmt, ap, g->msg_data);
	} else {
		vfprintf(stderr, fmt, ap);
	}
	va_end(ap);
}

/* Reports error code to the error handler; for an out of memory error arg tells whether the heap ran into the
 * modules. */
static void sal_error(int code, int arg)
{
	struct sal_global *g = SALG;

	if (code == 2 && arg == 0) {
		arg = g->top < g->heap;
	}
	if (g->err_handler != (sal_error_handler_t)-1) {
		g->err_handler(code, arg, g->err_data);
	}
}

static void *alloc_heap(int size)
{
	struct sal_global *g = SALG;
	u_int p;

	p = (g->heap + 7) >> 3 << 3;
	if (g->top < p + size) {
		sal_error(2, 0);
	}
	g->heap = p + size;
	return (void *)p;
}

static void release_heap(void *p)
{
	struct sal_global *g = SALG;

	g->heap = (u_int)p;
}

/* Allocates a block of the allocator and marks it in objectref. */
static inline void *getmem(int size)
{
	void *p;

	p = kern_malloc(size);
	if (objref(p)) {
		sal_message("GETMEM ERROR: Used memory is allocated !\n"
		            "addr = 0x%08x, size = %d, kmembase = 0x%08x, kmemfree = 0x%08x\n",
		    p, size, kmembase, kmemfree);
		sal_error(2, 0);
	}
	toggle_objref(p);
	return p;
}

/* Frees a block that getmem() returned. */
static inline void freemem(void *p, int size)
{
	if (!objref(p)) {
		sal_message("FREEMEM ERROR: Unused memory is freed !\n"
		            "addr = 0x%08x, size = %d, kmembase = 0x%08x, kmemfree = 0x%08x\n",
		    p, size, kmembase, kmemfree);
		sal_error(2, 0);
	}
	if ((u_int)p & 7) {
		sal_message("FREEMEM ERROR: Unallocated address is freed !\n"
		            "addr = 0x%08x, size = %d, kmembase = 0x%08x, kmemfree = 0x%08x\n",
		    p, size, kmembase, kmemfree);
		sal_error(2, 0);
	}
	toggle_objref(p);
	kern_free(p);
}

static inline u_char *mod_text(struct sal_module *mod)
{
	return (u_char *)(mod + 1);
}

/* Relocates the GOT and the relocations of the module image at mod for its current address. */
static void mod_load(struct sal_module *mod, int size)
{
	struct sal_got *got = &mod->got;
	struct sal_reloc *rel;
	u_int *slot;
	int i;

	slot = (u_int *)(got->offset + (u_int)mod);
	for (i = 0; i < got->size / sizeof(u_int); i++, slot++) {
		if (*slot == 0) {
			*slot = (u_int)&libent;
		} else if (*slot != GOT_ABSOLUTE) {
			*slot = *slot - got->vaddr - got->text + (u_int)mod_text(mod);
		}
	}
	rel = (struct sal_reloc *)((u_char *)mod + mod->reloc_offset);
	i = mod->reloc_size / sizeof(struct sal_reloc);
	while (--i >= 0) {
		slot = (u_int *)(rel->offset + (u_int)mod);
		switch (rel->type) {
		case RELOC_GOT:
			if (*slot == 0) {
				*slot = (u_int)&libent;
			} else if (*slot != GOT_ABSOLUTE) {
				*slot = *slot - got->vaddr - got->text + (u_int)mod_text(mod);
			}
			break;
		case RELOC_NONE:
			break;
		default:
			sal_message("[%d] module<%s> has unknown reloc.type(%d)\n", i, mod->name, rel->type);
			sal_error(5, 0);
			break;
		}
		rel++;
	}
	got->vaddr = (u_int)(mod + 1) - got->text;
}

static sal_entry_t mod_entry(struct sal_module *mod)
{
	return (sal_entry_t)((u_char *)mod + mod->entry);
}

/* Enters a module or function in the first free slot; returns its number, or -1 if the table is full. */
static int newproc(u_int base, int size, sal_entry_t entry, int native, char *name)
{
	struct sal_global *g = SALG;
	struct proc *p = (struct proc *)-1;
	int i;

	for (i = 0; i < NPROC; i++) {
		if (!(g->proc[i].flags & PROC_USED)) {
			p = &g->proc[i];
			break;
		}
	}
	if (p == (struct proc *)-1) {
		return -1;
	}
	p->flags = native ? PROC_USED | PROC_NATIVE : PROC_USED;
	p->base = base;
	p->size = size;
	p->entry = entry;
	strncpy(p->name, name, sizeof(p->name));
	p->name[sizeof(p->name) - 1] = '\0';
	return i;
}

/* Frees slot n; returns 0 if it was not in use. */
static int deleteproc(u_int n)
{
	struct sal_global *g = SALG;
	struct proc *p;
	u_int end;

	if (n >= NPROC) {
		sal_error(3, 0);
	}
	p = &g->proc[n];
	if (!(p->flags & PROC_USED)) {
		return 0;
	}
	end = p->base + p->size;
	if (g->frag < end) {
		g->frag = end;
	}
	p->flags = 0;
	return 1;
}

/* Returns slot n, or -1 if it is not in use. */
static inline struct proc *getproc(u_int n)
{
	struct sal_global *g = SALG;
	struct proc *p = (struct proc *)-1;

	if (n < NPROC && (g->proc[n].flags & PROC_USED)) {
		p = &g->proc[n];
	}
	return p;
}

static char *getprocname(u_int n)
{
	struct proc *p = getproc(n);

	return p != (struct proc *)-1 ? p->name : NULL;
}

static int getprocnum(char *name)
{
	struct sal_global *g = SALG;
	int i;

	for (i = 0; i < NPROC; i++) {
		if ((g->proc[i].flags & PROC_USED) && strcmp(g->proc[i].name, name) == 0) {
			return i;
		}
	}
	return -1;
}

static void *getprocbase(u_int n, int *size)
{
	struct proc *p = getproc(n);

	if (p == (struct proc *)-1) {
		return NULL;
	}
	*size = p->size;
	return (void *)p->base;
}

static sal_value_t *callproc(u_int n, sal_value_t *sp)
{
	struct proc *p = getproc(n);

	if (p == (struct proc *)-1 || p->entry == (sal_entry_t)-1) {
		sal_error(3, 0);
	}
	return p->entry(sp);
}

static int mod_verify(struct sal_module *mod, int *result)
{
	return *result;
}

/* Moves the modules below the unloaded ones up to close the holes, highest first. */
static void defragment(void)
{
	struct sal_global *g = SALG;
	struct proc *list[NPROC];
	struct proc *p, *t;
	u_int top;
	int n, i, j, k;

	top = (u_int)g;
	n = 0;
	for (i = 0; i < NPROC; i++) {
		p = &g->proc[i];
		if (p->flags & PROC_USED) {
			if (p->base < g->frag) {
				list[n++] = p;
			} else if (p->base < top) {
				top = p->base;
			}
		}
	}
	for (i = 0; i < n; i++) {
		k = i;
		for (j = i + 1; j < n; j++) {
			if (list[j]->base > list[k]->base) {
				k = j;
			}
		}
		if (i != k) {
			t = list[i];
			list[i] = list[k];
			list[k] = t;
		}
	}
	for (i = 0; i < n; i++) {
		p = list[i];
		top -= p->size;
		top = top >> 5 << 5;
		memmove((void *)top, (void *)p->base, p->size);
		p->base = top;
		if (!(p->flags & PROC_NATIVE)) {
			mod_load((struct sal_module *)top, p->size);
			p->entry = mod_entry((struct sal_module *)p->base);
		}
	}
	g->top = top;
	g->frag = 0;
	kmemlimit = (char *)top;
}

/* Takes size bytes below the lowest module and enters them in the table as slot *n. */
static void *alloc_proc(int size, int native, char *name, int *n)
{
	struct sal_global *g = SALG;
	u_int base;

	base = g->top - size;
	base = base >> 5 << 5;
	if (base < (u_int)kmemfree) {
		sal_error(2, 0);
	}
	kmemlimit = (char *)base;
	g->top = base;
	*n = newproc(base, size, (sal_entry_t)-1, native, name);
	return (void *)base;
}

/* Loads the module image on the stack; leaves its number. */
static sal_value_t *load_prog(sal_value_t *sp)
{
	sal_string_t *s;
	char *name;
	void *base;
	sal_entry_t entry;
	struct proc *p;
	int n;

	sp--;
	s = (sal_string_t *)SAL_OBJECT(*sp);
	name = ((struct sal_module *)s->data)->name;
	base = alloc_proc(s->len, 0, name, &n);
	memmove(base, s->data, s->len);
	if (strcmp(name, "intrins") != 0) {
		freemem(s->data, s->len);
	}
	freemem(s, sizeof(sal_string_t));
	mod_load(base, s->len); /* NOTE: bug: reads the string object after freeing it */
	entry = mod_entry(base);
	p = getproc(n);
	if (p == (struct proc *)-1) {
		sal_error(3, 0);
	}
	p->entry = entry;
	*sp++ = (u_short)n;
	return sp;
}

/* Unloads the module numbered on the stack; leaves 1, or 0 if there was none. */
static sal_value_t *unload_prog(sal_value_t *sp)
{
	sp--;
	*sp = deleteproc(*sp) != 0;
	return sp + 1;
}

static sal_value_t *exec_prog(sal_value_t *sp)
{
	sp--;
	return callproc(*sp, sp);
}

/* Runs the module image on the stack in place, without entering it in the table. */
static sal_value_t *exec_str(sal_value_t *sp)
{
	sal_string_t *s;

	sp--;
	s = (sal_string_t *)SAL_OBJECT(*sp);
	mod_load((struct sal_module *)s->data, s->len);
	return mod_entry((struct sal_module *)s->data)(sp);
}

/* Registers the function at the address on the stack under the name below it; leaves its number. */
static sal_value_t *load_function(sal_value_t *sp)
{
	sal_string_t *func, *name;
	char buf[20];

	sp--;
	func = (sal_string_t *)SAL_OBJECT(*sp);
	sp--;
	name = (sal_string_t *)SAL_OBJECT(*sp);
	memset(buf, 0, sizeof(buf));
	memcpy(buf, name->data, name->len);
	*sp = (u_short)newproc(0, 0, (sal_entry_t)func->data, 1, buf);
	return sp + 1;
}

/* Stores the most significant byte c of a number at p, after a sign byte if c alone would read with the wrong sign. */
#define PUT_MSB(p, c, neg)                     \
	{                                      \
		if (!(neg)) {                  \
			if ((c) & 0x80) {      \
				*(p)++ = 0;    \
			}                      \
		} else if (!((c) & 0x80)) {    \
			*(p)++ = 0xFF;         \
		}                              \
		*(p)++ = (c);                  \
	}

/* Encodes an integer object as an INT8, INT16 or INTEGER parameter. */
static u_char *int_encode(sal_integer_t *x, int *size)
{
	u_char head[8];
	u_char *p, *buf;
	int nbits, headlen, len, lenlen, nwords, i;
	u_int w, top;

	if (x->count == 0) {
		len = 1;
		nwords = 1;
		w = 0;
	} else {
		/* the length of the magnitude in bits, then in bytes and in words */
		nbits = 0;
		i = x->count;
		while (--i >= 0) {
			if (x->word[i] != 0) {
				break;
			}
		}
		if (i >= 0) {
			top = x->word[i];
			while (top != 0) {
				top >>= 1;
				nbits++;
			}
			nbits += i * 32;
		}
		len = (nbits + 7) / 8;
		if (len <= 0) {
			len = 1;
		}
		nwords = (len + 3) / sizeof(u_int);
		w = x->word[nwords - 1];
	}
	/* the bytes of the most significant word, which may be a partial one */
	p = head;
	if (x->negative) {
		w = ~w + 1;
	}
	switch (len % sizeof(u_int)) {
	case 0:
		PUT_MSB(p, w >> 24, x->negative);
		*p++ = w >> 16;
		*p++ = w >> 8;
		*p++ = w;
		break;
	case 3:
		PUT_MSB(p, w >> 16, x->negative);
		*p++ = w >> 8;
		*p++ = w;
		break;
	case 2:
		PUT_MSB(p, w >> 8, x->negative);
		*p++ = w;
		break;
	case 1:
		PUT_MSB(p, w, x->negative);
		break;
	}
	nwords--;
	headlen = p - head;
	len = headlen + nwords * sizeof(u_int);
	if (len < 3) {
		lenlen = 0;
	} else {
		lenlen = set_ber_length(NULL, len);
	}
	buf = getmem(len + lenlen + 1);
	p = &buf[lenlen + 1];
	memcpy(p, head, headlen);
	p += headlen;
	while (--nwords >= 0) {
		w = x->word[nwords];
		if (x->negative) {
			w = ~w + 1;
		}
		*p++ = w >> 24;
		*p++ = w >> 16;
		*p++ = w >> 8;
		*p++ = w;
	}
	if (len == 1) {
		*buf = SAL_TYPE_INT8;
	} else if (len == 2) {
		*buf = SAL_TYPE_INT16;
	} else {
		*buf = SAL_TYPE_INTEGER;
		set_ber_length(buf + 1, len);
	}
	*size = p - buf;
	return buf;
}

/* Encodes a string object as an ASN parameter. */
static u_char *str_encode(sal_string_t *s, int *size)
{
	u_char *buf;
	int lenlen;

	lenlen = set_ber_length(NULL, s->len);
	*size = lenlen + s->len + 1;
	buf = getmem(*size);
	*buf = SAL_TYPE_ASN;
	set_ber_length(buf + 1, s->len);
	memcpy(buf + 1 + lenlen, s->data, s->len);
	return buf;
}

/* Encodes the result value v as a packed parameter of *size bytes. */
static u_char *encode_a_elm(sal_value_t v, int *size)
{
	u_char *buf = NULL;
	short n;

	switch (SAL_TAG(v)) {
	case SAL_TAG_IMMEDIATE:
		n = v;
		buf = getmem(3);
		if (n >= -128 && n <= 127) {
			buf[0] = SAL_TYPE_INT8;
			buf[1] = n;
			*size = 2;
		} else {
			buf[0] = SAL_TYPE_INT16;
			buf[1] = (u_short)n >> 8;
			buf[2] = n;
			*size = 3;
		}
		break;
	case SAL_TAG_INTEGER:
		buf = int_encode((sal_integer_t *)SAL_OBJECT(v), size);
		break;
	case SAL_TAG_STRING:
		buf = str_encode((sal_string_t *)SAL_OBJECT(v), size);
		break;
	default:
		sal_error(8, 0);
		break;
	}
	return buf;
}

static sal_value_t *getstackbase(void)
{
	struct sal_global *g = SALG;

	return g->stackbase;
}

static int get_sal_global(void)
{
	struct sal_global *g = SALG;

	return g->counter++;
}

/* Stores the time of day in t[0] (seconds) and t[1] (microseconds). */
static void read_rtc(int *t)
{
	struct timeval tv;
	struct timezone tz;

	gettimeofday(&tv, &tz);
	t[0] = tv.tv_sec;
	t[1] = tv.tv_usec;
}

void sal_set_error_handler(sal_error_handler_t handler, void *data)
{
	struct sal_global *g = SALG;

	g->err_handler = handler;
	g->err_data = data;
}

void sal_set_message_handler(sal_message_handler_t handler, void *data)
{
	struct sal_global *g = SALG;

	g->msg_handler = handler;
	g->msg_data = data;
}

void sal_init(void)
{
	struct sal_global *g = SALG;
	int i;

	for (i = 0; i < NPROC; i++) {
		g->proc[i].flags = 0;
	}
	g->heap = HEAP_START;
	g->top = (u_int)g;
	g->frag = 0;
	g->unk_C0C = 0;
	g->err_handler = (sal_error_handler_t)-1;
	g->msg_handler = (sal_message_handler_t)-1;
	g->counter = 0;
	kmem_init((char *)g->heap, (char *)g->top);
}

/* Converts the len bytes of a big-endian two's complement number at p into an integer object. */
static inline sal_value_t string_to_integer(u_char *p, int len)
{
	u_char zero = 0;
	u_char *q;
	sal_integer_t *x;
	u_int nwords, i, w = 0;
	int neg;

	neg = 0;
	if (*p & 0x80) {
		neg = 1;
	}
	while (*p == 0 && len > 0) {
		p++;
		len--;
	}
	if (len == 0) {
		len = 1;
		p = &zero;
	}
	nwords = (len + 3) / sizeof(u_int);
	x = getmem(nwords * sizeof(u_int) + 4);
	memset(x->word, 0, nwords * sizeof(u_int));
	x->count = nwords;
	x->type = 0;
	x->negative = neg;
	/* the words hold the magnitude: a negative number gets its two's complement undone */
	q = p + len;
	for (i = 0; i < nwords - 1; i++) {
		w = (q[-4] << 24) | (q[-3] << 16) | (q[-2] << 8) | q[-1];
		x->word[i] = neg ? ~(w - 1) : w;
		q -= 4;
	}
	switch ((q - p) % sizeof(u_int)) {
	case 1:
		w = q[-1];
		break;
	case 2:
		w = (q[-2] << 8) | q[-1];
		break;
	case 3:
		w = (q[-3] << 16) | (q[-2] << 8) | q[-1];
		break;
	case 0:
		w = (q[-4] << 24) | (q[-3] << 16) | (q[-2] << 8) | q[-1];
		break;
	}
	x->word[i] = neg ? ~(w - 1) : w;
	return SAL_INTEGER_VALUE(x);
}

/* Decodes an INTEGER parameter at p into an integer object; *size is the number of bytes read. */
static inline sal_value_t int_decode(u_char *p, int *size)
{
	u_char *start = p;
	int len;

	len = get_ber_length(&p);
	if (len < 0) {
		sal_error(1, 0);
	}
	*size = len + (p - start);
	return string_to_integer(p, len);
}

/* Makes a string object of the len bytes at data. */
static inline sal_string_t *new_string(u_char *data, int len)
{
	sal_string_t *s;

	s = getmem(sizeof(sal_string_t));
	s->type = 0;
	s->immediate = 0;
	s->len = len;
	s->data = data;
	return s;
}

/* Decodes an ASN parameter at p into a string object that points into the parameters. */
static inline sal_value_t asn_decode(u_char *p, int *size)
{
	u_char *start = p;
	sal_string_t *s;
	int len;

	len = get_ber_length(&p);
	if (len < 0) {
		sal_error(1, 0);
	}
	s = new_string(p, len);
	*size = len + (p - start);
	s->type = SAL_OBJECT_FOREIGN;
	return SAL_STRING_VALUE(s);
}

/* Runs the parameter program of len bytes at buf; returns the value left on the stack, encoded in *size bytes. */
u_char *sal_proc(u_char *buf, int len, int *size)
{
	struct sal_global *g = SALG;
	u_char *p, *end;
	sal_value_t *sp;
	sal_string_t *s;

	if (g->frag != 0) {
		defragment();
	}
	g->unk_C0C = 0;
	g->heap = HEAP_START;
	kmem_gc();
	g->counter = 0;
	p = buf;
	end = buf + len;
	sp = getmem(STACK_SIZE * sizeof(sal_value_t));
	g->stackbase = sp;
	*sp++ = 0;
	while (p < end) {
		switch (*p++) {
		case SAL_TYPE_END:
			break;
		case SAL_TYPE_INT8:
			*sp++ = *p++;
			break;
		case SAL_TYPE_INT16:
			*sp++ = (p[0] << 8) | p[1];
			p += 2;
			break;
		case SAL_TYPE_INTEGER: {
			int n;

			*sp++ = int_decode(p, &n);
			p += n;
			break;
		}
		case SAL_TYPE_ASN: {
			int n;

			*sp++ = asn_decode(p, &n);
			p += n;
			break;
		}
		case SAL_TYPE_POINTER: {
			sal_pointer_t ptr;

			memcpy(&ptr, p, sizeof(ptr));
			p += sizeof(ptr);
			s = getmem(sizeof(sal_string_t));
			s->type = SAL_OBJECT_FOREIGN;
			s->immediate = 0;
			s->len = ptr.size;
			s->data = ptr.addr;
			*sp++ = SAL_STRING_VALUE(s);
			break;
		}
		case SAL_TYPE_LOAD:
			sp = load_prog(sp);
			break;
		case SAL_TYPE_UNLOAD:
			sp = unload_prog(sp);
			break;
		case SAL_TYPE_EXEC:
			sp = exec_prog(sp);
			break;
		case SAL_TYPE_EXEC_STR:
			sp = exec_str(sp);
			break;
		case SAL_TYPE_FUNCTION:
			sp = load_function(sp);
			break;
		default:
			sal_error(4, 0);
			break;
		}
	}
	return encode_a_elm(sp[-1], size);
}

struct sal_libent libent = {
	alloc_heap,
	release_heap,
	getmem,
	freemem,
	getprocname,
	getprocnum,
	getprocbase,
	alloc_proc,
	load_prog,
	unload_prog,
	exec_prog,
	exec_str,
	load_function,
	getstackbase,
	sal_error,
	sal_message,
	read_rtc,
	kern_malloc,
	kern_free,
	kern_realloc,
	localtime,
	mktime,
	atof,
	0,
	gmtime,
	{ 0 },
	mod_load,
	mod_verify,
	get_sal_global,
	0,
};
