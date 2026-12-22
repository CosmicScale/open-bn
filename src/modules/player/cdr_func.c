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

/* The bytes of a second of CD audio: 44.1 kHz, 16-bit stereo. */
#define CDRIP_BYTES_PER_SEC (CD_FRAMES * CD_FRAMESIZE_RAW)

CDRIP cdrip;
static pthread_t cdripping;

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
	if (ioctl(cdrip.fd, CDROM_SELECT_SPEED, 2) >= 0) {
		cdrip.ra.addr.lba = cdrip.lba[0];
		cdrip.ra.nframes = 32;
		ioctl(cdrip.fd, CDROMREADAUDIO, &cdrip.ra);
	}
	close(cdrip.fd);
	cdrip.fd = -1;
	return 0;
}

/*
 * The ripping thread: rips the audio tracks to cdrip.dir and adds them to the jukebox. arg is nonzero when the HDD
 * player plays the tracks while they are ripped.
 */
int CdRippingThread(void *arg)
{
	static int iPcmFd = -1;
	static int iTrkCount;
	static int iEntryCount;
	static int start;
	static int end;
	static int r;
	static int retry = 1;
	static int err = 0;
	static int iTotalSector;
	static int iRipSector;
	static int retcode;
	char num[5];
	char discid[9];
	int date[6];
	char sql[2048];
	char name[256];
	char dummy[1024];
	int tracks, total;
	u_int size, rest, len, t, sec;
	int h, m, s, n, i;
	int ret, ofs, bytes, frames;
	char *p;

	i = 0;
	while (i < 20) {
		if (stats.thread_state != CDP_STATE_STOP) {
			usleep(500000);
			i++;
		} else {
			break;
		}
	}
	if (i >= 20) {
		retcode = -1;
		goto out;
	}
	cdrip.fd = open("/dev/ps2cdvd", O_RDONLY);
	if (cdrip.fd < 0) {
		retcode = -1;
		goto out;
	}
	if (cdrip.status != 1) {
		CdStop();
		retcode = -254;
		goto out;
	}
	if (cdrip.cancel) {
		cdrip.status = 0;
		CdStop();
		retcode = -255;
		goto out;
	}
	if (GetTOC_LBA(&cdrip.tochdr, cdrip.toc) != 0) {
		CdStop();
		retcode = -1;
		goto out;
	}
	if (cdrip.cancel) {
		cdrip.status = 0;
		CdStop();
		retcode = -255;
		goto out;
	}
	err = ioctl(cdrip.fd, CDROM_SELECT_SPEED, 20);
	iEntryCount = 0;
	for (iTrkCount = cdrip.tochdr.cdth_trk0; iTrkCount <= cdrip.tochdr.cdth_trk1 + 1; iTrkCount++) {
		cdrip.lba[iEntryCount] = cdrip.toc[iEntryCount].cdte_addr.lba;
		iEntryCount++;
	}
	if (cdrip.status == 1) {
		cdrip.status = 2;
	}
	iEntryCount = 0;
	iTotalSector = 0;
	for (iTrkCount = cdrip.tochdr.cdth_trk0; iTrkCount <= cdrip.tochdr.cdth_trk1; iTrkCount++) {
		if (!(cdrip.toc[iEntryCount].cdte_ctrl & CDROM_DATA_TRACK)) {
			iTotalSector += cdrip.lba[iEntryCount + 1] - cdrip.lba[iEntryCount];
		}
		iEntryCount++;
	}
	if (iTotalSector == 0) {
		cdrip.status = 0;
		if (cdrip.fd > 0) {
			CdStop();
		}
		retcode = -255;
		goto out;
	}
	cdrip.ra.addr_format = CDROM_LBA;
	cdrip.ra.buf = cdrip.buf;
	iEntryCount = 0;
	iRipSector = 0;
	cdrip.progress = 0;
	for (iTrkCount = cdrip.tochdr.cdth_trk0; iTrkCount <= cdrip.tochdr.cdth_trk1; iTrkCount++) {
		if (cdrip.cancel) {
			cdrip.status = 0;
			if (cdrip.fd > 0) {
				CdStop();
			}
			if (iPcmFd > 0) {
				close(iPcmFd);
				iPcmFd = -1;
			}
			retcode = -255;
			goto out;
		}
		if (cdrip.toc[iEntryCount].cdte_ctrl & CDROM_DATA_TRACK) {
			iEntryCount++;
			continue;
		}
		start = cdrip.lba[iEntryCount];
		end = cdrip.lba[iEntryCount + 1];
		sprintf(cdrip.path, "%s/track%02d.pcm", cdrip.dir, iEntryCount + 1);
		iPcmFd = open(cdrip.path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
		if (iPcmFd < 0) {
			printf("file create error:%s\n", cdrip.path);
			retcode = -255;
			goto out;
		}
		cdrip.ra.addr.lba = start;
		cdrip.ra.nframes = (end - start) % 32;
		n = cdrip.ra.nframes;
		ofs = 0;
		while (cdrip.ra.addr.lba < end) {
			ret = -255;
read:
			if (cdrip.cancel) {
				cdrip.status = 0;
				if (cdrip.fd > 0) {
					CdStop();
				}
				if (iPcmFd > 0) {
					close(iPcmFd);
					iPcmFd = -1;
				}
				retcode = ret;
				goto out;
			}
			for (r = 0; r < retry; r++) {
				err = ioctl(cdrip.fd, CDROMREADAUDIO, &cdrip.ra);
				if (err == 0) {
					break;
				}
				if (cdrip.cancel) {
					cdrip.status = 0;
					CdStop();
					retcode = -255;
					goto out;
				}
				ioctl(cdrip.fd, CDROM_SELECT_SPEED, 2);
				printf("CDROMREADAUDIO error:%d(retry=%d)\n", err, r);
			}
			if (err == 0) {
				bytes = n * CD_FRAMESIZE_RAW;
				if (write(iPcmFd, cdrip.buf + ofs * CD_FRAMESIZE_RAW, bytes) != bytes) {
					cdrip.status = 0;
					CdStop();
					retcode = -255;
					goto out;
				}
				frames = cdrip.ra.nframes;
				cdrip.ra.addr.lba += frames;
			} else {
				printf("CDROMREADAUDIO error SECTOR = %d LENGTH = %d\n", cdrip.ra.addr.lba,
				    cdrip.ra.nframes);
				if ((stats.disc_type == CDP_DISC_PSCDDA || stats.disc_type == CDP_DISC_PS2CDDA)
				    && (cdrip.toc[iEntryCount + 1].cdte_ctrl & CDROM_DATA_TRACK)) {
					if (--cdrip.ra.nframes > 0) {
						goto read;
					}
					break;
				}
				retcode = ret;
				goto out;
			}
			iRipSector += cdrip.ra.nframes;
			cdrip.ra.nframes = 32;
			n = 32;
			cdrip.track = (cdrip.ra.addr.lba - start) * 100 / (end - start);
			cdrip.progress = (u_int)(iRipSector * 90) / iTotalSector;
		}
		close(iPcmFd);
		iPcmFd = -1;
		iEntryCount++;
		if (arg && iTrkCount == cdrip.tochdr.cdth_trk0) {
			hdpSetPlayCommand(HDP_CMD_COMPRESS_ALL, 0);
		}
	}
	if (cdrip.fd > 0) {
		CdStop();
	}
	cdrip.progress = 92;
	if (arg) {
		sprintf(cdrip.path, "%s/%s", cdrip.dir, "terminate");
		iPcmFd = open(cdrip.path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
		close(iPcmFd);
	}
	sprintf(cdrip.path, "%s/%s", cdrip.dir, "bitrate");
	iPcmFd = open(cdrip.path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
	flock(iPcmFd, LOCK_EX);
	total = 0;
	write(iPcmFd, &gHdpCommon.quality, 4);
	flock(iPcmFd, LOCK_UN);
	close(iPcmFd);
	iEntryCount = 0;
	p = rindex(cdrip.dir, '/') + 1;
	bzero(num, sizeof(num));
	strncpy(num, p, 4);
	date[0] = atoi(num);
	bzero(num, sizeof(num));
	strncpy(num, p + 4, 2);
	date[1] = atoi(num);
	bzero(num, sizeof(num));
	strncpy(num, p + 6, 2);
	date[2] = atoi(num);
	bzero(num, sizeof(num));
	strncpy(num, p + 8, 2);
	date[3] = atoi(num);
	bzero(num, sizeof(num));
	strncpy(num, p + 10, 2);
	date[4] = atoi(num);
	bzero(num, sizeof(num));
	strncpy(num, p + 12, 2);
	date[5] = atoi(num);
	database_method("scei_jukebox", "BEGIN", 0, 0);
	for (iTrkCount = 1; iTrkCount < 1000; iTrkCount++) {
		bzero(name, sizeof(name));
		sprintf(name, "%s%d", "\xe3\x82\xa2\xe3\x83\xab\xe3\x83\x90\xe3\x83\xa0", iTrkCount);
		sprintf(sql, "format = -1 AND albumname = '%s'", name);
		r = database_method("scei_jukebox", "SELECT", "albumname", sql);
		if (r == 0) {
			break;
		}
	}
	r = database_method("scei_jukebox", "SELECT", "album_no", "format = -1 ORDER BY album_no DESC");
	if (r > 0) {
		database_getvalue(sql, 16, 0, 0);
		r = atoi(sql);
	}
	cdrip.progress = 95;
	tracks = 0;
	for (iTrkCount = cdrip.tochdr.cdth_trk0; iTrkCount <= cdrip.tochdr.cdth_trk1; iTrkCount++) {
		if (cdrip.toc[iEntryCount].cdte_ctrl & CDROM_DATA_TRACK) {
			iEntryCount++;
			continue;
		}
		tracks++;
		sprintf(cdrip.path, "%s/track%02d.pcm", cdrip.dir, iEntryCount + 1);
		iPcmFd = open(cdrip.path, O_RDONLY, 0666);
		size = lseek(iPcmFd, 0, SEEK_END);
		total += size;
		close(iPcmFd);
		if (!arg) {
			sprintf(dummy, "%s/dummy%02d.mqt", cdrip.dir, iEntryCount + 1);
			iPcmFd = open(dummy, O_WRONLY | O_CREAT | O_TRUNC, 0666);
			if (iPcmFd) {
				for (rest = size / 10; (int)rest > 0; rest -= len) {
					len = rest < sizeof(cdrip.buf) ? rest : sizeof(cdrip.buf);
					if (write(iPcmFd, cdrip.buf, len) != len) {
						retcode = -255;
						goto out;
					}
				}
				close(iPcmFd);
			}
		}
		iPcmFd = -1;
		t = size / CDRIP_BYTES_PER_SEC;
		h = t / 3600;
		m = (t - h * 60) / 60; /* NOTE: bug: subtracts the hours as minutes */
		s = t - m * 60 - h * 3600;
		sprintf(sql,
		    "'%s', '%s%d', '%s', '%04d-%02d-%02d %02d:%02d:%02d', '%d', '%d', '%02d:%02d:%02d', '0', '%s', "
		    "'/opt0/bn/openmg/ripping.tur', '', '%s%d', '%s'",
		    name, "\xe3\x83\x88\xe3\x83\xa9\xe3\x83\x83\xe3\x82\xaf", iEntryCount + 1, cdrip.path, date[0],
		    date[1], date[2], date[3], date[4], date[5], iEntryCount + 1, size, h, m, s,
		    "\xe4\xb8\x8d\xe6\x98\x8e",
		    "\x83g\x83\x89\x83"
		    "b\x83N",
		    iEntryCount + 1, "\x95s\x96\xbe");
		database_method("scei_jukebox", "INSERT", sql,
		    "albumname, songname, url, importdate, trackno, datasize, length, format, artistname, "
		    "usagerule, albumname2, songname2, artistname2");
		iEntryCount++;
	}
	sec = (u_int)total / CDRIP_BYTES_PER_SEC;
	h = (int)sec / 3600;
	m = (sec - h * 3600) / 60;
	s = sec - m * 60 - h * 3600;
	cdrip.progress = 98;
	p = rindex(cdrip.dir, '/');
	p = rindex(p - 1, '/') + 1;
	bzero(discid, sizeof(discid));
	strncpy(discid, p, 8);
	sprintf(sql,
	    "'%s', '%s', '%04d-%02d-%02d %02d:%02d:%02d', '%s', '%d', '%02d:%02d:%02d', '-1', '%d', '%d', '%s', '', "
	    "'%s'",
	    name, discid, date[0], date[1], date[2], date[3], date[4], date[5], cdrip.dir, tracks, h, m, s, r + 1,
	    total, "\xe4\xb8\x8d\xe6\x98\x8e", "\x95s\x96\xbe");
	database_method("scei_jukebox", "INSERT", sql,
	    "albumname, discid, importdate, url, trackno, length, format, album_no, datasize, artistname, "
	    "albumname2, artistname2");
	database_method("scei_jukebox", "COMMIT", 0, 0);
	if (cdrip.cancel == 0) {
		cdrip.status = 0;
		cdrip.progress = 100;
		return 0;
	}
	sprintf(sql, "album_no = %d\n", r + 1);
	database_method("scei_jukebox", "DELETE", 0, sql);
	cdrip.status = 0;
	retcode = -255;
out:
	if (iPcmFd != -1) {
		close(iPcmFd);
	}
	CdStop();
	for (iTrkCount = cdrip.tochdr.cdth_trk0; iTrkCount <= cdrip.tochdr.cdth_trk1; iTrkCount++) {
		sprintf(cdrip.path, "%s/track%02d.pcm", cdrip.dir, iTrkCount);
		unlink(cdrip.path);
		sprintf(cdrip.path, "%s/dummy%02d.mqt", cdrip.dir, iTrkCount);
		unlink(cdrip.path);
	}
	sprintf(cdrip.path, "%s/%s", cdrip.dir, "terminate");
	unlink(cdrip.path);
	rmdir(cdrip.dir);
	cdrip.status = -1;
	return retcode;
}

/* Set while a ripping started by CdRippingStart has not been reported finished. */
static int cdripstart = 0;

/*
 * Starts ripping the CD to the folder dir. play is nonzero when the HDD player plays the folder while it is ripped.
 * Returns -1 when a ripping is already running.
 */
int CdRippingStart(int mode, char *dir, int play)
{
	if (cdrip.status == 1 || cdrip.status == 2) {
		return -1;
	}
	cdrip.mode = mode;
	cdrip.status = 1;
	cdrip.track = 0;
	cdrip.progress = 0;
	cdrip.cancel = 0;
	strcpy(cdrip.dir, dir);
	cdripstart = 1;
	if (play) {
		strcpy(gHdpCommon.url, dir);
	}
	signal(SIGTERM, (void (*)(int))sighandle);
	return pthread_create(&cdripping, NULL, (void *(*)(void *))CdRippingThread, (void *)play);
}

/* Returns the state of the ripping; joins the thread once it has finished. */
void CdRippingGetStat(int *status, int *track, int *progress)
{
	void *ret;

	*status = cdrip.status;
	*track = cdrip.track;
	*progress = cdrip.progress;
	if (cdrip.progress == 100 && cdripstart) {
		cdripstart = 0;
		pthread_join(cdripping, &ret);
	}
}

/* Cancels the ripping and waits for the thread to end. */
int CdRippingCancel(void)
{
	void *ret;

	if (cdrip.status == 0) {
		return -1;
	}
	do {
		if (cdrip.cancel == 0) {
			cdrip.cancel = 1;
		}
		usleep(10000);
	} while (cdrip.status != 0 && cdrip.status != -1);
	cdrip.cancel = 0;
	pthread_join(cdripping, &ret);
	cdripstart = 0;
	return 0;
}
