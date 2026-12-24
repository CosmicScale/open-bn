/*
 * The command handlers of the play thread of the CD player: the check of the disc in the drive and the commands, from
 * the front end or from the inner queue, where the handlers put the ones the player gives itself.
 */

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include "cdp_common.h"

/* Whether the player plays the discs of the type. */
static int IsPlayable(int disc_type)
{
	return disc_type == CDP_DISC_CDDA || disc_type == CDP_DISC_PSCDDA || disc_type == CDP_DISC_PS2CDDA
	    || disc_type == CDP_DISC_SAWCDDA;
}

/* Follows the disc in the drive: when another disc is put in, resets the state and reads its TOC. */
int CdMediaCheck(void)
{
	static int read_toc = 0; /* the TOC of the disc is still to be read */
	int type;

	if (stats.check_disc == 0)
		return -1;
	if (ioctl(stats.stat_fd, PS2CDVDIO_GETDISCTYPE, &type) < 0) {
		perror("PS2CDVDIO_GETDISCTYPE");
		return -1;
	}
	if (type != stats.disc_type) {
		stats.disc_type = type;
		if (stats.thread_state != CDP_STATE_STOP) {
			AskStop();
		} else {
			StatsInit();
			read_toc = IsPlayable(type);
			if (!read_toc) {
				stats.track_count = 0;
				stats.audio_count = 0;
			}
		}
	}
	if (read_toc) {
		if (TocRead(stats.disc_type)) {
			read_toc = 0;
			stats.check_disc = 0;
		} else {
			sleep(1);
		}
	}
	return 0;
}

/* Resets the state of play and the track table. */
void StatsInit(void)
{
	stats.state = CDP_STATE_NONE;
	stats.busy = 0;
	stats.thread_state = CDP_STATE_STOP;
	stats.search = CDP_STATE_NONE;
	stats.play_mode = CDP_PLAY_NORMAL;
	stats.repeat_mode = CDP_REPEAT_OFF;
	memset(stats.list, 0, sizeof(stats.list));
	stats.list_index = 0;
	stats.list_count = 0;
	stats.pos.track = 0;
	stats.disc_pos.track = 0;
	ClearPos();
	memset(stats.toc, 0, sizeof(stats.toc));
	stats.toc_count = 0;
	stats.track_count = -1;
	stats.audio_count = -1;
}

/* Resets the state of play and of the disc. */
void StatsInitAll(void)
{
	StatsInit();
	stats.check_disc = 1;
	stats.disc_type = -1;
}

/* Queues a play command that the player gives itself. */
void QueueInnerCommand(int command, int param)
{
	PlayerQueuePut(&stats.inner_queue, PLAYER_TYPE_PLAY, command, param);
}

/* Makes the play thread stop playing. */
void AskStop(void)
{
	stats.state = CDP_STATE_STOP;
	stats.busy = 1;
}

/* Sets the play mode: in order, or shuffled. */
static void RunPlayModeCommand(int mode)
{
	if (stats.thread_state == CDP_STATE_PLAY)
		QueueInnerCommand(CDP_CMD_STOP, 0);
	switch (mode) {
	case CDP_PLAY_NORMAL:
		if (stats.play_mode != mode)
			QueueInnerCommand(CDP_CMD_LIST_TOC, 0);
		break;
	case CDP_PLAY_SHUFFLE:
		ShufflePlayList();
		break;
	}
	stats.play_mode = mode;
}

/* Moves to the entry index of the play list. */
static void SelectEntry(int index)
{
	stats.list_index = index;
	stats.pos.track = itob(stats.list[index]);
}

/* Plays the entry of the play list, from 1, or the first with 0; after a pause goes on from where it was. */
static void Play(int entry)
{
	int i;

	if (stats.thread_state == CDP_STATE_PLAY)
		return;
	if (stats.thread_state == CDP_STATE_PAUSE) {
		ResumePlay();
	} else {
		stats.skip_first = 1;
		SelectEntry(entry != 0 ? entry - 1 : 0);
		i = GetTocIndex(stats.list_index);
		if (i < 0) {
			stats.state = CDP_STATE_STOP;
			stats.pos.track = 1;
			return;
		}
		StartPlay(i);
	}
	stats.state = CDP_STATE_PLAY;
	stats.busy = 1;
}

/* Runs a play command, CDP_CMD_*. */
static void RunPlayCommand(int command, int param)
{
	if (command != CDP_CMD_FORWARD && command != CDP_CMD_REWIND)
		stats.search = CDP_STATE_NONE;
	switch (command) {
	case CDP_CMD_PLAY:
		Play(param);
		break;
	case CDP_CMD_STOP:
		if (stats.thread_state == CDP_STATE_PLAY) {
			AskStop();
		} else if (stats.thread_state == CDP_STATE_PAUSE) {
			stats.state = CDP_STATE_STOP;
			stats.thread_state = CDP_STATE_STOP;
			ClearPos();
		}
		break;
	case CDP_CMD_PAUSE:
		if (stats.thread_state == CDP_STATE_PLAY) {
			stats.state = CDP_STATE_PAUSE;
			stats.busy = 1;
		} else if (stats.thread_state == CDP_STATE_PAUSE) {
			Play(0);
		}
		break;
	case CDP_CMD_FORWARD:
	case CDP_CMD_REWIND:
		if (stats.search != command && stats.thread_state == CDP_STATE_PLAY) {
			stats.state = command;
			stats.search = command;
		}
		break;
	case CDP_CMD_LIST_TOC:
		SetTocToPlayList();
		SelectEntry(0);
		break;
	case CDP_CMD_READ_TOC:
		stats.check_disc = stats.thread_state == CDP_STATE_STOP;
		break;
	}
}

/* Takes the next command, from the inner queue first, and runs its handler. */
void GetPlayerCommand(void)
{
	PLAYER_COMMAND c;

	if (stats.busy)
		return;
	if (!PlayerQueueGet(&stats.inner_queue, &c) && !PlayerQueueGet(&stats.queue, &c))
		return;
	if (stats.track_count == 0)
		return;
	switch (c.type) {
	case PLAYER_TYPE_PLAY:
		RunPlayCommand(c.command, c.param);
		break;
	case PLAYER_TYPE_PLAY_MODE:
		RunPlayModeCommand(c.command);
		break;
	case PLAYER_TYPE_REPEAT_MODE:
		stats.repeat_mode = c.command;
		break;
	}
}
