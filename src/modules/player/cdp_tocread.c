/*
 * Reading of the TOC of the disc: the track table, the play list made from it (in order or shuffled) and the
 * CDDB disc id.
 */

#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "cdp_common.h"

/* Copies the TOC read from the disc to toc; returns 0 when there is no disc. */
int cdpGetTOC(char *toc)
{
	if (stats.track_count <= 0) {
		return 0;
	}
	memcpy(toc, stats.rawtoc, sizeof(stats.rawtoc));
	return 1;
}

/* Fills the play list with the audio tracks in a random order, different from the order it had before. */
int SetTocToPlayListOfShuffle(void)
{
	int list[256];
	int rest[256];
	int old[256];
	time_t t;
	struct tm *tm;
	int i, j, k, n, tmp;

	time(&t);
	tm = localtime(&t);
	i = tm->tm_mon + 1;
	i <<= 5;
	i |= tm->tm_mday;
	i <<= 5;
	i |= tm->tm_hour;
	i <<= 6;
	i |= tm->tm_min;
	i <<= 6;
	i |= tm->tm_sec;
	srand(i);
	memcpy(old, stats.list, sizeof(old));
	memset(list, 0, sizeof(list));
	j = 0;
	for (i = 0; i < stats.track_count; i++) {
		if (!(stats.toc[i].ctrl[0] & CDP_CTRL_DATA)) {
			list[j] = btoi(stats.toc[i].pos[0]);
			j++;
			stats.list_count = j;
		}
	}
	switch (stats.list_count) {
	case 1:
		memcpy(stats.list, list, sizeof(list));
		return 0;
	case 2:
		memcpy(stats.list, list, sizeof(list));
		if (memcmp(stats.list, old, sizeof(old)) == 0) {
			tmp = stats.list[0];
			stats.list[0] = stats.list[1];
			stats.list[1] = tmp;
		}
		return 0;
	}
	do {
		memcpy(rest, list, sizeof(rest));
		memset(stats.list, 0, sizeof(stats.list));
		n = stats.list_count;
		for (i = 0; i < stats.list_count; i++) {
			k = rand() % n;
			stats.list[i] = rest[k];
			for (j = k; j < n; j++) {
				rest[j] = rest[j + 1];
			}
			n--;
		}
	} while (memcmp(stats.list, list, sizeof(list)) == 0 || memcmp(stats.list, old, sizeof(old)) == 0);
	return 0;
}

/* Fills the play list with the audio tracks in the order of the TOC. */
int SetTocToPlayList(void)
{
	int i, n;

	n = 0;
	for (i = 0; stats.toc_count > i; i++) {
		if (!(stats.toc[i].ctrl[0] & CDP_CTRL_DATA)) {
			stats.list[n] = btoi(stats.toc[i].pos[0]);
			n++;
			stats.list_count = n;
		}
	}
	stats.track_count = stats.toc_count;
	stats.unk_0BDC = 1;
	return 0;
}

/* The sum of the decimal digits of n. */
static int cddb_sum(u_int n)
{
	int ret;

	ret = 0;
	while (n > 0) {
		ret += n % 10;
		n /= 10;
	}
	return ret;
}

/* Computes the CDDB disc id of the disc and writes it in hexadecimal to stats.discid. */
static u_int cddbCalcDiscID(void)
{
	u_int frames[100];
	u_int n, t, id;
	int i;

	for (i = 0; i < stats.track_count; i++) {
		frames[i] = btoi(stats.toc[i].pos[1]) * (CD_SECS * CD_FRAMES) + btoi(stats.toc[i].pos[2]) * CD_FRAMES
		    + btoi(stats.toc[i].pos[3]);
	}
	frames[i] = stats.lead_out;
	n = 0;
	for (i = 0; i < stats.track_count; i++) {
		n += cddb_sum(frames[i] / CD_FRAMES);
	}
	t = frames[i] / CD_FRAMES - frames[0] / CD_FRAMES;
	id = (n % 0xFF) << 24 | t << 8 | stats.track_count;
	sprintf(stats.discid, "%08x", id);
	return id;
}

/*
 * Reads the TOC of the disc and builds the track table, the play list and the disc id from it. type is the kind of
 * disc. Returns 0 when the TOC could not be read.
 */
int TocRead(int type)
{
	static CDP_TRACK TocLeadOut;
	time_t t;
	u_char *p;
	int ret, first, last, i, n;
	u_int len;

	first = 0;
	last = 0;
	stats.toc_count = 0;
	stats.lead_out = 0;
	stats.track_count = -1;
	time(&t);
	srand(localtime(&t)->tm_min);
	ret = _sceCdGetToc((char *)stats.rawtoc);
	if (ret == 0) {
		return 0;
	}
	p = stats.rawtoc;
	for (i = 0; i < 102; i++) {
		switch (p[2]) {
		case 0xA0:
			first = p[7];
			break;
		case 0xA1:
			last = p[7];
			break;
		case 0xA2:
			TocLeadOut.pos[1] = p[7];
			TocLeadOut.pos[2] = p[8];
			TocLeadOut.pos[3] = p[9];
			stats.lead_out =
			    (TocLeadOut.pos[1] * CD_SECS + TocLeadOut.pos[2]) * CD_FRAMES + TocLeadOut.pos[3];
			break;
		default:
			if (btoi(p[2]) >= 1 && btoi(p[2]) <= 99) {
				stats.toc[stats.toc_count].ctrl[0] = p[0] & 0xF0;
				stats.toc[stats.toc_count].pos[0] = p[2];
				stats.toc[stats.toc_count].pos[1] = p[7];
				stats.toc[stats.toc_count].pos[2] = p[8];
				stats.toc[stats.toc_count].pos[3] = p[9];
				stats.toc_count++;
			}
			break;
		}
		p += 10;
	}
	if (first != 0 && last != 0) {
		for (i = 0; i < stats.toc_count - 1; i++) {
			len = btoi(stats.toc[i + 1].pos[1]) * (CD_SECS * CD_FRAMES)
			    + btoi(stats.toc[i + 1].pos[2]) * CD_FRAMES + btoi(stats.toc[i + 1].pos[3])
			    - (btoi(stats.toc[i].pos[1]) * (CD_SECS * CD_FRAMES) + btoi(stats.toc[i].pos[2]) * CD_FRAMES
			        + btoi(stats.toc[i].pos[3]));
			stats.toc[i].rel[0] = stats.toc[i].pos[0];
			stats.toc[i].length = len;
			stats.toc[i].rel[1] = itob(len / (CD_SECS * CD_FRAMES));
			stats.toc[i].rel[2] = itob(len % (CD_SECS * CD_FRAMES) / CD_FRAMES);
			stats.toc[i].rel[3] =
			    itob(len % (CD_SECS * CD_FRAMES) % 60); /* NOTE: bug: the frames modulo 60, not CD_FRAMES */
		}
		len = TocLeadOut.pos[1] * (CD_SECS * CD_FRAMES) + TocLeadOut.pos[2] * CD_FRAMES + TocLeadOut.pos[3]
		    - (btoi(stats.toc[i].pos[1]) * (CD_SECS * CD_FRAMES) + btoi(stats.toc[i].pos[2]) * CD_FRAMES
		        + btoi(stats.toc[i].pos[3]));
		stats.toc[i].length = len;
		stats.toc[i].rel[0] = stats.toc[i].pos[0];
		stats.toc[i].rel[1] = itob(len / (CD_SECS * CD_FRAMES));
		stats.toc[i].rel[2] = itob(len % (CD_SECS * CD_FRAMES) / CD_FRAMES);
		stats.toc[i].rel[3] = itob(len % (CD_SECS * CD_FRAMES) % 60);
		if (type == CDP_DISC_PSCDDA || type == CDP_DISC_PS2CDDA) {
			n = 0;
			if (stats.toc_count < 2)
				CDP_DPRINTF(("TocRead: no audio track\n"));
			stats.toc_first = 0;
			for (i = 0; i < stats.toc_count; i++) {
				if (stats.toc[i].ctrl[0] & CDP_CTRL_DATA) {
					n = i;
				} else {
					stats.toc_first++;
				}
			}
			stats.toc[n].pos[1] = stats.toc[n + 1].pos[1];
			stats.toc[n].pos[2] = stats.toc[n + 1].pos[2];
			stats.toc[n].pos[3] = stats.toc[n + 1].pos[3];
		} else {
			stats.toc_first = 0;
			for (i = 0; i < stats.toc_count; i++) {
				if (!(stats.toc[i].ctrl[0] & CDP_CTRL_DATA)) {
					stats.toc_first++;
				}
			}
		}
		SetTocToPlayList();
		ret = 1;
	} else {
		stats.track_count = 0;
		stats.toc_count = 0;
	}
	if (stats.track_count > 0) {
		cddbCalcDiscID();
	} else {
		memset(stats.discid, '0', 8);
	}
	return ret;
}
