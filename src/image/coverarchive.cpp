/*
 * The cover archive: writing, removing and finding the TIM2 file of a partition.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include "coverarchive.h"
#include "theimagedecoder.h"
#include "thimagedecoder.h"
#include "localfileio.h"
#include "tim2cover.h"

#define JACKET "/res/jkt_001.png"
#define RESERVE (1024 * 1024) /* space left free on /opt0 by a new file */

const char *bnCoverDir = "/opt0/covers";

/* The lock of the archive, taken only around a rename, an unlink and the removal of temporary files, never
   while a lock of bn is held: the generation counts the files removed and the
   files written by an install, so that a file encoded before is not renamed after; writers counts the temporary
   files being written. */
static pthread_mutex_t g_coverLock = PTHREAD_MUTEX_INITIALIZER;
static unsigned int g_generation;
static int g_writers;

/* The TIM2 file of the decoded image, encoded while the decoder still holds its pixels, with the ctime of the
   partition. */
struct CoverJob {
	const unsigned char *ctime;
	unsigned char *file;
	int size;
};

/* Whether the paths of a partition name of len characters fit the buffers of 256 bytes. */
static int fits(int len)
{
	return strlen(bnCoverDir) + len < 240;
}

static void coverPath(char *buf, const char *partition)
{
	sprintf(buf, "%s/%s.tm2", bnCoverDir, partition);
}

static void decoded(theImageDecoder::decoded_result result, int, int count, theImageDecoder::pixel_format format,
    void **planes, void **, int width, int height, int *, int, int, theImageDecoder::pixel_format, void *ctx)
{
	CoverJob *job = (CoverJob *)ctx;
	unsigned char *a;
	int i;

	if (result != theImageDecoder::RESULT_OK || count < 1 || format != theImageDecoder::PF_RGBA8888)
		return;
	/* alpha to the GS scale, as thImageDecoder does for the pages */
	for (i = 0, a = (unsigned char *)planes[0] + 3; i < width * height; i++, a += 4)
		*a = (unsigned int)(*a + 1) >> 1;
	if (Tim2CoverEncode((const unsigned char *)planes[0], width, height, job->ctime, &job->file, &job->size) != 0)
		job->file = 0;
}

unsigned int CoverArchiveGeneration(void)
{
	unsigned int g;

	pthread_mutex_lock(&g_coverLock);
	g = g_generation;
	pthread_mutex_unlock(&g_coverLock);
	return g;
}

/* Writes file as the archive file of partition: under a temporary name of its writer (".<partition>.<pid>.tm2",
   each thread has its pid), synced, then renamed, unless gen is given and a file was removed or written without
   a generation since it was read (the generation changed). Without gen (an install) the rename changes the
   generation, so that a file encoded before is not renamed over this one. Returns 0, or -1 when /opt0 is short
   of space or the file cannot be written. */
int CoverArchiveStore(const char *partition, const unsigned char *file, int size, const unsigned int *gen)
{
	char path[256];
	char tmp[256];
	struct statfs sb;
	FILE *f;
	int ok;

	if (!fits(strlen(partition)))
		return -1;
	mkdir(bnCoverDir, 0755);
	if (statfs(bnCoverDir, &sb) != 0 || sb.f_bsize <= 0
	    || sb.f_bavail < (unsigned long)((size + RESERVE) / sb.f_bsize + 1))
		return -1;
	coverPath(path, partition);
	sprintf(tmp, "%s/.%s.%d.tm2", bnCoverDir, partition, (int)getpid() % 100000);
	pthread_mutex_lock(&g_coverLock);
	g_writers++;
	pthread_mutex_unlock(&g_coverLock);
	f = fopen(tmp, "wb");
	ok = f != 0 && fwrite(file, size, 1, f) == 1 && fflush(f) == 0 && fsync(fileno(f)) == 0;
	if (f != 0 && fclose(f) != 0)
		ok = 0;
	pthread_mutex_lock(&g_coverLock);
	if (ok && gen != 0 && *gen != g_generation)
		ok = 0;
	if (!ok || rename(tmp, path) != 0) {
		unlink(tmp);
		ok = 0;
	} else if (gen == 0)
		g_generation++;
	g_writers--;
	pthread_mutex_unlock(&g_coverLock);
	return ok ? 0 : -1;
}

/* Removes the temporary files that writes cut short left in the archive (".<partition>.<pid>.tm2"); the lock
   is taken for each file, which is left when a write is under way. Returns 0, or -1 when a file was left or the
   archive could not be read. */
int CoverArchiveCleanTemps(void)
{
	char path[256];
	struct dirent *e;
	DIR *d;
	int r = 0;
	int n;

	d = opendir(bnCoverDir);
	if (d == 0)
		return -1;
	while ((e = readdir(d)) != 0) {
		n = strlen(e->d_name);
		if (e->d_name[0] != '.' || n <= 5 || strcmp(e->d_name + n - 4, ".tm2") != 0 || !fits(n))
			continue;
		sprintf(path, "%s/%s", bnCoverDir, e->d_name);
		pthread_mutex_lock(&g_coverLock);
		if (g_writers == 0)
			unlink(path);
		else
			r = -1;
		pthread_mutex_unlock(&g_coverLock);
	}
	closedir(d);
	return r;
}

/*
 * Writes the cover of partition from the image file image, fitted in 256 x 256, with ctime (8 bytes) in its
 * header, through CoverArchiveStore with gen. Returns 0, or -1 when the image cannot be decoded or the file
 * cannot be written.
 */
int CoverArchiveWrite(const char *partition, const char *image, const unsigned char *ctime, const unsigned int *gen)
{
	_ImgDecStatus status;
	CoverJob job;
	int r;

	if (!fits(strlen(partition)))
		return -1;
	theLocalFileIO().RegisterFileIOFunctions(FOPEN, FCLOSE, FSEEK, FREAD, FWRITE, filesize, FTELL);
	job.ctime = ctime;
	job.file = 0;
	job.size = 0;
	status.cancel = 0;
	status.percent = 0;
	status.userData = &job;
	{
		theImageDecoder dec(decoded, image, 256, 256, theImageDecoder::PF_RGBA8888, 255, 0,
		    theImageDecoder::keep_aspect_rate, &status);
	}
	if (job.file == 0)
		return -1;
	r = CoverArchiveStore(partition, job.file, job.size, gen);
	free(job.file);
	return r;
}

/* Removes the archive file of partition, and makes the files encoded before it stale (CoverArchiveStore). */
int CoverArchiveRemove(const char *partition)
{
	char path[256];
	int r;

	if (!fits(strlen(partition)))
		return -1;
	coverPath(path, partition);
	pthread_mutex_lock(&g_coverLock);
	g_generation++;
	r = unlink(path);
	pthread_mutex_unlock(&g_coverLock);
	return r;
}

/* The partition of a URL of its jacket image ("pfs:/<partition>/res/jkt_001.png"): its start in *part and its
   length, or 0 for any other URL. */
static int jacketPartition(const char *url, const char **part)
{
	const char *slash;

	if (strncmp(url, "pfs:", 4) != 0)
		return 0;
	url += 4;
	while (*url == '/')
		url++;
	slash = strchr(url, '/');
	if (slash == 0 || slash == url || !fits(slash - url) || strcmp(slash, JACKET) != 0)
		return 0;
	*part = url;
	return slash - url;
}

/* Replaces a URL of the jacket image of a partition with the path of its archive file; returns whether it
   did. */
bool CoverArchiveMapUrl(string &url)
{
	const char *part;
	char path[256];
	int len = jacketPartition(url.c_str(), &part);

	if (len == 0)
		return false;
	sprintf(path, "%s/%.*s.tm2", bnCoverDir, len, part);
	url = path;
	return true;
}

/* The partition of a URL of its jacket image; returns whether url is one. */
bool CoverArchivePartition(const string &url, string &partition)
{
	const char *part;
	int len = jacketPartition(url.c_str(), &part);

	if (len == 0)
		return false;
	partition.assign(part, len);
	return true;
}

/* Whether the archive file read for the jacket URL (size bytes at file) was made for an older partition of the
   same name: the ctime in its bytes 8-15 is not the one of the partition in the session map, compared without
   the first byte, as the import compares it. A partition out of the map, or no map, keeps its file. */
bool CoverArchiveStale(const string &jacket, const unsigned char *file, unsigned int size)
{
	unsigned char ctime[8];
	string part;

	return size >= 16 && CoverArchivePartition(jacket, part) && CoverMapFind(part.c_str(), ctime)
	    && memcmp(file + 9, ctime + 1, 7) != 0;
}

/* The session map: the partitions of the last listing of hdd0: by the hash of their name, with their ctime.
   Readers take the lock only to look one up; a new map replaces the pointer. */
struct CoverMapEntry {
	unsigned int hash;
	unsigned char ctime[8];
};

struct CoverMap {
	CoverMapEntry *entries;
	int count;
	int max;
};

static pthread_mutex_t g_mapLock = PTHREAD_MUTEX_INITIALIZER;
static CoverMap *g_map;

/* FNV-1a of a partition name. */
static unsigned int nameHash(const char *s)
{
	unsigned int h = 2166136261u;

	while (*s != 0)
		h = (h ^ (unsigned char)*s++) * 16777619u;
	return h;
}

static int byHash(const void *a, const void *b)
{
	unsigned int x = ((const CoverMapEntry *)a)->hash;
	unsigned int y = ((const CoverMapEntry *)b)->hash;

	return x < y ? -1 : x > y;
}

static void freeMap(CoverMap *m)
{
	if (m != 0) {
		free(m->entries);
		free(m);
	}
}

/* A map for up to max partitions, 0 without memory. */
CoverMap *CoverMapNew(int max)
{
	CoverMap *m = (CoverMap *)malloc(sizeof(CoverMap));

	if (m == 0)
		return 0;
	m->entries = (CoverMapEntry *)malloc((max > 0 ? max : 1) * sizeof(CoverMapEntry));
	if (m->entries == 0) {
		free(m);
		return 0;
	}
	m->count = 0;
	m->max = max;
	return m;
}

/* Adds a partition and the 8 bytes of its ctime, as the listing of hdd0: gives them. */
void CoverMapAdd(CoverMap *m, const char *partition, const unsigned char *ctime)
{
	if (m == 0 || m->count >= m->max)
		return;
	m->entries[m->count].hash = nameHash(partition);
	memcpy(m->entries[m->count].ctime, ctime, 8);
	m->count++;
}

/* Makes m the session map, in place of the previous one, which is freed. A map that could not be made (0)
   leaves no map at all: the previous one may give a partition recreated since its old ctime. */
void CoverMapPublish(CoverMap *m)
{
	CoverMap *old;

	if (m != 0)
		qsort(m->entries, m->count, sizeof(CoverMapEntry), byHash);
	pthread_mutex_lock(&g_mapLock);
	old = g_map;
	g_map = m;
	pthread_mutex_unlock(&g_mapLock);
	freeMap(old);
}

/* The ctime of partition in the session map, 8 bytes into ctime; returns whether the map has it. Two
   partitions with the same hash are left out: neither is found. */
bool CoverMapFind(const char *partition, unsigned char *ctime)
{
	unsigned int h = nameHash(partition);
	bool found = false;
	int lo, hi, mid;

	pthread_mutex_lock(&g_mapLock);
	if (g_map != 0) {
		lo = 0;
		hi = g_map->count;
		while (lo < hi) {
			mid = (lo + hi) / 2;
			if (g_map->entries[mid].hash < h)
				lo = mid + 1;
			else
				hi = mid;
		}
		if (lo < g_map->count && g_map->entries[lo].hash == h
		    && (lo + 1 == g_map->count || g_map->entries[lo + 1].hash != h)) {
			memcpy(ctime, g_map->entries[lo].ctime, 8);
			found = true;
		}
	}
	pthread_mutex_unlock(&g_mapLock);
	return found;
}
