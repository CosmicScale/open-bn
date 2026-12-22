/*
 * The positions of the CD player: their conversions, and the ones where play starts or stops.
 */

#include <string.h>
#include "cdp_common.h"

/* The CD frames from 0:00:00 to pos. */
int PosToFrames(const CDP_POS *pos)
{
	return (btoi(pos->min) * CD_SECS + btoi(pos->sec)) * CD_FRAMES + btoi(pos->frame);
}

/* The sector at the position pos of the disc. */
int PosToSector(const CDP_POS *pos)
{
	return PosToFrames(pos) - CD_MSF_OFFSET;
}

/* Moves pos by seconds, which may be negative. Returns the seconds of pos, below 0 when it is before the start. */
int MovePos(CDP_POS *pos, int seconds)
{
	int sec = btoi(pos->min) * CD_SECS + btoi(pos->sec) + seconds;

	pos->min = itob(sec / CD_SECS);
	pos->sec = itob(sec % CD_SECS);
	return sec;
}

static void ClearTime(CDP_POS *pos)
{
	pos->min = 0;
	pos->sec = 0;
	pos->frame = 0;
}

/* Clears the position of play, but not its track. */
void ClearPos(void)
{
	ClearTime(&stats.pos);
	ClearTime(&stats.disc_pos);
	stats.index = 1;
}

/* Sets the start of play to the start of the track at index of the TOC. */
void StartPlay(int index)
{
	stats.disc_pos = stats.toc[index].start;
	stats.pos.track = stats.disc_pos.track;
	ClearTime(&stats.pos);
	stats.index = 1;
	stats.lsn = PosToSector(&stats.disc_pos);
}

/* Sets the start of play after a pause: where it was, or the start of another track chosen during the pause. */
void ResumePlay(void)
{
	int i = GetTocIndex(stats.list_index);

	if (stats.pos.track == stats.disc_pos.track || i < 0)
		stats.lsn = PosToSector(&stats.disc_pos);
	else
		StartPlay(i);
}

/* Returns the index in the TOC of the entry index of the play list, or -1 if it is not there. */
int GetTocIndex(int index)
{
	int track = itob(stats.list[index]);
	int i;

	for (i = 0; i < stats.track_count; i++) {
		if (track == stats.toc[i].start.track)
			return i;
	}
	return -1;
}
