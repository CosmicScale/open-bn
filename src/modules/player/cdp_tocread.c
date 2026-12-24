/*
 * Reading of the TOC of the disc: the track table, the play list made from it (in order or shuffled) and the
 * CDDB disc id.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include "cdp_common.h"

/* Fills list with the count tracks of from in a random order. */
static void Shuffle(int *list, const int *from, int count)
{
	int rest[CDP_TRACKS_MAX]; /* the tracks still to be placed */
	int left, k;

	memcpy(rest, from, count * sizeof(int));
	for (left = count; left > 0; left--) {
		k = rand() % left;
		*list++ = rest[k];
		rest[k] = rest[left - 1];
	}
}

/* Fills the play list with the audio tracks in a random order, different from the order it had before. */
void ShufflePlayList(void)
{
	int in_order[CDP_LIST_MAX];
	int old[CDP_LIST_MAX];

	memcpy(old, stats.list, sizeof(old));
	memset(stats.list, 0, sizeof(stats.list));
	SetTocToPlayList();
	memcpy(in_order, stats.list, sizeof(in_order));
	if (stats.list_count < 2)
		return;
	srand(time(NULL));
	do {
		Shuffle(stats.list, in_order, stats.list_count);
	} while (memcmp(stats.list, old, sizeof(old)) == 0
	    || (stats.list_count > 2 && memcmp(stats.list, in_order, sizeof(in_order)) == 0));
}

/* Fills the play list with the audio tracks in the order of the TOC. */
void SetTocToPlayList(void)
{
	int i;

	stats.list_count = 0;
	for (i = 0; i < stats.toc_count; i++) {
		if (!stats.toc[i].is_data)
			stats.list[stats.list_count++] = btoi(stats.toc[i].start.track);
	}
	stats.track_count = stats.toc_count;
}

/* The sum of the decimal digits of n. */
static int SumDigits(u_int n)
{
	int sum;

	for (sum = 0; n > 0; n /= 10)
		sum += n % 10;
	return sum;
}

/*
 * Computes the CDDB disc id: the sum of the digits of the start of every track in seconds (modulo 255), the length of
 * the disc in seconds and the number of tracks, in 8, 16 and 8 bits.
 */
static void SetDiscID(void)
{
	u_int sum = 0;
	u_int length;
	int i;

	for (i = 0; i < stats.toc_count; i++)
		sum += SumDigits(PosToFrames(&stats.toc[i].start) / CD_FRAMES);
	length = stats.lead_out / CD_FRAMES - PosToFrames(&stats.toc[0].start) / CD_FRAMES;
	sprintf(stats.discid, "%08x", (sum % 255) << 24 | length << 8 | stats.toc_count);
}

/* Reads the entry of the TOC of track. Returns 0, or -1. */
static int ReadTocEntry(int fd, int track, struct cdrom_tocentry *entry)
{
	entry->cdte_track = track;
	entry->cdte_format = CDROM_MSF;
	if (ioctl(fd, CDROMREADTOCENTRY, entry) < 0) {
		printf("CDROMREADTOCENTRY error, track %d\n", track);
		return -1;
	}
	return 0;
}

/* Reads the start of the tracks and of the lead-out. Returns 0, or -1. */
static int ReadTracks(int fd)
{
	struct cdrom_tochdr header;
	struct cdrom_tocentry entry;
	CDP_TRACK *t = stats.toc;
	int track;

	if (ioctl(fd, CDROMREADTOCHDR, &header) < 0) {
		perror("CDROMREADTOCHDR");
		return -1;
	}
	if (header.cdth_trk0 < 1 || header.cdth_trk1 < header.cdth_trk0 || header.cdth_trk1 > CDP_TRACKS_MAX) {
		printf("bad TOC: tracks %d to %d\n", header.cdth_trk0, header.cdth_trk1);
		return -1;
	}
	for (track = header.cdth_trk0; track <= header.cdth_trk1; track++, t++) {
		if (ReadTocEntry(fd, track, &entry) != 0)
			return -1;
		t->is_data = (entry.cdte_ctrl & CDROM_DATA_TRACK) != 0;
		t->start.track = itob(track);
		t->start.min = itob(entry.cdte_addr.msf.minute);
		t->start.sec = itob(entry.cdte_addr.msf.second);
		t->start.frame = itob(entry.cdte_addr.msf.frame);
	}
	if (ReadTocEntry(fd, CDROM_LEADOUT, &entry) != 0)
		return -1;
	stats.lead_out =
	    (entry.cdte_addr.msf.minute * CD_SECS + entry.cdte_addr.msf.second) * CD_FRAMES + entry.cdte_addr.msf.frame;
	stats.toc_count = t - stats.toc;
	return 0;
}

/* Sets the length of the tracks: each ends where the next one, or the lead-out, starts. */
static void SetLengths(void)
{
	CDP_TRACK *t;
	int i, end;

	for (i = 0; i < stats.toc_count; i++) {
		t = &stats.toc[i];
		end = i + 1 < stats.toc_count ? PosToFrames(&t[1].start) : stats.lead_out;
		t->length = end - PosToFrames(&t->start);
		t->time.track = t->start.track;
		t->time.min = itob(t->length / (CD_SECS * CD_FRAMES));
		t->time.sec = itob(t->length / CD_FRAMES % CD_SECS);
		t->time.frame = itob(t->length % CD_FRAMES);
	}
}

/*
 * Reads the TOC of the disc, of the type CDP_DISC_*, and builds the track table, the play list and the disc id from it.
 * Returns 1, or 0 when the TOC could not be read.
 */
int TocRead(int type)
{
	int data = -1; /* the last data track */
	int fd, ret, i;

	stats.toc_count = 0;
	stats.lead_out = 0;
	stats.track_count = -1;
	fd = open("/dev/ps2cdvd", O_RDONLY);
	if (fd < 0) {
		perror("/dev/ps2cdvd");
		return 0;
	}
	ret = ReadTracks(fd);
	close(fd);
	if (ret != 0)
		return 0;
	SetLengths();
	stats.audio_count = 0;
	for (i = 0; i < stats.toc_count; i++) {
		if (stats.toc[i].is_data)
			data = i;
		else
			stats.audio_count++;
	}
	/* The data of a PlayStation disc come first: put their start at that of the audio. */
	if ((type == CDP_DISC_PSCDDA || type == CDP_DISC_PS2CDDA) && data >= 0 && data + 1 < stats.toc_count) {
		stats.toc[data].start.min = stats.toc[data + 1].start.min;
		stats.toc[data].start.sec = stats.toc[data + 1].start.sec;
		stats.toc[data].start.frame = stats.toc[data + 1].start.frame;
	}
	SetTocToPlayList();
	SetDiscID();
	return 1;
}
