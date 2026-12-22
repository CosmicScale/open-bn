/*
 * The player functions called by the command handlers of the CD player: start and end of play, the output
 * settings, and the play time shown for the current time mode.
 */

#include "cdp_common.h"

int GetSPDIF(void)
{
	return 0;
}

int InitPlayer(void)
{
	CDDAInit();
	return 1;
}

/* Sets the start sector of play: the start of the track at index track of the TOC, or the start of the current entry of the play list. */
void StartPlay(int track, int resume)
{
	if (resume == 0) {
		stats.lsn = _sceCdPosToInt(stats.toc[track].pos[0], stats.toc[track].pos[1], stats.toc[track].pos[2],
		    stats.toc[track].pos[3]);
		stats.pos[0] = stats.toc[track].pos[0];
		stats.pos[1] = 0;
		stats.pos[2] = 0;
		stats.pos[3] = 0;
		stats.disc_pos[0] = stats.toc[track].pos[0];
		stats.disc_pos[1] = stats.toc[track].pos[1];
		stats.disc_pos[2] = stats.toc[track].pos[2];
		stats.disc_pos[3] = stats.toc[track].pos[3];
		stats.index = 1;
	} else {
		if (stats.pos[0] == stats.disc_pos[0]) {
			stats.lsn =
			    _sceCdPosToInt(stats.disc_pos[0], stats.disc_pos[1], stats.disc_pos[2], stats.disc_pos[3]);
		} else {
			track = GetTocInfNum(stats.list_index);
			stats.lsn = _sceCdPosToInt(stats.toc[track].pos[0], stats.toc[track].pos[1],
			    stats.toc[track].pos[2], stats.toc[track].pos[3]);
			stats.pos[0] = stats.toc[track].pos[0];
			stats.pos[1] = 0;
			stats.pos[2] = 0;
			stats.pos[3] = 0;
			stats.disc_pos[0] = stats.toc[track].pos[0];
			stats.disc_pos[1] = stats.toc[track].pos[1];
			stats.disc_pos[2] = stats.toc[track].pos[2];
			stats.disc_pos[3] = stats.toc[track].pos[3];
			stats.index = 1;
		}
	}
}

int ExitPlayer(void)
{
	return PlayThreadEnd();
}

void SetMasterVolume(int mode, int volume)
{}

void SetDigitalOutput(int on)
{}

void SetDigitalOutDemute(int on)
{}

void SetReverb(int mode)
{}

/* Returns the index in the TOC of the entry index of the play list, -1 if it is not there, -2 if the entry is empty. */
int GetTocInfNum(int index)
{
	int i, ret;
	u_char track;

	track = itob(stats.list[index]);
	if (track == 0) {
		return -2;
	}
	ret = -1;
	for (i = 0; i < stats.track_count; i++) {
		if (track == stats.toc[i].pos[0]) {
			ret = i;
			break;
		}
	}
	return ret;
}

/* Computes the minutes and seconds to show for the time mode: in the track, left in the track, in the disc, left in the disc. */
void SetPlayTimeData(void)
{
	int i, t, elapsed;
	u_int sum;

	sum = 0;
	switch (stats.time_mode) {
	case CDP_TIME_TRACK:
		if (stats.index) {
			t = btoi(stats.pos[1]) * CD_SECS + btoi(stats.pos[2]);
			stats.disp_min = t / CD_SECS;
			stats.disp_sec = t % CD_SECS;
		} else {
			t = btoi(stats.pos[1]) * CD_SECS + btoi(stats.pos[2]) + 1;
			if (stats.search != CDP_STATE_FORWARD && stats.search != CDP_STATE_REWIND) {
				stats.pos[1] = -(t / CD_SECS);
				stats.pos[2] = -(t % CD_SECS);
			}
		}
		break;
	case CDP_TIME_TRACK_LEFT:
		if (stats.index) {
			sum = stats.toc[GetTocInfNum(stats.list_index)].length / CD_FRAMES;
			elapsed = btoi(stats.pos[1]) * CD_SECS + btoi(stats.pos[2]);
			if (sum < elapsed) {
				stats.disp_min = 0;
				stats.disp_sec = 0;
			} else {
				sum -= elapsed;
				stats.disp_min = sum / CD_SECS;
				stats.disp_sec = sum % CD_SECS;
			}
		} else {
			stats.disp_min = 0;
			stats.disp_sec = 0;
		}
		break;
	case CDP_TIME_LIST:
		for (i = 0; i < stats.list_index; i++) {
			sum += stats.toc[GetTocInfNum(i)].length;
		}
		sum /= 75;
		if (stats.index) {
			sum += btoi(stats.pos[1]) * CD_SECS + btoi(stats.pos[2]);
		}
		stats.disp_min = sum / CD_SECS;
		stats.disp_sec = sum % CD_SECS;
		break;
	case CDP_TIME_LIST_LEFT:
		for (i = stats.list_index; i < stats.list_count; i++) {
			sum += stats.toc[GetTocInfNum(i)].length;
		}
		sum /= 75;
		if (stats.index) {
			elapsed = btoi(stats.pos[1]) * CD_SECS + btoi(stats.pos[2]);
			if (sum >= elapsed) {
				sum -= elapsed;
			}
			stats.disp_min = sum / CD_SECS;
			stats.disp_sec = sum % CD_SECS;
		} else {
			stats.disp_min = 0;
			stats.disp_sec = 0;
		}
		break;
	}
}
