/*
 * The cover converter. When the archive file of a game is missing or unusable, bn decodes its jacket image
 * instead and keeps the pixels in its cache on /opt0 (thImageDecoder::cachewrite). The name of that cache file
 * is queued here, and a thread at nice 19, run as root, turns it into the archive file while bn is idle: no key
 * held for a while, no image or script load queued, no install or import running. It never mounts a
 * partition nor calls pfsd, and it ends when the queue is empty.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/times.h>
#include "lib/resuid.h"
#include "coverarchive.h"
#include "coverconvert.h"
#include "tim2cover.h"

#define SIDE 256                                 /* only 256 x 256 sources: others stay PNG */
#define CACHE_HEADER 25                          /* "CACHE", width, height, source width and height, mode */
#define CACHE_SIZE (CACHE_HEADER + SIDE * SIDE * 4) /* mode 0: RGBA */
#define QUEUE_MAX 64
#define POLL_MS 100                              /* between two looks at the idle flag */
#define SWAP_PAGES 64                            /* pages swapped during one conversion that make it wait */

int bnCoverIdleDelay = 3000;
int bnCoverSwapWait = 30000;

/* A conversion: the cache file as it was when queued (a pruned name can be reused for another image), and the
   ctime and the generation of the archive the file is written for. */
struct ConvertJob {
	char partition[40];
	char cache[128];
	unsigned char ctime[8];
	unsigned int generation;
	ino_t ino;
	time_t mtime;
};

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static ConvertJob *g_queue; /* QUEUE_MAX jobs, allocated while the queue is in use */
static int g_count;
static int g_holds;         /* installs and imports running */
static int g_running;       /* the thread has not ended */
static int g_started;       /* a thread was created and not joined; main thread only */
static int g_stop;
static pthread_t g_thread;
static volatile int g_idle; /* set by the main thread every frame */
static clock_t g_lastBusy;
static int g_cleaned;       /* temporary files removed since bn started */

/* The pages swapped in and out since boot, from the swap line of /proc/stat. */
static unsigned long swapPages(void)
{
	char line[128];
	unsigned long in = 0;
	unsigned long out = 0;
	FILE *f = fopen("/proc/stat", "r");

	if (f == 0)
		return 0;
	while (fgets(line, sizeof(line), f) != 0)
		if (sscanf(line, "swap %lu %lu", &in, &out) == 2)
			break;
	fclose(f);
	return in + out;
}

/* Waits ms milliseconds, or less when a stop is asked; returns 0 on a stop. */
static int waitMs(int ms)
{
	for (; ms > 0; ms -= POLL_MS) {
		if (g_stop)
			return 0;
		usleep(POLL_MS * 1000);
	}
	return !g_stop;
}

/* Waits until bn is idle; returns 0 on a stop. */
static int waitIdle(void)
{
	while (!g_idle)
		if (!waitMs(POLL_MS))
			return 0;
	return !g_stop;
}

/* Reads the pixels of the cache file of job, checked against what was queued; 0 when the file changed, is
   gone or is not a 256 x 256 RGBA image of a 256 x 256 source, or without memory for the pixels. */
static unsigned char *readCache(const ConvertJob &job)
{
	unsigned char head[CACHE_HEADER];
	unsigned char *pixels = 0;
	struct stat st;
	int v[5];
	FILE *f;
	int ok;

	f = fopen(job.cache, "rb");
	if (f == 0)
		return 0;
	ok = fstat(fileno(f), &st) == 0 && st.st_ino == job.ino && st.st_mtime == job.mtime && st.st_size == CACHE_SIZE
	    && fread(head, CACHE_HEADER, 1, f) == 1 && memcmp(head, "CACHE", 5) == 0;
	if (ok) {
		memcpy(v, head + 5, sizeof(v));
		ok = v[0] == SIDE && v[1] == SIDE && v[2] == SIDE && v[3] == SIDE && v[4] == 0;
	}
	if (ok)
		pixels = (unsigned char *)malloc(SIDE * SIDE * 4);
	if (pixels != 0 && fread(pixels, SIDE * SIDE * 4, 1, f) != 1) {
		free(pixels);
		pixels = 0;
	}
	fclose(f);
	return pixels;
}

/* Converts the first job of the queue. When bn stops being idle while the cache file is read, the job stays
   first in the queue, for the next idle time; otherwise it leaves the queue, converted or not. */
static void convertFirst(void)
{
	ConvertJob job;
	unsigned char *pixels;
	unsigned char *file;
	int size;

	pthread_mutex_lock(&g_lock);
	if (g_count == 0) {
		pthread_mutex_unlock(&g_lock);
		return;
	}
	job = g_queue[0];
	pthread_mutex_unlock(&g_lock);

	pixels = readCache(job);
	if (pixels != 0 && !g_idle) {
		free(pixels);
		return;
	}
	pthread_mutex_lock(&g_lock);
	if (g_count != 0 && strcmp(g_queue[0].partition, job.partition) == 0) {
		g_count--;
		memmove(g_queue, g_queue + 1, g_count * sizeof(ConvertJob));
	}
	pthread_mutex_unlock(&g_lock);
	if (pixels == 0)
		return;
	if (Tim2CoverEncode(pixels, SIDE, SIDE, job.ctime, &file, &size) == 0) {
		if (!g_stop)
			CoverArchiveStore(job.partition, file, size, &job.generation);
		free(file);
	}
	free(pixels);
}

/* The converter thread: ends, freeing the queue, when the queue is empty or a stop is asked. */
static void *convertThread(void *)
{
	unsigned long swapped;
	int more;

	setresuid(0, 0, 0); /* the cache files are 0600, the archive is root's */
	nice(19);
	for (;;) {
		pthread_mutex_lock(&g_lock);
		if (g_stop || g_count == 0) {
			free(g_queue);
			g_queue = 0;
			g_count = 0;
			g_running = 0;
			pthread_mutex_unlock(&g_lock);
			return 0;
		}
		pthread_mutex_unlock(&g_lock);
		if (!waitIdle())
			continue;
		if (!g_cleaned)
			g_cleaned = CoverArchiveCleanTemps() == 0;
		swapped = swapPages();
		convertFirst();
		pthread_mutex_lock(&g_lock);
		more = g_count != 0;
		pthread_mutex_unlock(&g_lock);
		if (more && swapPages() - swapped > SWAP_PAGES)
			waitMs(bnCoverSwapWait);
	}
}

/* Joins the thread once it has ended. Main thread. */
static void joinThread(void)
{
	if (g_started && !g_running) {
		pthread_join(g_thread, 0);
		g_started = 0;
	}
}

/* bn is busy from now on: no conversion before bnCoverIdleDelay milliseconds without input or loads. */
static void busyNow(void)
{
	struct tms t;

	g_lastBusy = times(&t);
	g_idle = 0;
}

/* Queues the conversion of the cache file cacheName, just decoded in place of the archive file of partition.
   Only a partition of the session map is converted, with the ctime the map gives; a job already queued for it
   is replaced. Main thread. */
void CoverConvertQueue(const char *partition, const string &cacheName)
{
	ConvertJob job;
	struct stat st;
	int i;

	if (strlen(partition) >= sizeof(job.partition) || cacheName.length() == 0
	    || cacheName.length() >= sizeof(job.cache))
		return;
	if (!CoverMapFind(partition, job.ctime))
		return;
	if (stat(cacheName.c_str(), &st) != 0 || st.st_size != CACHE_SIZE)
		return;
	strcpy(job.partition, partition);
	strcpy(job.cache, cacheName.c_str());
	job.ino = st.st_ino;
	job.mtime = st.st_mtime;
	job.generation = CoverArchiveGeneration();
	busyNow();
	pthread_mutex_lock(&g_lock);
	if (g_stop) {
		pthread_mutex_unlock(&g_lock);
		return;
	}
	if (g_queue == 0)
		g_queue = (ConvertJob *)malloc(QUEUE_MAX * sizeof(ConvertJob));
	if (g_queue != 0) {
		for (i = 0; i < g_count; i++)
			if (strcmp(g_queue[i].partition, partition) == 0)
				break;
		if (i < g_count)
			g_queue[i] = job;
		else if (g_count < QUEUE_MAX)
			g_queue[g_count++] = job;
	}
	if (g_count != 0 && !g_running) {
		joinThread();
		if (pthread_create(&g_thread, 0, convertThread, 0) == 0) {
			g_started = 1;
			g_running = 1;
		}
	}
	if (!g_running && g_count == 0) {
		free(g_queue);
		g_queue = 0;
	}
	pthread_mutex_unlock(&g_lock);
}

/* Called by the main thread every frame: input when a key is held, loading when a load is queued or running.
   bn is idle after bnCoverIdleDelay milliseconds with neither, and without holds. Joins a thread that has
   ended. */
void CoverConvertFrame(int input, int loading)
{
	struct tms t;
	clock_t now = times(&t);

	joinThread();
	if (input || loading || g_holds != 0) {
		g_lastBusy = now;
		g_idle = 0;
		return;
	}
	g_idle = (unsigned long)(now - g_lastBusy) >= (unsigned long)bnCoverIdleDelay * CLK_TCK / 1000;
}

/* Keeps the converter waiting (on nonzero) until the matching release (0): installs and imports. */
void CoverConvertHold(int on)
{
	pthread_mutex_lock(&g_lock);
	g_holds += on ? 1 : -1;
	if (on)
		g_idle = 0;
	pthread_mutex_unlock(&g_lock);
}

/* Empties the queue and waits for the thread to end: before bn leaves its frame loop (a game starts, bn
   restarts or shuts down). Main thread. */
void CoverConvertStop(void)
{
	pthread_mutex_lock(&g_lock);
	g_stop = 1;
	g_count = 0;
	pthread_mutex_unlock(&g_lock);
	if (g_started) {
		pthread_join(g_thread, 0);
		g_started = 0;
	}
	pthread_mutex_lock(&g_lock);
	free(g_queue);
	g_queue = 0;
	g_running = 0;
	g_stop = 0;
	pthread_mutex_unlock(&g_lock);
	busyNow();
}

/* Whether conversions are queued or the thread runs. */
int CoverConvertBusy(void)
{
	int busy;

	pthread_mutex_lock(&g_lock);
	busy = g_count != 0 || g_running;
	pthread_mutex_unlock(&g_lock);
	return busy;
}
