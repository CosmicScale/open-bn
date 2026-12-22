/*
 * The command handlers of the play thread of the CD player: the check of the disc in the drive, the dispatch of the
 * queued commands, and the inner queue the handlers use to queue commands for themselves.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include "cdp_common.h"

static CDP_QUEUE *Queue = 0;

/* Follows the disc in the drive: when another disc is put in, resets the state and reads its TOC. */
int CdMediaCheck(void)
{
	static int TocReadFlag = 0;
	static int sType;

	if (stats.open != stats.prev_open) {
		stats.prev_open = stats.open;
		if (stats.open == 1) {
			if (stats.unk_0BBC == 0) {
				SetMasterVolume(0, stats.volume);
			}
		} else if (stats.open == 0) {
			stats.unk_0BBC = 0;
		}
	}
	if (stats.check_disc == 0) {
		return -1;
	}
	if (ioctl(stats.stat_fd, PS2CDVDIO_GETDISCTYPE, &sType) < 0) {
		perror("PS2CDVDIO_GETDISCTYPE");
		return -1;
	}
	stats.prev_disc_type = stats.disc_type;
	stats.disc_type = sType;
	if (stats.prev_disc_type != stats.disc_type) {
		if (stats.thread_state == CDP_STATE_STOP) {
			if (stats.disc_type == CDP_DISC_CDDA || stats.disc_type == CDP_DISC_PSCDDA
			    || stats.disc_type == CDP_DISC_PS2CDDA || stats.disc_type == CDP_DISC_SAWCDDA) {
				StatsInit();
				TocReadFlag = 1;
				if (stats.disc_type == CDP_DISC_CDDA || stats.disc_type == CDP_DISC_SAWCDDA) {
					stats.unk_0B98 = 0x4000;
				} else {
					stats.unk_0B98 = 0;
				}
			} else if (stats.disc_type == CDP_DISC_NONE) {
				StatsInit();
				TocReadFlag = 0;
				stats.track_count = 0;
				stats.toc_first = 0;
			} else {
				StatsInit();
				TocReadFlag = 0;
				stats.track_count = 0;
				stats.toc_first = 0;
			}
		} else {
			stats.error = CDP_ERROR_DISC_CHANGED;
			if (stats.command_id != -1) {
				SetCommandRusult(stats.command_id, -1);
			}
			stats.state = CDP_STATE_STOP;
			stats.info = 1;
		}
	}
	if (TocReadFlag == 1) {
		stats.track_count = -1;
		if (TocRead(stats.disc_type) > 0) {
			TocReadFlag = 0;
			stats.check_disc = 0;
		} else {
			stats.check_disc = 1;
			sleep(1);
		}
	}
	return 0;
}

/* Resets the state of play and the track table. */
void StatsInit(void)
{
	int i;

	stats.state = CDP_STATE_NONE;
	stats.info = 0;
	stats.command_id = 0;
	stats.unk_0010 = 0;
	stats.thread_state = CDP_STATE_STOP;
	stats.search = CDP_STATE_NONE;
	stats.play_mode = 0;
	stats.repeat_mode = 0;
	stats.time_mode = 0;
	for (i = 0; i < 256; i++) {
		stats.list[i] = 0;
	}
	stats.list_index = 0;
	stats.list_count = 0;
	stats.pos[1] = 0;
	stats.pos[2] = 0;
	stats.pos[3] = 0;
	stats.pos[0] = itob(stats.list[0]);
	stats.disc_pos[0] = 0;
	stats.disc_pos[1] = 0;
	stats.disc_pos[2] = 0;
	stats.disc_pos[3] = 0;
	stats.track_count = -1;
	stats.toc_first = -1;
	for (i = 0; i < 99; i++) {
		memset(&stats.toc[i], 0, sizeof(CDP_TRACK));
	}
	stats.index = 1;
	stats.unk_0B81 = 1;
	stats.volume_set = 0;
	stats.digital_out = 1;
	stats.error = 0;
	stats.unk_0B94 = 0;
	stats.stream_started = 0;
	stats.unk_0B90 = 2;
	stats.unk_0B98 = 0;
	stats.volume = 0;
	stats.unk_0BA0 = 0;
	stats.unk_0BA4 = 0;
	stats.unk_0BA8 = 0;
}
/* Resets the state of play and of the disc. */
void StatsInitAll(void)
{
	StatsInit();
	stats.check_disc = 1;
	stats.disc_type = -1;
	stats.prev_disc_type = stats.disc_type;
}

/* Takes the next command, from the inner queue first, and runs its handler. */
void GetPlayerCommand(void)
{
	static int errflag = 0;
	CDP_COMMAND c;
	int id;

	if (stats.info == 1) {
		return;
	}
	if (stats.open == 0) {
		stats.error = CDP_ERROR_CLOSED;
		if (stats.command_id != -1) {
			SetCommandRusult(stats.command_id, -1);
		}
		c.command = CDP_CMD_STOP;
		c.param = 0;
	}
	if (errflag == 1) {
		if (stats.command_id != -1 && stats.error == 0) {
			SetCommandRusult(stats.command_id, 0);
		}
		errflag = 0;
	}
	id = GetCommandInnerQueue(&c);
	if (id == -1) {
		id = CommandQueueGet(&c);
		if (id == -1) {
			return;
		}
		stats.command_id = id;
	} else {
		stats.command_id = -1;
	}
	stats.error = 0;
	errflag = 1;
	if (stats.track_count == 0) {
		return;
	}
	switch (c.type) {
	case CDP_TYPE_PLAY:
		BasicCommandDivision(c);
		break;
	case CDP_TYPE_PLAY_MODE:
		PlayModeDivision(c);
		break;
	case CDP_TYPE_REPEAT_MODE:
		stats.repeat_mode = c.command;
		break;
	case CDP_TYPE_PLAY_TIME_MODE:
		stats.time_mode = c.command;
		break;
	case CDP_TYPE_SPECIAL:
		SpecialCommandDivision(c);
		break;
	}
}

/* Sets the play mode: in order, the program of the user, shuffled. */
void PlayModeDivision(CDP_COMMAND c)
{
	if (stats.thread_state == CDP_STATE_PLAY) {
		SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_STOP, 0);
	}
	switch (c.command) {
	case CDP_PLAY_NORMAL:
		if (stats.play_mode == CDP_PLAY_NORMAL) {
			return;
		}
		SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_LIST_TOC, 0);
		break;
	case CDP_PLAY_PROGRAM:
		if (stats.play_mode == CDP_PLAY_PROGRAM) {
			return;
		}
		SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_PROGRAM_CLEAR, 0);
		break;
	case CDP_PLAY_SHUFFLE:
		SetTocToPlayListOfShuffle();
		break;
	}
	stats.play_mode = c.command;
}

/* Runs a play command: play, stop, pause, the moves in the play list and the editing of the program. */
void BasicCommandDivision(CDP_COMMAND c)
{
	int i;

	if (stats.search != CDP_STATE_NONE && !(c.command == CDP_CMD_FORWARD || c.command == CDP_CMD_REWIND)) {
		stats.search = CDP_STATE_NONE;
	}
	switch (c.command) {
	case CDP_CMD_PLAY:
		if (stats.thread_state == CDP_STATE_PLAY) {
			break;
		}
		stats.state = CDP_STATE_PLAY;
		if (stats.thread_state == CDP_STATE_PAUSE) {
			stats.info = 1;
			StartPlay(0, 1);
			break;
		}
		stats.skip_first = 1;
		if (c.param != 0) {
			stats.list_index = c.param - 1;
			stats.pos[0] = itob(stats.list[c.param - 1]);
		} else {
			stats.list_index = 0;
			stats.pos[0] = itob(stats.list[0]);
		}
		i = GetTocInfNum(stats.list_index);
		if (i != -1) {
			stats.state = CDP_STATE_PLAY;
			stats.info = 1;
			stats.pos[0] = stats.toc[i].pos[0];
			StartPlay(i, 0);
		} else {
			stats.error = CDP_ERROR_NO_TRACK;
			if (stats.command_id != -1) {
				SetCommandRusult(stats.command_id, -1);
			}
			stats.state = CDP_STATE_STOP;
			stats.pos[0] = 1;
		}
		break;
	case CDP_CMD_STOP:
		if (stats.thread_state == CDP_STATE_STOP) {
			break;
		}
		stats.state = CDP_STATE_STOP;
		if (stats.thread_state == CDP_STATE_PLAY) {
			stats.info = 1;
			break;
		}
		stats.thread_state = CDP_STATE_STOP;
		stats.pos[2] = 0;
		stats.pos[1] = 0;
		stats.pos[3] = 0;
		stats.disc_pos[1] = 0;
		stats.disc_pos[2] = 0;
		stats.disc_pos[3] = 0;
		stats.index = 1;
		break;
	case CDP_CMD_PAUSE:
		if (stats.thread_state == CDP_STATE_PLAY || stats.thread_state == CDP_STATE_PAUSE) {
			if (stats.thread_state != CDP_STATE_PAUSE) {
				stats.state = CDP_STATE_PAUSE;
				if (stats.thread_state == CDP_STATE_PLAY) {
					stats.info = 1;
				} else {
					stats.thread_state = CDP_STATE_STOP;
				}
			} else {
				stats.state = CDP_STATE_PLAY;
				stats.info = 1;
				StartPlay(0, 1);
			}
		}
		break;
	case CDP_CMD_FORWARD:
		if (stats.search != CDP_STATE_FORWARD && stats.thread_state == CDP_STATE_PLAY) {
			stats.state = CDP_STATE_FORWARD;
			stats.search = CDP_STATE_FORWARD;
		}
		break;
	case CDP_CMD_REWIND:
		if (stats.search != CDP_STATE_REWIND && stats.thread_state == CDP_STATE_PLAY) {
			stats.state = CDP_STATE_REWIND;
			stats.search = CDP_STATE_REWIND;
		}
		break;
	case CDP_CMD_NEXT:
		if (stats.list_index < stats.list_count - 1) {
			stats.list_index++;
		}
		stats.pos[0] = itob(stats.list[stats.list_index]);
		if (stats.thread_state == CDP_STATE_PLAY) {
			SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_STOP, 0);
			SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_PLAY, stats.list_index + 1);
		} else if (stats.thread_state == CDP_STATE_PAUSE) {
			stats.pos[2] = 0;
			stats.pos[1] = 0;
			stats.pos[3] = 0;
			stats.disc_pos[0] = 0xFF;
		}
		break;
	case CDP_CMD_PREV:
		if (stats.list_index > 0) {
			if (stats.thread_state == CDP_STATE_PLAY) {
				if (stats.pos[2] < 3) {
					stats.list_index--;
				}
			} else if (stats.thread_state == CDP_STATE_PAUSE) {
				if (stats.pos[2] == 0) {
					stats.list_index--;
				}
			}
		}
		stats.pos[0] = itob(stats.list[stats.list_index]);
		if (stats.thread_state == CDP_STATE_PLAY) {
			SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_STOP, 0);
			SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_PLAY, stats.list_index + 1);
		} else if (stats.thread_state == CDP_STATE_PAUSE) {
			stats.pos[2] = 0;
			stats.pos[1] = 0;
			stats.pos[3] = 0;
			stats.disc_pos[0] = 0xFF;
		}
		break;
	case CDP_CMD_FIRST:
		stats.list_index = 0;
		stats.pos[0] = itob(stats.list[0]);
		if (stats.thread_state == CDP_STATE_PLAY) {
			SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_STOP, 0);
			SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_PLAY, stats.list_index + 1);
		}
		break;
	case CDP_CMD_LAST:
		stats.list_index = stats.list_count - 1;
		stats.pos[0] = itob(stats.list[stats.list_index]);
		if (stats.thread_state == CDP_STATE_PLAY) {
			SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_STOP, 0);
			SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_PLAY, stats.list_index + 1);
		}
		break;
	case CDP_CMD_SELECT:
		if (c.param > 0 && c.param <= stats.list_count) {
			stats.list_index = c.param - 1;
			stats.pos[0] = itob(stats.list[c.param - 1]);
			if (stats.thread_state == CDP_STATE_PLAY) {
				SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_STOP, 0);
				SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_PLAY, stats.list_index + 1);
			}
		} else {
			stats.error = CDP_ERROR_PARAM;
			SetCommandRusult(stats.command_id, -1);
		}
		break;
	case CDP_CMD_LIST_TOC:
		SetTocToPlayList();
		stats.list_index = 0;
		stats.pos[0] = itob(stats.list[0]);
		break;
	case CDP_CMD_PROGRAM_CLEAR:
		if (stats.play_mode == CDP_PLAY_PROGRAM) {
			for (i = 0; i < 256; i++) {
				stats.list[i] = 0;
			}
			stats.list_count = 0;
			stats.list_index = 0;
			stats.pos[0] = itob(stats.list[0]);
		} else {
			stats.error = CDP_ERROR_PARAM;
			SetCommandRusult(stats.command_id, -1);
		}
		break;
	case CDP_CMD_PROGRAM_ADD:
		if ((c.param >= 1 && c.param <= 99) && stats.play_mode == CDP_PLAY_PROGRAM) {
			if (stats.list_count < 256) {
				stats.list[stats.list_count] = c.param;
				stats.list_count++;
			}
		} else {
			stats.error = CDP_ERROR_PARAM;
			SetCommandRusult(stats.command_id, -1);
		}
		break;
	case CDP_CMD_PROGRAM_DELETE:
		if (c.param > 0 && c.param <= stats.list_count && stats.play_mode == CDP_PLAY_PROGRAM) {
			if (stats.list_count != 0) {
				for (i = c.param; i < stats.list_count; i++) {
					stats.list[i - 1] = stats.list[i];
				}
				stats.list[i - 1] = 0;
				stats.list_count--;
			}
		} else {
			stats.error = CDP_ERROR_PARAM;
			SetCommandRusult(stats.command_id, -1);
		}
		break;
	case CDP_CMD_READ_TOC:
		if (stats.thread_state == CDP_STATE_STOP) {
			stats.check_disc = 1;
		} else {
			stats.check_disc = 0;
		}
		break;
	}
}

/* Runs a special command: the tray, the volumes. */
void SpecialCommandDivision(CDP_COMMAND c)
{
	switch (c.command) {
	case CDP_CMD_TRAY_OPEN:
		_sceCdTrayReq(0);
		break;
	case CDP_CMD_TRAY_CLOSE:
		_sceCdTrayReq(1);
		StatsInit();
		break;
	case CDP_CMD_VOLUME:
		stats.volume = c.param;
		if (stats.thread_state == CDP_STATE_PLAY) {
			SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_PAUSE, 0);
			SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_PAUSE, 0);
		}
		break;
	case 51:
		stats.unk_0BA0 = c.param;
		if (stats.thread_state == CDP_STATE_PLAY) {
			SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_PAUSE, 0);
			SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_PAUSE, 0);
		}
		break;
	case 64:
		stats.unk_0BA8 ^= 1;
		break;
	}
}

/* Sets play to the start of the first entry of the play list. */
void SonyStaderd(void)
{
	stats.list_index = 0;
	stats.pos[2] = 0;
	stats.pos[1] = 0;
	stats.pos[3] = 0;
	stats.disc_pos[1] = 0;
	stats.disc_pos[2] = 0;
	stats.disc_pos[3] = 0;
	stats.index = 1;
	stats.pos[0] = itob(stats.list[0]);
	stats.disc_pos[0] = stats.pos[0];
}

/* Sets the inner queue the functions of this file work on; returns -1 if another is set. */
int InitInnerQueue(CDP_QUEUE *queue, CDP_RESULT *result)
{
	int i;

	if (Queue != 0) {
		return Queue == queue ? 1 : -1;
	}
	Queue = queue;
	for (i = 0; i < CDP_QUEUE_SIZE; i++) {
		Queue->entry[i].command = 0;
		Queue->entry[i].param = 0;
	}
	Queue->next_id = 1;
	Queue->read = 0;
	Queue->write = 0;
	Queue->count = 0;
	return 1;
}

/* Queues a command on the inner queue and returns the slot it took, or -1 when the queue is full. */
int SetCommandInnerQueue(int type, int command, int param)
{
	int n;

	if (Queue->count >= CDP_QUEUE_SIZE) {
		return -1;
	}
	Queue->entry[Queue->write].id = Queue->next_id;
	Queue->entry[Queue->write].type = type;
	Queue->entry[Queue->write].command = command;
	Queue->entry[Queue->write].param = param;
	n = Queue->write;
	Queue->write++;
	Queue->next_id++;
	if (Queue->write >= CDP_QUEUE_SIZE) {
		Queue->write = 0;
	}
	Queue->count++;
	if (Queue->next_id == -1) {
		Queue->next_id = 1;
	} else {
		Queue->next_id++;
	}
	return n;
}

/* Takes the oldest command off the inner queue and returns its id, or -1 when the queue is empty. */
int GetCommandInnerQueue(CDP_COMMAND *command)
{
	int id;

	if (Queue->count == 0) {
		return -1;
	}
	command->type = Queue->entry[Queue->read].type;
	command->command = Queue->entry[Queue->read].command;
	command->param = Queue->entry[Queue->read].param;
	id = Queue->entry[Queue->read].id;
	Queue->read++;
	if (Queue->read >= CDP_QUEUE_SIZE) {
		Queue->read = 0;
	}
	Queue->count--;
	return id;
}
