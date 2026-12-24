/*
 * The memory allocator of the SAL kernel, after the 4.4BSD kernel malloc: power-of-two buckets up to a page, whole
 * pages above, carved out of the memory sal_init() hands to kmem_init().
 */
#ifndef KERN_MALLOC_H
#define KERN_MALLOC_H

#include <sys/types.h>

#define KMEM_PAGE_SHIFT 10
#define KMEM_PAGE_SIZE (1 << KMEM_PAGE_SHIFT)
#define KMEM_NPAGES 3072 /* 3 MB */

/* Usage of one page of the allocator memory. */
struct kmemusage {
	/* 0x00 */ struct kmemusage *ku_next; /* next free run, first page of a free run only */
	/* 0x04 */ short ku_indx;             /* bucket of an allocated page, 0 if free, -1 from here on unused */
	/* 0x06 */ u_short ku_pagecnt;        /* pages of the run, on its first and last page */
}; /* size = 0x8 */

/* Free blocks of one bucket. */
struct kmembuckets {
	/* 0x00 */ caddr_t kb_next;
	/* 0x04 */ caddr_t kb_last;
}; /* size = 0x8 */

#define MINBUCKET 3 /* 8 bytes */

extern struct kmembuckets bucket[MINBUCKET + 16];
extern struct kmemusage kmemusage[KMEM_NPAGES];
extern struct kmemusage ku_freelist;
extern char *kmembase, *kmemlimit, *kmemfree, *kmemsmall;

/* One bit for every 8 bytes of allocator memory: set while the SAL kernel has the block in use. */
extern u_char objectref[KMEM_NPAGES * KMEM_PAGE_SIZE / 8 / 8];

void kmem_init(char *base, char *limit);
void kmem_gc(void);
void *kern_malloc(u_long size);
void kern_free(void *addr);
void *kern_realloc(void *addr, u_long size);

#endif
