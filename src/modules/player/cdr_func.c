/*
 * Ripping of an audio CD to the hard disk: a thread reads every audio track to a PCM file in a folder and adds the
 * tracks and the album to the jukebox database.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include "cdp_common.h"
#include "hdp_common.h"
#include "libdatabase.h"
#include "musictext.h"

/* The bytes of a second of CD audio: 44.1 kHz, 16-bit stereo. */
#define CDRIP_BYTES_PER_SEC (CD_FRAMES * CD_FRAMESIZE_RAW)

#define CDRIP_BLOCK 32 /* the frames read at a time, as many as cdrip.buf holds */
#define CDRIP_SPEED_FAST 20
#define CDRIP_SPEED_SLOW 2
#define CDRIP_TRIES 4 /* the first one at full speed, the others slow */

/* An audio track before a data track ends with frames in the format of the data, which cannot be read as audio. */
#define CDRIP_DATA_PREGAP (3 * CD_FRAMES)

CDRIP cdrip;

/* The handler of SIGTERM: asks the ripping to stop. */
int sighandle(int sig)
{
	cdrip.cancel = 1;
	signal(sig, SIG_IGN);
	signal(sig, (void (*)(int))sighandle);
	return 0;
}

/* Reads the TOC header and the entries of every track and of the lead-out, with the addresses in LBA. */
int GetTOC_LBA(struct cdrom_tochdr *hdr, struct cdrom_tocentry *ent)
{
	int track, n;

	if (ioctl(cdrip.fd, CDROMREADTOCHDR, hdr) < 0) {
		return -1;
	}
	n = 0;
	for (track = hdr->cdth_trk0; track <= hdr->cdth_trk1; track++) {
		ent[n].cdte_track = track;
		ent[n].cdte_format = CDROM_LBA;
		if (ioctl(cdrip.fd, CDROMREADTOCENTRY, &ent[n]) < 0) {
			return -2;
		}
		n++;
	}
	ent[n].cdte_track = CDROM_LEADOUT;
	ent[n].cdte_format = CDROM_LBA;
	if (ioctl(cdrip.fd, CDROMREADTOCENTRY, &ent[n]) < 0) {
		return -3;
	}
	return 0;
}

/* Slows the drive down and closes it. */
static int CdStop(void)
{
	if (cdrip.fd < 0) {
		return -1;
	}
	if (ioctl(cdrip.fd, CDROM_SELECT_SPEED, CDRIP_SPEED_SLOW) >= 0) {
		cdrip.ra.addr.lba = cdrip.lba[0];
		cdrip.ra.nframes = CDRIP_BLOCK;
		ioctl(cdrip.fd, CDROMREADAUDIO, &cdrip.ra);
	}
	close(cdrip.fd);
	cdrip.fd = -1;
	return 0;
}

/* Reads cdrip.ra, again at low speed when it fails. Returns 0, or -1 when it cannot be read or on a cancel. */
static int ReadBlock(int tries)
{
	int i;

	for (i = 0; i < tries && !cdrip.cancel; i++) {
		if (ioctl(cdrip.fd, CDROMREADAUDIO, &cdrip.ra) == 0)
			return 0;
		printf("CDROMREADAUDIO error SECTOR = %d LENGTH = %d (try %d)\n", cdrip.ra.addr.lba, cdrip.ra.nframes,
		    i + 1);
		ioctl(cdrip.fd, CDROM_SELECT_SPEED, CDRIP_SPEED_SLOW);
	}
	return -1;
}

/*
 * Rips the audio track n (from 0) to its PCM file. done and total are the frames ripped before it and those of all the
 * audio tracks. Returns the bytes of the file, or -1.
 */
static int RipTrack(int n, int done, int total)
{
	int start = cdrip.lba[n];
	int end = cdrip.lba[n + 1];
	int before_data = (stats.disc_type == CDP_DISC_PSCDDA || stats.disc_type == CDP_DISC_PS2CDDA)
	    && (cdrip.toc[n + 1].cdte_ctrl & CDROM_DATA_TRACK);
	int last = 0; /* the block being read is the last with audio */
	int lba, frames, bytes, fd;

	sprintf(cdrip.path, "%s/track%02d.pcm", cdrip.dir, n + 1);
	fd = open(cdrip.path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
	if (fd < 0) {
		printf("file create error:%s\n", cdrip.path);
		return -1;
	}
	ioctl(cdrip.fd, CDROM_SELECT_SPEED, CDRIP_SPEED_FAST);
	for (lba = start; lba < end && !last; lba += frames) {
		int pregap = before_data && lba >= end - CDRIP_DATA_PREGAP;

		frames = end - lba < CDRIP_BLOCK ? end - lba : CDRIP_BLOCK;
		cdrip.ra.addr.lba = lba;
		cdrip.ra.nframes = frames;
		while (ReadBlock(pregap ? 1 : CDRIP_TRIES) != 0) {
			if (!pregap || cdrip.cancel)
				goto error;
			/* The audio ends inside the block: look for its last frame. */
			last = 1;
			cdrip.ra.nframes = --frames;
			if (frames == 0)
				break;
		}
		bytes = frames * CD_FRAMESIZE_RAW;
		if (write(fd, cdrip.buf, bytes) != bytes)
			goto error;
		cdrip.track = (lba + frames - start) * 100 / (end - start);
		cdrip.progress = (u_int)((done + lba + frames - start) * 90) / total;
	}
	close(fd);
	return (lba - start) * CD_FRAMESIZE_RAW;

error:
	close(fd);
	return -1;
}

/* Writes the file that keeps the space of the compressed track n (from 0), a tenth of the size of the PCM file. */
static int WriteDummy(int n, int size)
{
	int rest, len, fd;

	sprintf(cdrip.path, "%s/dummy%02d.mqt", cdrip.dir, n + 1);
	fd = open(cdrip.path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
	if (fd < 0)
		return -1;
	for (rest = size / 10; rest > 0; rest -= len) {
		len = rest < (int)sizeof(cdrip.buf) ? rest : (int)sizeof(cdrip.buf);
		if (write(fd, cdrip.buf, len) != len) {
			close(fd);
			return -1;
		}
	}
	close(fd);
	return 0;
}

/* Writes the file with the quality the tracks are to be compressed with. */
static int WriteBitrate(void)
{
	int fd, ret;

	sprintf(cdrip.path, "%s/%s", cdrip.dir, "bitrate");
	fd = open(cdrip.path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
	if (fd < 0)
		return -1;
	flock(fd, LOCK_EX);
	ret = write(fd, &gHdpCommon.quality, 4);
	flock(fd, LOCK_UN);
	close(fd);
	return ret == 4 ? 0 : -1;
}

/* Puts in text the playing time of size bytes of PCM, as HH:MM:SS. */
static void FormatLength(char *text, u_int size)
{
	u_int t = size / CDRIP_BYTES_PER_SEC;

	sprintf(text, "%02d:%02d:%02d", t / 3600, t % 3600 / 60, t % 60);
}

/* Adds the tracks, whose files have the sizes size (0 for a data track), and the album to the jukebox. */
static int AddAlbum(const int *size, int count)
{
	char sql[2048];
	char name[256];
	char importdate[32];
	char length[32];
	char discid[9];
	int date[6];
	int album_no = 0;
	int tracks = 0;
	int total = 0;
	int i;
	char *p;

	/* The folder is .../disc id/YYYYMMDDhhmmss. */
	p = rindex(cdrip.dir, '/');
	bzero(date, sizeof(date));
	sscanf(p + 1, "%4d%2d%2d%2d%2d%2d", &date[0], &date[1], &date[2], &date[3], &date[4], &date[5]);
	sprintf(importdate, "%04d-%02d-%02d %02d:%02d:%02d", date[0], date[1], date[2], date[3], date[4], date[5]);
	while (p > cdrip.dir && p[-1] != '/')
		p--;
	bzero(discid, sizeof(discid));
	strncpy(discid, p, 8);

	if (database_method("scei_jukebox", "BEGIN", 0, 0) != 0)
		goto error;
	for (i = 1; i < 1000; i++) {
		sprintf(name, "%s%d", GetMusicText(MUSIC_TEXT_ALBUM), i);
		sprintf(sql, "format = -1 AND albumname = '%s'", name);
		if (database_method("scei_jukebox", "SELECT", "albumname", sql) == 0)
			break;
	}
	if (database_method("scei_jukebox", "SELECT", "album_no", "format = -1 ORDER BY album_no DESC") > 0) {
		database_getvalue(sql, 16, 0, 0);
		album_no = atoi(sql);
	}
	cdrip.progress = 95;
	for (i = 0; i < count; i++) {
		if (size[i] == 0)
			continue;
		tracks++;
		total += size[i];
		FormatLength(length, size[i]);
		/* songname2 and artistname2 (Shift-JIS) stay empty: the names are converted when they are needed */
		sprintf(sql,
		    "'%s', '%s%d', '%s/track%02d.pcm', '%s', '%d', '%d', '%s', '0', '%s', "
		    "'/opt0/bn/openmg/ripping.tur', '', '', ''",
		    name, GetMusicText(MUSIC_TEXT_TRACK), i + 1, cdrip.dir, i + 1, importdate, i + 1, size[i], length,
		    GetMusicText(MUSIC_TEXT_UNKNOWN));
		if (database_method("scei_jukebox", "INSERT", sql,
		        "albumname, songname, url, importdate, trackno, datasize, length, format, artistname, "
		        "usagerule, albumname2, songname2, artistname2")
		    != 0)
			goto error;
	}
	cdrip.progress = 98;
	FormatLength(length, total);
	sprintf(sql, "'%s', '%s', '%s', '%s', '%d', '%s', '-1', '%d', '%d', '%s', '', ''", name, discid, importdate,
	    cdrip.dir, tracks, length, album_no + 1, total, GetMusicText(MUSIC_TEXT_UNKNOWN));
	if (database_method("scei_jukebox", "INSERT", sql,
	        "albumname, discid, importdate, url, trackno, length, format, album_no, datasize, artistname, "
	        "albumname2, artistname2")
	    != 0)
		goto error;
	if (database_method("scei_jukebox", "COMMIT", 0, 0) != 0)
		goto error;
	if (cdrip.cancel) {
		sprintf(sql, "url LIKE '%s%%'", cdrip.dir);
		database_method("scei_jukebox", "DELETE", 0, sql);
		return -1;
	}
	return 0;

error:
	database_method("scei_jukebox", "ROLLBACK", 0, 0);
	return -1;
}

/* Deletes the folder of the album with its files, and the folder of the disc when it holds no other album. */
static void RemoveFiles(void)
{
	int i;

	for (i = 1; i < 100; i++) {
		sprintf(cdrip.path, "%s/track%02d.pcm", cdrip.dir, i);
		unlink(cdrip.path);
		sprintf(cdrip.path, "%s/dummy%02d.mqt", cdrip.dir, i);
		unlink(cdrip.path);
	}
	sprintf(cdrip.path, "%s/%s", cdrip.dir, "terminate");
	unlink(cdrip.path);
	sprintf(cdrip.path, "%s/%s", cdrip.dir, "bitrate");
	unlink(cdrip.path);
	rmdir(cdrip.dir);
	strcpy(cdrip.path, cdrip.dir);
	*rindex(cdrip.path, '/') = 0;
	rmdir(cdrip.path);
}

/* Rips the audio tracks to cdrip.dir and adds them to the jukebox; play as in CdRippingStart. Returns 0, or -1. */
static int RipDisc(int play)
{
	int size[100];
	int count, total, done;
	int i, fd;

	/* Wait for the CD player to stop. */
	for (i = 0; stats.thread_state != CDP_STATE_STOP; i++) {
		if (i >= 20 || cdrip.cancel)
			return -1;
		usleep(500000);
	}
	cdrip.fd = open("/dev/ps2cdvd", O_RDONLY);
	if (cdrip.fd < 0 || GetTOC_LBA(&cdrip.tochdr, cdrip.toc) != 0)
		return -1;
	count = cdrip.tochdr.cdth_trk1 - cdrip.tochdr.cdth_trk0 + 1;
	for (i = 0; i <= count; i++)
		cdrip.lba[i] = cdrip.toc[i].cdte_addr.lba;
	cdrip.status = 2;
	total = 0;
	for (i = 0; i < count; i++) {
		if (!(cdrip.toc[i].cdte_ctrl & CDROM_DATA_TRACK))
			total += cdrip.lba[i + 1] - cdrip.lba[i];
	}
	if (total == 0)
		return -1;
	cdrip.ra.addr_format = CDROM_LBA;
	cdrip.ra.buf = cdrip.buf;
	done = 0;
	for (i = 0; i < count; i++) {
		size[i] = 0;
		if (cdrip.toc[i].cdte_ctrl & CDROM_DATA_TRACK)
			continue;
		size[i] = RipTrack(i, done, total);
		if (size[i] < 0)
			return -1;
		done += cdrip.lba[i + 1] - cdrip.lba[i];
		if (play && i == 0)
			hdpSetPlayCommand(HDP_CMD_COMPRESS_ALL, 0);
	}
	CdStop();
	cdrip.progress = 92;
	if (play) {
		sprintf(cdrip.path, "%s/%s", cdrip.dir, "terminate");
		fd = open(cdrip.path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
		if (fd >= 0)
			close(fd);
	}
	if (WriteBitrate() != 0)
		return -1;
	for (i = 0; i < count && !play; i++) {
		if (cdrip.cancel || (size[i] != 0 && WriteDummy(i, size[i]) != 0))
			return -1;
	}
	return AddAlbum(size, count);
}

/* The ripping thread. The state is set last: it is what CdRippingCancel waits for. */
static void *CdRippingThread(void *arg)
{
	if (RipDisc((int)arg) == 0) {
		cdrip.progress = 100;
		cdrip.status = 0;
	} else {
		CdStop();
		RemoveFiles();
		cdrip.status = -1;
	}
	return NULL;
}

/*
 * Starts ripping the CD to the folder dir. play is nonzero when the HDD player plays the folder while it is ripped.
 * Returns -1 when a ripping is already running or the thread cannot start.
 */
int CdRippingStart(int mode, char *dir, int play)
{
	pthread_t thread;

	if (cdrip.status == 1 || cdrip.status == 2) {
		return -1;
	}
	cdrip.fd = -1;
	cdrip.mode = mode;
	cdrip.status = 1;
	cdrip.track = 0;
	cdrip.progress = 0;
	cdrip.cancel = 0;
	strcpy(cdrip.dir, dir);
	if (play) {
		strcpy(gHdpCommon.url, dir);
	}
	signal(SIGTERM, (void (*)(int))sighandle);
	LoadMusicTexts(0);
	if (pthread_create(&thread, NULL, CdRippingThread, (void *)play) != 0) {
		RemoveFiles();
		cdrip.status = -1;
		return -1;
	}
	pthread_detach(thread);
	return 0;
}

/* Returns the state of the ripping. */
void CdRippingGetStat(int *status, int *track, int *progress)
{
	*status = cdrip.status;
	*track = cdrip.track;
	*progress = cdrip.progress;
}

/* Cancels the ripping and waits for its end. Returns -1 when none is running. */
int CdRippingCancel(void)
{
	if (cdrip.status != 1 && cdrip.status != 2) {
		return -1;
	}
	cdrip.cancel = 1;
	do {
		usleep(10000);
	} while (cdrip.status == 1 || cdrip.status == 2);
	return 0;
}
