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
#include <sys/stat.h>
#include "cdp_common.h"
#include "hdp_common.h"
#include "libdatabase.h"
#include "musictext.h"

#define CDRIP_BLOCK 32 /* the frames read at a time, as many as cdrip.buf holds */
#define CDRIP_SPEED_FAST 20
#define CDRIP_SPEED_SLOW 2
#define CDRIP_TRIES 4 /* the first one at full speed, the others slow */

/* An audio track before a data track ends with frames in the format of the data, which cannot be read as audio. */
#define CDRIP_DATA_PREGAP (3 * CD_FRAMES)

#define STOP_TRIES 20 /* of 0.5 s, until the CD player has stopped */
#define ALBUM_NAMES_MAX 999
#define DISCID_LEN 8
#define FILE_MODE 0666

/* cdrip.progress at the end of the steps after the reading of the tracks. */
#define PROGRESS_READ 90
#define PROGRESS_STOPPED 92
#define PROGRESS_FILES 95
#define PROGRESS_TRACKS 98
#define PROGRESS_DONE 100

enum {
	CDRIP_FAILED = -1, /* or cancelled */
	CDRIP_DONE = 0,
	CDRIP_STARTED,
	CDRIP_RIPPING,
};

/* The state of the ripping. */
static struct {
	int fd;              /* the drive */
	volatile int status; /* CDRIP_* */
	int track;           /* percent of the current track */
	int progress;        /* percent of the whole job */
	volatile int cancel;
	volatile int reading; /* the thread is in ReadAudio */
	pthread_t thread;
	char dir[1024];
	char path[1100];
	struct cdrom_read_audio ra;
	struct cdrom_tochdr tochdr;
	struct cdrom_tocentry toc[DB_TRACKS_MAX + 1]; /* and the lead-out */
	u_char buf[CDRIP_BLOCK * CD_FRAMESIZE_RAW];
} cdrip;

/* The handler of SIGTERM: asks the ripping to stop. */
static void HandleSigterm(int sig)
{
	cdrip.cancel = 1;
	signal(sig, HandleSigterm);
}

/* Reads the TOC header and the entries of every track and of the lead-out, with the addresses in LBA. */
static int ReadToc(struct cdrom_tochdr *hdr, struct cdrom_tocentry *ent)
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
			return -1;
		}
		n++;
	}
	ent[n].cdte_track = CDROM_LEADOUT;
	ent[n].cdte_format = CDROM_LBA;
	if (ioctl(cdrip.fd, CDROMREADTOCENTRY, &ent[n]) < 0) {
		return -1;
	}
	return 0;
}

/* Reads cdrip.ra. Returns 0, or -1; CdRippingCancel cuts it short. */
static int ReadAudio(void)
{
	int ret;

	cdrip.reading = 1;
	ret = ioctl(cdrip.fd, CDROMREADAUDIO, &cdrip.ra);
	cdrip.reading = 0;
	return ret;
}

/* Slows the drive down and closes it. */
static int CdStop(void)
{
	if (cdrip.fd < 0) {
		return -1;
	}
	if (ioctl(cdrip.fd, CDROM_SELECT_SPEED, CDRIP_SPEED_SLOW) >= 0) {
		cdrip.ra.addr.lba = cdrip.toc[0].cdte_addr.lba;
		cdrip.ra.nframes = CDRIP_BLOCK;
		ReadAudio();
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
		if (ReadAudio() == 0)
			return 0;
		printf("CDROMREADAUDIO error SECTOR = %d LENGTH = %d (try %d)\n", cdrip.ra.addr.lba, cdrip.ra.nframes,
		    i + 1);
		ioctl(cdrip.fd, CDROM_SELECT_SPEED, CDRIP_SPEED_SLOW);
	}
	return -1;
}

/*
 * Reads the audio track n (from 0) to the file fd. done and total are the frames ripped before it and those of all the
 * audio tracks. Returns the bytes of the file, or -1.
 */
static int ReadTrack(int fd, int n, int done, int total)
{
	int start = cdrip.toc[n].cdte_addr.lba;
	int end = cdrip.toc[n + 1].cdte_addr.lba;
	int before_data = (stats.disc_type == CDP_DISC_PSCDDA || stats.disc_type == CDP_DISC_PS2CDDA)
	    && (cdrip.toc[n + 1].cdte_ctrl & CDROM_DATA_TRACK);
	int last = 0; /* the block being read is the last with audio */
	int lba, frames, bytes, pregap;

	for (lba = start; lba < end && !last; lba += frames) {
		pregap = before_data && lba >= end - CDRIP_DATA_PREGAP;
		frames = end - lba < CDRIP_BLOCK ? end - lba : CDRIP_BLOCK;
		cdrip.ra.addr.lba = lba;
		cdrip.ra.nframes = frames;
		while (frames > 0 && ReadBlock(pregap ? 1 : CDRIP_TRIES) != 0) {
			if (!pregap || cdrip.cancel)
				return -1;
			/* The audio ends inside the block: look for its last frame. */
			last = 1;
			cdrip.ra.nframes = --frames;
		}
		bytes = frames * CD_FRAMESIZE_RAW;
		if (write(fd, cdrip.buf, bytes) != bytes)
			return -1;
		cdrip.track = (lba + frames - start) * 100 / (end - start);
		cdrip.progress = (u_int)((done + lba + frames - start) * PROGRESS_READ) / total;
	}
	return (lba - start) * CD_FRAMESIZE_RAW;
}

/* Rips the audio track n (from 0) to its PCM file; done, total and the value returned as in ReadTrack. */
static int RipTrack(int n, int done, int total)
{
	int fd, size;

	sprintf(cdrip.path, "%s/track%02d.pcm", cdrip.dir, n + 1);
	fd = open(cdrip.path, O_WRONLY | O_CREAT | O_TRUNC, FILE_MODE);
	if (fd < 0) {
		printf("file create error:%s\n", cdrip.path);
		return -1;
	}
	ioctl(cdrip.fd, CDROM_SELECT_SPEED, CDRIP_SPEED_FAST);
	size = ReadTrack(fd, n, done, total);
	close(fd);
	return size;
}

/* Writes the file that keeps the space of the compressed track n (from 0), PCM_PER_COMPRESSED times smaller than the PCM file. */
static int WriteDummy(int n, int size)
{
	int rest, len, fd;

	sprintf(cdrip.path, "%s/dummy%02d.mqt", cdrip.dir, n + 1);
	fd = open(cdrip.path, O_WRONLY | O_CREAT | O_TRUNC, FILE_MODE);
	if (fd < 0)
		return -1;
	for (rest = size / PCM_PER_COMPRESSED; rest > 0; rest -= len) {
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
	fd = open(cdrip.path, O_WRONLY | O_CREAT | O_TRUNC, FILE_MODE);
	if (fd < 0)
		return -1;
	flock(fd, LOCK_EX);
	ret = write(fd, &gHdpCommon.quality, sizeof(gHdpCommon.quality));
	flock(fd, LOCK_UN);
	close(fd);
	return ret == sizeof(gHdpCommon.quality) ? 0 : -1;
}

/* An album, for the rows of the jukebox. */
typedef struct {
	char name[256];
	char discid[DISCID_LEN + 1];
	char importdate[32];
	int tracks;
	int size; /* of its files */
} ALBUM;

/* Takes the disc id and the date of the album from its folder, .../disc id/YYYYMMDDhhmmss. */
static void ReadFolderName(ALBUM *album)
{
	int year = 0, month = 0, day = 0, hour = 0, min = 0, sec = 0;
	char *p = rindex(cdrip.dir, '/');

	sscanf(p + 1, "%4d%2d%2d%2d%2d%2d", &year, &month, &day, &hour, &min, &sec);
	sprintf(album->importdate, "%04d-%02d-%02d %02d:%02d:%02d", year, month, day, hour, min, sec);
	while (p > cdrip.dir && p[-1] != '/')
		p--;
	bzero(album->discid, sizeof(album->discid));
	strncpy(album->discid, p, DISCID_LEN);
}

/* Gives the album the first name with a number that no album has. */
static void SetAlbumName(ALBUM *album)
{
	char condition[320];
	int i;

	for (i = 1; i <= ALBUM_NAMES_MAX; i++) {
		sprintf(album->name, "%s%d", GetMusicText(MUSIC_TEXT_ALBUM), i);
		sprintf(condition, "format = -1 AND albumname = '%s'", album->name);
		if (database_method("scei_jukebox", "SELECT", "albumname", condition) == 0)
			break;
	}
}

/* The highest number of an album of the jukebox. */
static int GetLastAlbumNo(void)
{
	char value[16];

	if (database_method("scei_jukebox", "SELECT", "album_no", "format = -1 ORDER BY album_no DESC LIMIT 1") <= 0)
		return 0;
	database_getvalue(value, sizeof(value), 0, 0);
	return atoi(value);
}

/* Adds the track n (from 0) of the album, whose file has size bytes. Returns 0, or -1. */
static int InsertTrack(const ALBUM *album, int n, int size)
{
	char values[2048];
	char length[32];

	FormatLength(length, size);
	/* songname2 and artistname2 (Shift-JIS) stay empty: the names are converted when they are needed */
	sprintf(values, "'%s', '%s%d', '%s/track%02d.pcm', '%s', '%d', '%d', '%s', '0', '%s', '%s', '', '', ''",
	    album->name, GetMusicText(MUSIC_TEXT_TRACK), n + 1, cdrip.dir, n + 1, album->importdate, n + 1, size,
	    length, GetMusicText(MUSIC_TEXT_UNKNOWN), RIPPING_USAGE_RULE);
	return database_method("scei_jukebox", "INSERT", values,
	    "albumname, songname, url, importdate, trackno, datasize, length, format, artistname, "
	    "usagerule, albumname2, songname2, artistname2");
}

/* Adds the entry of the album with the number album_no. Returns 0, or -1. */
static int InsertAlbum(const ALBUM *album, int album_no)
{
	char values[2048];
	char length[32];

	FormatLength(length, album->size);
	sprintf(values, "'%s', '%s', '%s', '%s', '%d', '%s', '-1', '%d', '%d', '%s', '', ''", album->name,
	    album->discid, album->importdate, cdrip.dir, album->tracks, length, album_no, album->size,
	    GetMusicText(MUSIC_TEXT_UNKNOWN));
	return database_method("scei_jukebox", "INSERT", values,
	    "albumname, discid, importdate, url, trackno, length, format, album_no, datasize, artistname, "
	    "albumname2, artistname2");
}

/* Adds the tracks, whose files have the sizes size, and the album. Returns 0, or -1. */
static int InsertRows(const int *size, int count)
{
	ALBUM album;
	int album_no, i;

	ReadFolderName(&album);
	SetAlbumName(&album);
	album_no = GetLastAlbumNo() + 1;
	album.tracks = 0;
	album.size = 0;
	cdrip.progress = PROGRESS_FILES;
	for (i = 0; i < count; i++) {
		if (size[i] == 0)
			continue;
		album.tracks++;
		album.size += size[i];
		if (InsertTrack(&album, i, size[i]) != 0)
			return -1;
	}
	cdrip.progress = PROGRESS_TRACKS;
	return InsertAlbum(&album, album_no);
}

/* Adds the tracks, whose files have the sizes size (0 for a data track), and the album to the jukebox. */
static int AddAlbum(const int *size, int count)
{
	char condition[1100];

	if (database_method("scei_jukebox", "BEGIN", NULL, NULL) != 0 || InsertRows(size, count) != 0
	    || database_method("scei_jukebox", "COMMIT", NULL, NULL) != 0) {
		database_method("scei_jukebox", "ROLLBACK", NULL, NULL);
		return -1;
	}
	if (cdrip.cancel) {
		sprintf(condition, "url LIKE '%s%%'", cdrip.dir);
		database_method("scei_jukebox", "DELETE", NULL, condition);
		return -1;
	}
	return 0;
}

/* Rips the audio tracks to cdrip.dir and adds them to the jukebox. Returns 0, or -1. */
static int RipDisc(void)
{
	int size[DB_TRACKS_MAX];
	int count, total, done;
	int i;

	/* Wait for the CD player to stop. */
	for (i = 0; stats.thread_state != CDP_STATE_STOP; i++) {
		if (i >= STOP_TRIES || cdrip.cancel)
			return -1;
		usleep(500000);
	}
	cdrip.fd = open("/dev/ps2cdvd", O_RDONLY);
	if (cdrip.fd < 0 || ReadToc(&cdrip.tochdr, cdrip.toc) != 0)
		return -1;
	count = cdrip.tochdr.cdth_trk1 - cdrip.tochdr.cdth_trk0 + 1;
	cdrip.status = CDRIP_RIPPING;
	total = 0;
	for (i = 0; i < count; i++) {
		if (!(cdrip.toc[i].cdte_ctrl & CDROM_DATA_TRACK))
			total += cdrip.toc[i + 1].cdte_addr.lba - cdrip.toc[i].cdte_addr.lba;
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
		done += cdrip.toc[i + 1].cdte_addr.lba - cdrip.toc[i].cdte_addr.lba;
	}
	CdStop();
	cdrip.progress = PROGRESS_STOPPED;
	if (WriteBitrate() != 0)
		return -1;
	for (i = 0; i < count; i++) {
		if (cdrip.cancel || (size[i] != 0 && WriteDummy(i, size[i]) != 0))
			return -1;
	}
	return AddAlbum(size, count);
}

/* The ripping thread. The state is set last: it is what CdRippingCancel waits for. */
static void *CdRippingThread(void *arg)
{
	if (RipDisc() == 0) {
		cdrip.progress = PROGRESS_DONE;
		cdrip.status = CDRIP_DONE;
	} else {
		CdStop();
		DeleteAlbumFolder(cdrip.dir);
		cdrip.status = CDRIP_FAILED;
	}
	return NULL;
}

/*
 * Starts ripping the CD to the folder dir, which it creates in the one of the disc. Returns -1 when a ripping is
 * already running or the thread cannot start.
 */
int CdRippingStart(char *dir)
{
	if (CdRippingActive()) {
		return -1;
	}
	cdrip.fd = -1;
	cdrip.status = CDRIP_STARTED;
	cdrip.track = 0;
	cdrip.progress = 0;
	cdrip.cancel = 0;
	strcpy(cdrip.dir, dir);
	*rindex(cdrip.dir, '/') = 0;
	mkdir(cdrip.dir, 0755);
	strcpy(cdrip.dir, dir);
	mkdir(cdrip.dir, 0755);
	signal(SIGTERM, HandleSigterm);
	if (pthread_create(&cdrip.thread, NULL, CdRippingThread, NULL) != 0) {
		DeleteAlbumFolder(cdrip.dir);
		cdrip.status = CDRIP_FAILED;
		return -1;
	}
	pthread_detach(cdrip.thread);
	return 0;
}

/* Whether a ripping is running. */
int CdRippingActive(void)
{
	return cdrip.status == CDRIP_STARTED || cdrip.status == CDRIP_RIPPING;
}

/* Returns the state of the ripping: below 0 when it failed; progress is 100 when it is complete. */
void CdRippingGetStat(int *status, int *track, int *progress)
{
	*status = cdrip.status;
	*track = cdrip.track;
	*progress = cdrip.progress;
}

/*
 * Cancels the ripping and waits for its end. Returns -1 when none is running. The driver tries many times what it
 * cannot read, which may take minutes: a signal makes it give up after the current try.
 */
int CdRippingCancel(void)
{
	if (!CdRippingActive()) {
		return -1;
	}
	cdrip.cancel = 1;
	do {
		if (cdrip.reading)
			pthread_kill(cdrip.thread, SIGTERM);
		usleep(10000);
	} while (CdRippingActive());
	return 0;
}
