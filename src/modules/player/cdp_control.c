/*
 * The CD drive functions of the player, after the libcdvd functions of the same names: the TOC read through
 * the ps2cdvd driver and the conversions between sector numbers and positions.
 */

#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include "cdp_common.h"

/*
 * Reads the TOC of the disc into toc (1024 bytes) in the layout of sceCdGetToc: 10-byte entries, the points
 * 0xA0 (first track), 0xA1 (last track) and 0xA2 (lead-out) first, then one entry per track. Returns 1, or 0
 * on an error.
 */
int _sceCdGetToc(char *toc)
{
	int i, n;

	stats.fd = open("/dev/ps2cdvd", O_RDONLY);
	if (stats.fd < 0) {
		perror("open");
		return 0;
	}
	if (ioctl(stats.fd, CDROMREADTOCHDR, &stats.tochdr) < 0) {
		perror("tocheader");
		goto error;
	}
	if (stats.tochdr.cdth_trk0 == 0 || stats.tochdr.cdth_trk1 < stats.tochdr.cdth_trk0
	    || stats.tochdr.cdth_trk1 > 100) {
		printf("+++ unknown error START %d END %d\n", stats.tochdr.cdth_trk0, stats.tochdr.cdth_trk1);
		goto error;
	}
	n = 0;
	for (i = stats.tochdr.cdth_trk0; i <= stats.tochdr.cdth_trk1; i++) {
		stats.tocentry[n].cdte_track = i;
		stats.tocentry[n].cdte_format = CDROM_MSF;
		if (ioctl(stats.fd, CDROMREADTOCENTRY, &stats.tocentry[n]) < 0) {
			printf("IOCTL error = %d trk\n", i);
			perror("tocentry");
			goto error;
		}
		n++;
	}
	stats.tocentry[n].cdte_track = CDROM_LEADOUT;
	stats.tocentry[n].cdte_format = CDROM_MSF;
	if (ioctl(stats.fd, CDROMREADTOCENTRY, &stats.tocentry[n]) < 0) {
		perror("leadout:");
		goto error;
	}
	close(stats.fd);
	stats.fd = -1;

	memset(toc, 0, 1024);
	toc[2] = 0xA0;
	toc[7] = stats.tochdr.cdth_trk0;
	toc[12] = 0xA1;
	toc[17] = stats.tochdr.cdth_trk1;
	toc[22] = 0xA2;
	toc[27] = stats.tocentry[n].cdte_addr.msf.minute;
	toc[28] = stats.tocentry[n].cdte_addr.msf.second;
	toc[29] = stats.tocentry[n].cdte_addr.msf.frame;
	for (i = stats.tochdr.cdth_trk0, n = 0; i <= stats.tochdr.cdth_trk1; i++, n++) {
		toc[n * 10 + 30] = stats.tocentry[n].cdte_ctrl << 4 | stats.tocentry[n].cdte_adr;
		toc[n * 10 + 32] = itob(stats.tocentry[n].cdte_track);
		toc[n * 10 + 37] = itob(stats.tocentry[n].cdte_addr.msf.minute);
		toc[n * 10 + 38] = itob(stats.tocentry[n].cdte_addr.msf.second);
		toc[n * 10 + 39] = itob(stats.tocentry[n].cdte_addr.msf.frame);
	}
	return 1;

error:
	close(stats.fd);
	stats.fd = -1;
	return 0;
}

/* Converts a sector number into the BCD minute, second and frame at 9, 10 and 11 of p. */
int _sceCdIntToPos(int i, u_char *p)
{
	int minute, second, frame;

	i += CD_MSF_OFFSET;
	second = i / CD_FRAMES;
	frame = i % CD_FRAMES;
	p[11] = itob(frame);
	minute = second / CD_SECS;
	second %= 60;
	p[10] = itob(second);
	p[9] = itob(minute);
	return 1;
}

/* Converts a BCD position into a sector number. */
int _sceCdPosToInt(u_char track, u_char minute, u_char second, u_char frame)
{
	return (btoi(minute) * CD_SECS + btoi(second)) * CD_FRAMES + btoi(frame) - CD_MSF_OFFSET;
}

int _sceCdTrayReq(int mode)
{
	return 0;
}
