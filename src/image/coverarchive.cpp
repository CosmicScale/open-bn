/*
 * The cover archive: writing, removing and finding the TIM2 file of a partition.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "coverarchive.h"
#include "theimagedecoder.h"
#include "thimagedecoder.h"
#include "localfileio.h"
#include "tim2cover.h"

#define JACKET "/res/jkt_001.png"

const char *bnCoverDir = "/opt0/covers";

/* The TIM2 file of the decoded image, encoded while the decoder still holds its pixels. */
struct CoverJob {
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
	if (Tim2CoverEncode((const unsigned char *)planes[0], width, height, 0, &job->file, &job->size) != 0)
		job->file = 0;
}

/*
 * Writes the cover of partition from the image file image, fitted in 256 x 256, under a temporary name that is
 * then renamed. Returns 0, or -1 when the image cannot be decoded or the file cannot be written.
 */
int CoverArchiveWrite(const char *partition, const char *image)
{
	char path[256];
	char tmp[256];
	_ImgDecStatus status;
	CoverJob job;
	FILE *f;
	int ok;

	if (!fits(strlen(partition)))
		return -1;
	theLocalFileIO().RegisterFileIOFunctions(FOPEN, FCLOSE, FSEEK, FREAD, FWRITE, filesize, FTELL);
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

	mkdir(bnCoverDir, 0755);
	coverPath(path, partition);
	sprintf(tmp, "%s/.%s.tm2", bnCoverDir, partition);
	f = fopen(tmp, "wb");
	ok = f != 0 && fwrite(job.file, job.size, 1, f) == 1 && fflush(f) == 0 && fsync(fileno(f)) == 0;
	if (f != 0 && fclose(f) != 0)
		ok = 0;
	free(job.file);
	if (!ok || rename(tmp, path) != 0) {
		unlink(tmp);
		return -1;
	}
	return 0;
}

int CoverArchiveRemove(const char *partition)
{
	char path[256];

	if (!fits(strlen(partition)))
		return -1;
	coverPath(path, partition);
	return unlink(path);
}

/* Replaces a URL of the jacket image of a partition ("pfs:/<partition>/res/jkt_001.png") with the path of its
   archive file; returns whether it did. */
bool CoverArchiveMapUrl(string &url)
{
	const char *s = url.c_str();
	const char *part;
	const char *slash;
	char path[256];

	if (strncmp(s, "pfs:", 4) != 0)
		return false;
	part = s + 4;
	while (*part == '/')
		part++;
	slash = strchr(part, '/');
	if (slash == 0 || slash == part || !fits(slash - part) || strcmp(slash, JACKET) != 0)
		return false;
	sprintf(path, "%s/%.*s.tm2", bnCoverDir, (int)(slash - part), part);
	url = path;
	return true;
}
