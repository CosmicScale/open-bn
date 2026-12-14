/*
 * The cover archive: writing, removing and finding the TIM2 file of a partition.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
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

/* Writes the encoded file (size bytes) as the archive file of partition: under a temporary name
   (".<partition>.tm2"), synced, then renamed. Returns 0, or -1 when /opt0 is short of space or the file cannot be
   written. */
static int store(const char *partition, const unsigned char *file, int size)
{
	char path[256];
	char tmp[256];
	struct statfs sb;
	FILE *f;
	int ok;

	mkdir(bnCoverDir, 0755);
	if (statfs(bnCoverDir, &sb) != 0 || sb.f_bsize <= 0
	    || sb.f_bavail < (unsigned long)((size + RESERVE) / sb.f_bsize + 1))
		return -1;
	coverPath(path, partition);
	sprintf(tmp, "%s/.%s.tm2", bnCoverDir, partition);
	f = fopen(tmp, "wb");
	ok = f != 0 && fwrite(file, size, 1, f) == 1 && fflush(f) == 0 && fsync(fileno(f)) == 0;
	if (f != 0 && fclose(f) != 0)
		ok = 0;
	if (!ok || rename(tmp, path) != 0) {
		unlink(tmp);
		return -1;
	}
	return 0;
}

/* Removes the temporary files that writes cut short left in the archive (".<partition>.tm2"). Returns 0, or -1
   when the archive could not be read. */
int CoverArchiveCleanTemps(void)
{
	char path[256];
	struct dirent *e;
	DIR *d;
	int n;

	d = opendir(bnCoverDir);
	if (d == 0)
		return -1;
	while ((e = readdir(d)) != 0) {
		n = strlen(e->d_name);
		if (e->d_name[0] == '.' && n > 5 && strcmp(e->d_name + n - 4, ".tm2") == 0 && fits(n)) {
			sprintf(path, "%s/%s", bnCoverDir, e->d_name);
			unlink(path);
		}
	}
	closedir(d);
	return 0;
}

/*
 * Writes the cover of partition from the image file image, fitted in 256 x 256, with ctime (8 bytes) in its
 * header. status->cancel, polled by the decoder, may be set meanwhile by another thread; status->userData is
 * used. Returns 0, or -1 when the image cannot be decoded, the decoding was cancelled or the file cannot be
 * written.
 */
int CoverArchiveWrite(const char *partition, const char *image, const unsigned char *ctime, _ImgDecStatus *status)
{
	CoverJob job;
	int r;

	if (!fits(strlen(partition)))
		return -1;
	theLocalFileIO().RegisterFileIOFunctions(FOPEN, FCLOSE, FSEEK, FREAD, FWRITE, filesize, FTELL);
	job.ctime = ctime;
	job.file = 0;
	job.size = 0;
	status->percent = 0;
	status->userData = &job;
	{
		theImageDecoder dec(decoded, image, 256, 256, theImageDecoder::PF_RGBA8888, 255, 0,
		    theImageDecoder::keep_aspect_rate, status);
	}
	if (job.file == 0 || status->cancel)
		r = -1;
	else
		r = store(partition, job.file, job.size);
	free(job.file);
	return r;
}

/* Removes the archive file of partition. */
int CoverArchiveRemove(const char *partition)
{
	char path[256];

	if (!fits(strlen(partition)))
		return -1;
	coverPath(path, partition);
	return unlink(path);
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
