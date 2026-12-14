/*
 * The cover converter. Each import gives it the games of the disk (CoverConvertGames); a thread at nice 19, run
 * as root, writes the archive file of every game that has none from its jacket image, read from the partition
 * of the game, one game at a time and only while bn is idle: no key held for a while, no page load queued, no
 * hold (CoverConvertHold: imports, downloads and installs, system updates). bn ceasing to be idle, or a partition
 * about to be unmounted (BBpfsBeforeUnmount), cancels the conversion under way, which is tried again later. A
 * game whose file turns out unusable when the album shows it is asked again (CoverConvertQueue) and goes first,
 * even over its file, as does a game whose partition was made again during the session. Apart from those, a
 * game is converted once per session at most: one without a jacket is not tried again in this session unless
 * its partition is made again.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <pthread.h>
#include <sys/times.h>
#include "lib/resuid.h"
#include "coverarchive.h"
#include "coverconvert.h"
#include "theimagedecoder.h"
#include "fs/bbmount.h"

#define POLL_MS 100   /* between two looks at the idle flag */
#define SWAP_PAGES 64 /* pages swapped during one conversion that make it wait */

enum {
	GAME_CHECK, /* converted when the archive has no file for it */
	GAME_DONE,  /* converted, tried or found in the archive in this session */
	GAME_ASKED  /* its file proved unusable: converted first, even over a file */
};

int bnCoverIdleDelay = 3000;
int bnCoverSwapWait = 30000;
const char *bnCoverJacket = "pfs:/%s/res/jkt_001.png";

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_converted = PTHREAD_COND_INITIALIZER; /* a conversion ended */
static CoverGame *g_games;  /* by partition name */
static int g_gameCount;
static int g_fresh;         /* the games were not yet checked against the archive */
static int g_work;          /* games may be left to convert */
static int g_holds;         /* holds not released */
static int g_converting;    /* a conversion or the removal of temporary files is under way */
static _ImgDecStatus g_status; /* of the conversion under way: cancel is set when bn stops being idle */
static int g_running;       /* the thread has not ended */
static int g_started;       /* a thread was created and not joined; main thread only */
static int g_stop;
static pthread_t g_thread;
static volatile int g_idle; /* set by the main thread every frame */
static clock_t g_lastBusy;
static int g_cleaned;       /* temporary files looked for since bn started */

static int byName(const void *a, const void *b)
{
	return strcmp(((const CoverGame *)a)->partition, ((const CoverGame *)b)->partition);
}

/* The game of partition, or 0. Under the lock. */
static CoverGame *findGame(const char *partition)
{
	CoverGame key;

	if (g_games == 0 || strlen(partition) >= sizeof(key.partition))
		return 0;
	strcpy(key.partition, partition);
	return (CoverGame *)bsearch(&key, g_games, g_gameCount, sizeof(CoverGame), byName);
}

/* Whether two partition ctimes are the same, compared without the first byte, as the import compares them. */
static int sameCtime(const unsigned char *a, const unsigned char *b)
{
	return memcmp(a + 1, b + 1, 7) == 0;
}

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

/* Marks done the games still to check that have a file in the archive. The lock is taken for each file, so
   that the main thread never waits on the reading of the directory. */
static void checkArchive(void)
{
	char name[64];
	struct dirent *e;
	CoverGame *g;
	DIR *d = opendir(bnCoverDir);
	int len;

	if (d == 0)
		return;
	while ((e = readdir(d)) != 0) {
		len = strlen(e->d_name);
		if (e->d_name[0] == '.' || len <= 4 || len - 4 >= (int)sizeof(name)
		    || strcmp(e->d_name + len - 4, ".tm2") != 0)
			continue;
		memcpy(name, e->d_name, len - 4);
		name[len - 4] = 0;
		pthread_mutex_lock(&g_lock);
		g = findGame(name);
		if (g != 0 && g->state == GAME_CHECK)
			g->state = GAME_DONE;
		pthread_mutex_unlock(&g_lock);
	}
	closedir(d);
}

/* Takes the next game to convert, asked games first, into *game and marks it done; 0 when none is left. Under
   the lock. */
static int nextGame(CoverGame *game)
{
	int next = -1;
	int i;

	for (i = 0; i < g_gameCount; i++) {
		if (g_games[i].state == GAME_ASKED) {
			next = i;
			break;
		}
		if (g_games[i].state == GAME_CHECK && next < 0)
			next = i;
	}
	if (next < 0)
		return 0;
	*game = g_games[next];
	g_games[next].state = GAME_DONE;
	return 1;
}

/* Puts game back as nextGame took it (game holds its state then): its conversion was cancelled. Under the
   lock. */
static void putBack(const CoverGame *game)
{
	CoverGame *g = findGame(game->partition);

	if (g != 0 && g->state == GAME_DONE && sameCtime(g->ctime, game->ctime))
		g->state = game->state;
}

/* bn is no longer idle (under the lock): the conversion under way is cancelled. */
static void cancelConversion(void)
{
	g_idle = 0;
	if (g_converting)
		g_status.cancel = 1;
}

/* Whether games are left to convert. */
static int left(void)
{
	int i;

	pthread_mutex_lock(&g_lock);
	for (i = 0; i < g_gameCount && g_games[i].state == GAME_DONE; i++)
		;
	pthread_mutex_unlock(&g_lock);
	return i < g_gameCount;
}

/* Ends the work under way and wakes the holds that wait for it. */
static void endConversion(void)
{
	pthread_mutex_lock(&g_lock);
	g_converting = 0;
	pthread_cond_broadcast(&g_converted);
	pthread_mutex_unlock(&g_lock);
}

/* Waits, under the lock, for the conversion under way to end; a cancel of the calling thread waits until it
   has. */
static void waitConversion(void)
{
	int state;
	int unused;

	pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &state);
	while (g_converting)
		pthread_cond_wait(&g_converted, &g_lock);
	pthread_setcancelstate(state, &unused);
}

/* BBpfsBeforeUnmount: a partition is about to be unmounted and removed, so the conversion under way ends first
   (cancelled) and the next waits until bn is idle again; a disabled partition cannot be mounted meanwhile. */
static void beforeUnmount(void)
{
	struct tms t;

	pthread_mutex_lock(&g_lock);
	g_lastBusy = times(&t);
	cancelConversion();
	waitConversion();
	pthread_mutex_unlock(&g_lock);
}

/* The converter thread: ends when no game is left to convert or a stop is asked. */
static void *convertThread(void *)
{
	char jacket[128];
	unsigned long swapped;
	CoverGame game;
	int fresh;
	int r;

	setresuid(0, 0, 0); /* the archive is root's, and so are the partitions */
	nice(19);
	for (;;) {
		if (!waitIdle())
			break;
		pthread_mutex_lock(&g_lock);
		fresh = g_fresh;
		g_fresh = 0;
		pthread_mutex_unlock(&g_lock);
		if (fresh) {
			checkArchive();
			continue; /* bn may have stopped being idle meanwhile */
		}
		pthread_mutex_lock(&g_lock);
		if (g_stop) {
			pthread_mutex_unlock(&g_lock);
			break;
		}
		if (g_fresh || g_holds != 0 || !g_idle) { /* games given since the check, or bn busy again */
			pthread_mutex_unlock(&g_lock);
			continue;
		}
		if (!g_cleaned) { /* once: this thread is the only writer of the archive */
			g_converting = 1;
			pthread_mutex_unlock(&g_lock);
			CoverArchiveCleanTemps();
			g_cleaned = 1;
			endConversion();
			continue;
		}
		if (!nextGame(&game)) {
			g_work = 0;
			pthread_mutex_unlock(&g_lock);
			break;
		}
		g_converting = 1;
		g_status.cancel = 0;
		pthread_mutex_unlock(&g_lock);
		swapped = swapPages();
		snprintf(jacket, sizeof(jacket), bnCoverJacket, game.partition);
		r = CoverArchiveWrite(game.partition, jacket, game.ctime, &g_status);
		pthread_mutex_lock(&g_lock);
		if (r != 0 && g_status.cancel)
			putBack(&game);
		pthread_mutex_unlock(&g_lock);
		endConversion();
		if (swapPages() - swapped > SWAP_PAGES && left())
			waitMs(bnCoverSwapWait);
	}
	pthread_mutex_lock(&g_lock);
	g_running = 0;
	pthread_mutex_unlock(&g_lock);
	return 0;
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

/* Takes the games of the disk found by an import (count games, from malloc), in place of those of the import
   before: a game whose partition kept its name and ctime keeps its state; one whose partition was made again
   (another ctime) is asked again. Any thread. */
void CoverConvertGames(CoverGame *games, int count)
{
	CoverGame *old;
	int todo = 0;
	int i;

	BBpfsBeforeUnmount = beforeUnmount; /* no conversion runs before the first games */
	qsort(games, count, sizeof(CoverGame), byName);
	pthread_mutex_lock(&g_lock);
	if (g_stop) {
		pthread_mutex_unlock(&g_lock);
		free(games);
		return;
	}
	for (i = 0; i < count; i++) {
		old = findGame(games[i].partition);
		if (old == 0)
			games[i].state = GAME_CHECK;
		else if (sameCtime(old->ctime, games[i].ctime))
			games[i].state = old->state;
		else
			games[i].state = GAME_ASKED;
		todo += games[i].state != GAME_DONE;
	}
	free(g_games);
	g_games = games;
	g_gameCount = count;
	if (todo != 0) { /* else no thread starts, and the archive is not read */
		g_fresh = 1;
		g_work = 1;
	}
	pthread_mutex_unlock(&g_lock);
}

/* Asks again for the file of partition, whose file proved unusable and whose jacket was just decoded in its
   place: it is converted before the other games. Main thread. */
void CoverConvertQueue(const char *partition)
{
	CoverGame *g;

	busyNow();
	pthread_mutex_lock(&g_lock);
	g = findGame(partition);
	if (g != 0) {
		g->state = GAME_ASKED;
		g_work = 1;
	}
	pthread_mutex_unlock(&g_lock);
}

/* Whether the archive file read for the jacket URL (at least 16 bytes at file) was made for an older partition
   of the same name: the ctime in its bytes 8-15 is not the one the last import gave for the game. A game the
   import did not give, or no import yet, keeps its file. Any thread. */
bool CoverConvertStale(const string &jacket, const unsigned char *file)
{
	CoverGame *g;
	string part;
	bool stale = false;

	if (!CoverArchivePartition(jacket, part))
		return false;
	pthread_mutex_lock(&g_lock);
	g = findGame(part.c_str());
	if (g != 0)
		stale = !sameCtime(file + 8, g->ctime);
	pthread_mutex_unlock(&g_lock);
	return stale;
}

/* Called by the main thread every frame: input when a key is held, loading when a load is queued or running.
   bn is idle after bnCoverIdleDelay milliseconds with neither, and without holds. Joins a thread that has
   ended, and starts one when bn is idle and games are left to convert. */
void CoverConvertFrame(int input, int loading)
{
	struct tms t;
	clock_t now = times(&t);

	joinThread();
	pthread_mutex_lock(&g_lock); /* a hold cannot come between the look at the holds and the idle flag */
	if (input || loading || g_holds != 0) {
		g_lastBusy = now;
		cancelConversion();
		pthread_mutex_unlock(&g_lock);
		return;
	}
	g_idle = (unsigned long)(now - g_lastBusy) >= (unsigned long)bnCoverIdleDelay * CLK_TCK / 1000;
	if (g_idle && !g_started && g_work && pthread_create(&g_thread, 0, convertThread, 0) == 0) {
		g_started = 1;
		g_running = 1;
	}
	pthread_mutex_unlock(&g_lock);
}

/* Keeps the converter waiting (on nonzero) until the matching release (0), for work on the partitions or on
   bn's file layer; a hold cancels the conversion under way, if any, and returns once it has ended. Not with a
   lock of bn's file layer held: the conversion reads its jacket through it. Any thread. */
void CoverConvertHold(int on)
{
	pthread_mutex_lock(&g_lock);
	g_holds += on ? 1 : -1;
	if (on) {
		cancelConversion();
		waitConversion();
	}
	pthread_mutex_unlock(&g_lock);
}

/* A hold taken and released at most once in a row, as *held says: for natives that a script may call twice. */
void CoverConvertHoldOnce(int *held, int on)
{
	if (*held != on) {
		CoverConvertHold(on);
		*held = on;
	}
}

/* Forgets the games and waits for the thread to end: before bn leaves its frame loop (a game starts, bn
   restarts or shuts down). Main thread. */
void CoverConvertStop(void)
{
	pthread_mutex_lock(&g_lock);
	g_stop = 1;
	cancelConversion();
	pthread_mutex_unlock(&g_lock);
	if (g_started) {
		pthread_join(g_thread, 0);
		g_started = 0;
	}
	pthread_mutex_lock(&g_lock);
	free(g_games);
	g_games = 0;
	g_gameCount = 0;
	g_fresh = 0;
	g_work = 0;
	g_running = 0;
	g_stop = 0;
	pthread_mutex_unlock(&g_lock);
	busyNow();
}

/* Whether games are left to convert or the thread runs: for the tests. */
int CoverConvertBusy(void)
{
	int busy;

	pthread_mutex_lock(&g_lock);
	busy = g_work || g_running;
	pthread_mutex_unlock(&g_lock);
	return busy;
}
