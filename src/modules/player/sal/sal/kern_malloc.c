/*
 * The memory allocator of the SAL kernel, after kern_malloc.c of 4.4BSD. The first SMALL_PAGES pages are handed
 * out one by one to the buckets; the pages after them are managed in runs.
 */
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "kern_malloc.h"
#include "sal.h"

#define MINALLOCSIZE (1 << MINBUCKET)
#define MAXALLOCSAVE KMEM_PAGE_SIZE
#define SMALL_PAGES 200

#define BUCKETINDX(size) \
	((size) <= (MINALLOCSIZE * 128) \
		? (size) <= (MINALLOCSIZE * 8) \
			? (size) <= (MINALLOCSIZE * 2) \
				? (size) <= (MINALLOCSIZE * 1) \
					? (MINBUCKET + 0) \
					: (MINBUCKET + 1) \
				: (size) <= (MINALLOCSIZE * 4) \
					? (MINBUCKET + 2) \
					: (MINBUCKET + 3) \
			: (size) <= (MINALLOCSIZE * 32) \
				? (size) <= (MINALLOCSIZE * 16) \
					? (MINBUCKET + 4) \
					: (MINBUCKET + 5) \
				: (size) <= (MINALLOCSIZE * 64) \
					? (MINBUCKET + 6) \
					: (MINBUCKET + 7) \
		: (size) <= (MINALLOCSIZE * 2048) \
			? (size) <= (MINALLOCSIZE * 512) \
				? (size) <= (MINALLOCSIZE * 256) \
					? (MINBUCKET + 8) \
					: (MINBUCKET + 9) \
				: (size) <= (MINALLOCSIZE * 1024) \
					? (MINBUCKET + 10) \
					: (MINBUCKET + 11) \
			: (size) <= (MINALLOCSIZE * 8192) \
				? (size) <= (MINALLOCSIZE * 4096) \
					? (MINBUCKET + 12) \
					: (MINBUCKET + 13) \
				: (size) <= (MINALLOCSIZE * 16384) \
					? (MINBUCKET + 14) \
					: (MINBUCKET + 15))

#define btoc(x) (((u_int)(x) + (KMEM_PAGE_SIZE - 1)) >> KMEM_PAGE_SHIFT)
#define ctob(x) ((x) << KMEM_PAGE_SHIFT)
#define roundup(x, y) ((((x) + ((y) - 1)) / (y)) * (y))
#define btokup(addr) (&kmemusage[((caddr_t)(addr) - kmembase) >> KMEM_PAGE_SHIFT])
#define kuptob(kup) (kmembase + (((kup) - kmemusage) << KMEM_PAGE_SHIFT))

struct freelist {
	caddr_t next;
};

struct kmembuckets bucket[MINBUCKET + 16];
struct kmemusage kmemusage[KMEM_NPAGES];
struct kmemusage ku_freelist;
char *kmembase, *kmemlimit, *kmemfree, *kmemsmall;
u_char objectref[KMEM_NPAGES * KMEM_PAGE_SIZE / 8 / 8];

static int kmem_initialized = 0;

void kmem_init(char *base, char *limit)
{
	int i;

	if (kmem_initialized) {
		return;
	}
	kmem_initialized = 1;
	kmembase = (char *)roundup((u_int)base, KMEM_PAGE_SIZE);
	kmemsmall = kmembase;
	kmemlimit = limit;
	kmemfree = kmembase + ctob(SMALL_PAGES);
	ku_freelist.ku_next = &kmemusage[SMALL_PAGES];
	ku_freelist.ku_next->ku_indx = -1;
	for (i = 0; i < MINBUCKET + 16; i++) {
		bucket[i].kb_next = NULL;
		bucket[i].kb_last = NULL;
	}
	for (i = 0; i < sizeof(kmemusage) / sizeof(kmemusage[0]); i++) {
		kmemusage[i].ku_next = NULL;
	}
	for (i = 0; i < sizeof(objectref); i++) {
		objectref[i] = 0;
	}
}

/* Frees every block still marked in objectref. */
void kmem_gc(void)
{
	int i, j;

	for (i = 0; i < sizeof(objectref); i++) {
		if (objectref[i] != 0) {
			for (j = 0; j < 8; j++) {
				if ((objectref[i] >> j) & 1) {
					kern_free(kmembase + (((i << 3) | j) << 3));
				}
			}
			objectref[i] = 0;
		}
	}
}

/* Allocates size bytes of whole pages: a small page while there are any, else the first free run that fits, else
 * pages from the unused end. */
static caddr_t page_alloc(u_long size)
{
	static int kmemsmallfull = 0;
	struct kmemusage *prev, *kup;
	u_long npages;
	caddr_t va;
	int left;

	npages = size >> KMEM_PAGE_SHIFT;
	if (!kmemsmallfull && size == KMEM_PAGE_SIZE) {
		va = kmemsmall;
		btokup(va)->ku_pagecnt = npages;
		kmemsmall += KMEM_PAGE_SIZE;
		if (kmemsmall >= kmembase + ctob(SMALL_PAGES)) {
			kmemsmallfull = 1;
		}
		return va;
	}
	prev = &ku_freelist;
	for (kup = prev->ku_next; kup->ku_indx != -1; kup = kup->ku_next) {
		left = kup->ku_pagecnt - npages;
		if (left == 0) {
			prev->ku_next = kup->ku_next;
			kup->ku_indx = BUCKETINDX(ctob(npages));
			(kup + npages - 1)->ku_indx = kup->ku_indx;
			va = kuptob(kup);
			return va;
		}
		if (left > 0) {
			/* the run keeps its first left pages; its last page repeats the count */
			kup->ku_pagecnt = left;
			kup[left - 1].ku_indx = 0;
			kup[left - 1].ku_pagecnt = left;
			kup += left;
			kup->ku_indx = BUCKETINDX(ctob(npages));
			va = kuptob(kup);
			kup->ku_pagecnt = npages;
			(kup + npages - 1)->ku_indx = kup->ku_indx;
			(kup + npages - 1)->ku_pagecnt = npages;
			return va;
		}
		prev = kup;
	}
	if (kup + npages > btokup(kmemlimit)) {
		libent.sal_message("KERN_MALLOC_ERROR: NO FREE PAGES\n");
		libent.sal_error(2, 0);
	}
	kup->ku_indx = BUCKETINDX(ctob(npages));
	kup->ku_pagecnt = npages;
	(kup + npages - 1)->ku_indx = kup->ku_indx;
	(kup + npages - 1)->ku_pagecnt = npages;
	prev->ku_next = kup + npages;
	(kup + npages)->ku_indx = -1;
	va = kuptob(kup);
	kmemfree = kuptob(prev->ku_next);
	return va;
}

/* Returns the run of size bytes at addr to the free list, merging it with free neighbours. */
static void page_free(caddr_t addr, u_long size)
{
	struct kmemusage *kup, *next, *last, *end, *prev, *start;

	size >>= KMEM_PAGE_SHIFT;
	kup = btokup(addr);
	last = kup + size - 1;
	next = last + 1;
	kup->ku_indx = 0;
	last->ku_indx = 0;
	if (next->ku_indx == -1) {
		kup->ku_indx = -1;
		kmemfree = kuptob(kup);
	} else if (next->ku_indx == 0) {
		kup->ku_pagecnt += next->ku_pagecnt;
		kup->ku_next = next->ku_next;
		end = last + next->ku_pagecnt;
		end->ku_pagecnt = kup->ku_pagecnt;
		last = end;
	} else {
		while (next->ku_indx != 0 && next->ku_indx != -1) {
			next += next->ku_pagecnt;
		}
		kup->ku_next = next;
	}
	if (ku_freelist.ku_next < kup) {
		prev = kup - 1;
		if (prev->ku_indx == 0) {
			start = kup - prev->ku_pagecnt;
			if (kup->ku_indx == 0) {
				start->ku_pagecnt += kup->ku_pagecnt;
				start->ku_next = kup->ku_next;
				last->ku_pagecnt = start->ku_pagecnt;
			} else {
				start->ku_indx = -1;
				kmemfree = kuptob(start);
			}
		} else {
			do {
				prev -= prev->ku_pagecnt;
			} while (prev->ku_indx != 0);
			(prev - prev->ku_pagecnt + 1)->ku_next = kup;
		}
	} else {
		ku_freelist.ku_next = kup;
	}
}

void *kern_malloc(u_long size)
{
	struct kmembuckets *kbp;
	struct kmemusage *kup;
	struct freelist *freep;
	long indx, npg, allocsize;
	caddr_t va, cp;

	indx = BUCKETINDX(size);
	kbp = &bucket[indx];
	if (kbp->kb_next == NULL) {
		kbp->kb_last = NULL;
		if (size > MAXALLOCSAVE) {
			allocsize = roundup(size, KMEM_PAGE_SIZE);
		} else {
			allocsize = 1 << indx;
		}
		npg = btoc(allocsize);
		va = page_alloc(ctob(npg));
		if (va == NULL) {
			libent.sal_error(2, 0);
		}
		kup = btokup(va);
		kup->ku_indx = indx;
		if (allocsize > MAXALLOCSAVE) {
			if (npg > sizeof(kmemusage) / sizeof(kmemusage[0])) {
				libent.sal_error(2, 0);
			}
			kup->ku_pagecnt = npg;
			goto out;
		}
		kbp->kb_next = cp = va + ctob(npg) - allocsize;
		for (;;) {
			freep = (struct freelist *)cp;
			if (cp <= va) {
				break;
			}
			cp -= allocsize;
			freep->next = cp;
		}
		freep->next = NULL;
		kbp->kb_last = (caddr_t)freep;
	}
	va = kbp->kb_next;
	kbp->kb_next = ((struct freelist *)va)->next;
out:
	if (va < kmembase || va > kmemfree || ((u_int)va & 7) != 0) {
		libent.sal_message("KERN_MALLOC_ERROR: OUT OF SALMEM!\n"
		                   "size = 0x%x, va = 0x%08x, kmembase = 0x%08x, kmemfree = 0x%08x\n",
		    size, va, kmembase, kmemfree);
		libent.sal_error(2, 0);
	}
	return va;
}

void kern_free(void *addr)
{
	struct kmembuckets *kbp;
	struct kmemusage *kup;
	struct freelist *freep;
	long size;

	if (addr == NULL) {
		return;
	}
	kup = btokup(addr);
	size = 1 << kup->ku_indx;
	kbp = &bucket[kup->ku_indx];
	if ((caddr_t)addr < kmembase || (caddr_t)addr > kmemfree || ((u_int)addr & 7) != 0) {
		libent.sal_message("KERN_FREE_ERROR: OUT OF SALMEM! "
		                   "size = 0x%x, addr = 0x%08x, kmembase = 0x%08x, kmemfree = 0x%08x\n",
		    size, addr, kmembase, kmemfree);
		libent.sal_error(2, 0);
	}
	if (size > MAXALLOCSAVE) {
		page_free(addr, ctob(kup->ku_pagecnt));
		return;
	}
	freep = (struct freelist *)addr;
	if (kbp->kb_next == NULL) {
		kbp->kb_next = addr;
	} else {
		((struct freelist *)kbp->kb_last)->next = addr;
	}
	freep->next = NULL;
	kbp->kb_last = addr;
}

void *kern_realloc(void *addr, u_long size)
{
	struct kmemusage *kup;
	long osize;
	void *newaddr;

	if (addr == NULL) {
		return kern_malloc(size);
	}
	if (size == 0) {
		kern_free(addr);
		return NULL;
	}
	kup = btokup(addr);
	osize = 1 << kup->ku_indx;
	if (osize > MAXALLOCSAVE) {
		osize = ctob(kup->ku_pagecnt);
	}
	if (size <= osize) {
		return addr;
	}
	newaddr = kern_malloc(size);
	if (newaddr == NULL) {
		return NULL;
	}
	memcpy(newaddr, addr, osize);
	kern_free(addr);
	return newaddr;
}
