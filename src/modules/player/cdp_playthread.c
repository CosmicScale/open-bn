/*
 * The play thread of the CD player: it runs the state machine of the player (play, stop, fast forward, rewind),
 * streams the audio sectors from the drive to the sound buffer and follows the position from the Q subchannel.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include "cdp_common.h"

/* A request to the PS2CDVDIO_STREAM ioctl. */
typedef struct {
	/* 0x00 */ int command; /* CDP_STREAM_* */
	/* 0x04 */ int lsn;
	/* 0x08 */ int count; /* sectors */
	/* 0x0C */ u_char *buf;
	/* 0x10 */ u_char trycount;
	/* 0x11 */ u_char spindlctrl;
	/* 0x12 */ u_char datapattern;
	/* 0x13 */ u_char pad;
	/* 0x14 */ int result; /* bytes read */
} CDP_STREAM_REQ; /* size = 0x18 */

/* The commands of CDP_STREAM_REQ. */
enum {
	CDP_STREAM_START = 1,
	CDP_STREAM_READ,
	CDP_STREAM_STOP,
	CDP_STREAM_SEEK,
	CDP_STREAM_INIT,
	CDP_STREAM_STAT,
};

static volatile int _CDDAAlive = 1;

/* Reads the Q subchannel and takes the position, the MCN or the ISRC of the disc from it. */
void readSUBQ(void)
{
	static struct {
		int stat;
		u_char q[12];
	} subq;
	int set;
	int cur, new;

	set = 0;
	if (ioctl(stats.fd, PS2CDVDIO_READSUBQ, &subq) == 0 && subq.stat == 0) {
		if ((subq.q[0] & 0x0F) == 1 && (subq.q[1] >= 0x01 && subq.q[1] <= 0x99) && subq.q[2] <= 0x99
		    && subq.q[3] < 0x99 && subq.q[4] < 0x60 && subq.q[5] < 0x75 && subq.q[6] == 0 && subq.q[7] < 0x99
		    && subq.q[8] < 0x60 && subq.q[9] < 0x75) {
			cur = (btoi(stats.disc_pos[1]) * CD_SECS + btoi(stats.disc_pos[2])) * CD_FRAMES
			    + btoi(stats.disc_pos[3]);
			new = (btoi(subq.q[7]) * CD_SECS + btoi(subq.q[8])) * CD_FRAMES + btoi(subq.q[9]);
			if (stats.search == CDP_STATE_FORWARD) {
				if (cur < new || stats.disc_pos[0] < subq.q[1]) {
					set = 1;
				}
			} else if (stats.search == CDP_STATE_REWIND) {
				if (new < cur || subq.q[1] < stats.disc_pos[0]) {
					set = 1;
				}
			} else {
				set = 1;
			}
			if (set) {
				stats.disc_pos[0] = subq.q[1];
				stats.disc_pos[1] = subq.q[7];
				stats.disc_pos[2] = subq.q[8];
				stats.disc_pos[3] = subq.q[9];
				stats.pos[0] = subq.q[1];
				stats.index = subq.q[2];
				stats.pos[1] = subq.q[3];
				stats.pos[2] = subq.q[4];
				stats.pos[3] = subq.q[5];
			}
			stats.list_index = btoi(stats.pos[0]) - 1;
		} else if ((subq.q[0] & 0x0F) == 2) {
			stats.mcn[0] = subq.q[1];
			stats.mcn[1] = subq.q[2];
			stats.mcn[2] = subq.q[3];
			stats.mcn[3] = subq.q[4];
			stats.mcn[4] = subq.q[5];
			stats.mcn[5] = subq.q[6];
			stats.mcn[6] = subq.q[7] & 0xF0;
		} else if ((subq.q[0] & 0x0F) == 3) {
			stats.isrc[0] = subq.q[1];
			stats.isrc[1] = subq.q[2];
			stats.isrc[2] = subq.q[3];
			stats.isrc[3] = subq.q[4];
			stats.isrc[4] = subq.q[5];
			stats.isrc[5] = subq.q[6];
			stats.isrc[6] = subq.q[7];
			stats.isrc[7] = subq.q[8];
		}
	}
}

/* Wakes the play thread, unless the mutex is busy. */
void cdpStatusCondWait(void)
{
	if (pthread_mutex_trylock(&cdpMutex) == 0) {
		pthread_cond_signal(&cdpStatusCond);
		pthread_mutex_unlock(&cdpMutex);
	}
}

/* Asks the play thread to end. */
void _CDDAExitTh(void)
{
	pthread_mutex_lock(&cdpMutex);
	_CDDAAlive = 0;
	pthread_mutex_unlock(&cdpMutex);
	cdpStatusCondWait();
}

u_char pcmBuf[32 * CD_FRAMESIZE_RAW];
CDP_STREAM_REQ req;
static int GetTimeFlag;
static int v;

/* The play thread. */
void _CDDAPlayTh(void)
{
	static int iOldSubStatus = CDP_STATE_NONE;
	int alive;
	int rip, rip_track, rip_progress;
	int step, mode;
	int retry, drift, track, wake;
	int interval, timeout, wait;
	u_int samples;
	int i, n;

	wait = 0;
	retry = 0;
	drift = 0;
	track = -1;
	samples = 0;
	wake = 0;
	step = 0;
	v = 0;
	CDDAInit();
	interval = 10;
	timeout = 20;
	GetTimeFlag = 0;
	pthread_mutex_lock(&cdpMutex);
	alive = _CDDAAlive;
	pthread_mutex_unlock(&cdpMutex);
	while (1) {
		do {
			CdRippingGetStat(&rip, &rip_track, &rip_progress);
			if (rip != 1 && rip != 2) {
				CdMediaCheck();
			}
			GetPlayerCommand();
			if (StatusControl(&step, &mode)) {
				wake = 1;
				if (pthread_mutex_trylock(&cdpMutex) == 0) {
					alive = _CDDAAlive;
					pthread_mutex_unlock(&cdpMutex);
				} else {
					alive = 1;
				}
				break;
			}
			pthread_mutex_lock(&cdpMutex);
			alive = _CDDAAlive;
			if (alive) {
				pthread_cond_wait(&cdpStatusCond, &cdpMutex);
				pthread_mutex_unlock(&cdpMutex);
				if (!wake) {
					usleep(10000);
				}
				wake = 0;
			} else {
				pthread_mutex_unlock(&cdpMutex);
			}
		} while (alive);
		if (!alive) {
			return;
		}
		if (stats.fd < 0) {
			stats.fd = open("/dev/ps2cdvd", O_RDONLY);
			if (stats.fd < 0) {
				SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_STOP, 0);
				continue;
			}
			if (ioctl(stats.fd, CDROM_SELECT_SPEED, 1) < 0) {
				continue;
			}
		}
		if (mode == 0) {
			switch (step) {
			case 0:
				stats.stream_started = 1;
				req.trycount = 1;
				req.spindlctrl = 2;
				req.datapattern = 0;
				req.lsn = 0;
				req.count = 0;
				req.buf = 0;
				req.command = CDP_STREAM_INIT;
				if (ioctl(stats.fd, PS2CDVDIO_STREAM, &req) < 0) {
					SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_STOP, 0);
					continue;
				}
				req.command = CDP_STREAM_START;
				req.buf = 0;
				req.lsn = stats.lsn;
				if (ioctl(stats.fd, PS2CDVDIO_STREAM, &req) < 0) {
					SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_STOP, 0);
					continue;
				}
				usleep(10000);
				retry = 0;
				stats.info = 0;
				step++;
				break;
			case 1:
				i = 0;
				req.command = CDP_STREAM_STAT;
				req.buf = 0;
				do {
					if (ioctl(stats.fd, PS2CDVDIO_STREAM, &req) < 0) {
						retry++;
					} else if (req.result > 0) {
						dspWriteBufferReset();
						break;
					} else {
						usleep(10000);
						if (i > 100) {
							break;
						}
						i++;
					}
				} while (retry < 10);
				step++;
				break;
			case 2:
				req.count = 8;
				req.command = CDP_STREAM_READ;
				req.buf = pcmBuf;
				if (ioctl(stats.fd, PS2CDVDIO_STREAM, &req) < 0) {
					stats.pos[0] = itob(stats.track_count + 1);
					SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_STOP, 0);
					continue;
				}
				readSUBQ();
				if (req.result > 0) {
					if (stats.skip_first) {
						dspWriteBuffer(pcmBuf + CD_FRAMESIZE_RAW,
						    req.result - CD_FRAMESIZE_RAW);
					} else {
						dspWriteBuffer(pcmBuf, req.result);
					}
					stats.skip_first = 0;
					dspWriteBufferResetZero(DSP_RESET_FADEIN);
					step++;
				} else {
					usleep(10000);
					continue;
				}
				break;
			case 3:
				if (samples > 100) {
					interval += (int)((float)drift / samples);
					timeout = interval * 2;
				}
				wait = 0;
				drift = 0;
				samples = 0;
				if (stats.volume_set == 0) {
					SetMasterVolume(3, stats.volume);
					stats.volume_set = 1;
				}
				if (stats.digital_out == 0) {
					SetDigitalOutput(1);
					stats.digital_out = 1;
				}
				step++;
				break;
			case 4:
				req.count = 8;
				req.command = CDP_STREAM_READ;
				if (ioctl(stats.fd, PS2CDVDIO_STREAM, &req) < 0) {
					stats.pos[0] = itob(stats.track_count + 1);
					SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_STOP, 0);
					continue;
				}
				if (track != stats.disc_pos[0]) {
					track = stats.disc_pos[0];
					drift = 0;
				}
				if (req.result <= 0) {
					wait++;
					if (wait == timeout) {
						dspWriteBufferResetZero(DSP_RESET_FADEOUT);
						drift = 0;
						stats.lsn = _sceCdPosToInt(stats.disc_pos[0], stats.disc_pos[1],
						    stats.disc_pos[2], stats.disc_pos[3]);
						req.command = CDP_STREAM_SEEK;
						req.lsn = stats.lsn + CD_FRAMES;
						ioctl(stats.fd, PS2CDVDIO_STREAM, &req);
					} else if (wait > timeout && wait % timeout == 0) {
						drift = 0;
						req.command = CDP_STREAM_SEEK;
						req.lsn += CD_FRAMES;
						ioctl(stats.fd, PS2CDVDIO_STREAM, &req);
					} else {
						usleep(1000);
					}
				} else {
					if (wait >= timeout) {
						dspWriteBufferResetZero(DSP_RESET_FADEOUT);
						drift = 0;
					} else {
						if (wait) {
							drift += wait - interval;
							samples++;
						}
						if (dspPointerDifference() < 20256 && wait > interval
						    && dspGetDspWriteStartFlag()) {
							dspWriteBufferResetZero(DSP_RESET_FADEOUT);
						}
						if (req.result > 0) {
							dspWriteBuffer(pcmBuf, req.result);
						}
						n = dspGetFreeBuffer();
						dspGetBufferSize();
						if (n < dspGetBufferSize() / 4) {
							dspCondSignal();
						}
					}
					wait = 0;
				}
				if (wait == 0 || wait % interval == 0) {
					readSUBQ();
				}
				break;
			}
		} else if (mode == 1) {
			stats.skip_first = 0;
			if (iOldSubStatus != stats.search) {
				dspWriteBufferResetZero(DSP_RESET_FADEOUT);
			}
			if (stats.search == CDP_STATE_FORWARD || stats.search == CDP_STATE_REWIND
			    || iOldSubStatus == CDP_STATE_FORWARD || iOldSubStatus == CDP_STATE_REWIND) {
				req.lsn = stats.lsn;
				req.command = CDP_STREAM_SEEK;
				if (ioctl(stats.fd, PS2CDVDIO_STREAM, &req) < 0) {
					SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_STOP, 0);
				}
			}
			iOldSubStatus = stats.search;
			if (stats.search == CDP_STATE_NONE) {
				iOldSubStatus = CDP_STATE_NONE;
				if (step >= 4) {
					stats.info = 1;
					AddStreamBuff();
					stats.thread_state = CDP_STATE_PLAY;
					stats.state = CDP_STATE_NONE;
					step = 2;
					mode = 0;
					v = 0;
					stats.info = 0;
				} else {
					stats.state = CDP_STATE_PLAY;
				}
				stats.now.rel[1] = stats.pos[1];
				stats.now.rel[2] = stats.pos[2];
				stats.now.rel[3] = stats.pos[3];
				readSUBQ();
			} else {
				readSUBQ();
			}
			GetTimeFlag = 0;
		}
	}
}

/* Starts the stream again at the current position and reads the first sectors of it. */
int AddStreamBuff(void)
{
	int ret, i;

	ret = 1;
	i = 0;
	req.trycount = 1;
	req.lsn = stats.lsn;
	req.spindlctrl = 2;
	req.datapattern = 0;
	req.count = 0;
	req.buf = pcmBuf;
	req.command = CDP_STREAM_STAT;
	for (;;) {
		ret = ioctl(stats.fd, PS2CDVDIO_STREAM, &req);
		if (req.result > 8 * CD_FRAMESIZE_RAW) {
			dspWriteBufferReset();
			break;
		}
		if (i >= 10) {
			break;
		}
		i++;
	}
	return ret;
}

/* Stops the stream when the player is playing. */
int PlayThreadEnd(void)
{
	if (stats.thread_state == CDP_STATE_PLAY) {
		req.command = CDP_STREAM_STOP;
		ioctl(stats.fd, PS2CDVDIO_STREAM, &req);
	}
}

/* Starts playing, or steps the play mode when the player is already playing. */
static int Playfunction(void)
{
	if (stats.thread_state != CDP_STATE_PLAY) {
		stats.unk_0B81 = 1;
		stats.now.rel[0] = stats.disc_pos[0];
		stats.now.rel[1] = stats.pos[1];
		stats.now.rel[2] = stats.pos[2];
		stats.now.rel[3] = stats.pos[3];
		stats.now.pos[0] = stats.disc_pos[0];
		stats.now.pos[1] = stats.disc_pos[1];
		stats.now.pos[2] = stats.disc_pos[2];
		stats.now.pos[3] = stats.disc_pos[3];
	} else if (stats.unk_0B81 == 1) {
		stats.unk_0B81 = 0;
	} else {
		stats.unk_0B81++;
	}
	stats.thread_state = CDP_STATE_PLAY;
	stats.state = CDP_STATE_NONE;
}

/* Stops the stream and the sound when the player is playing; returns 1. */
static int StopFunction(void)
{
	if (stats.thread_state == CDP_STATE_PLAY) {
		if (stats.volume_set == 1) {
			stats.volume_set = 0;
		}
		SetDigitalOutDemute(0);
		if (stats.fd >= 0) {
			req.command = CDP_STREAM_STOP;
			if (ioctl(stats.fd, PS2CDVDIO_STREAM, &req) < 0) {
				perror("PS2CDVD_STREAM_STOP in StopFunction");
			}
		}
		if (stats.stream_started == 1) {
			SetDigitalOutDemute(0);
			stats.stream_started = 0;
		}
		CDDADataClear();
		if (stats.fd > 0) {
			close(stats.fd);
			stats.fd = -1;
		}
	}
	return 1;
}

/*
 * Runs the state machine of the player: step is the step of the play thread, set to 1 in mode while the player
 * moves fast forward or back. Returns 1 when the play thread has to run again at once.
 */
int StatusControl(int *step, int *mode)
{
	int ret;
	int n, sec, cur, x, prev, i;
	int second; /* BCD, for the debug trace */
	int seeked;
	u_int t;

	ret = 0;
	n = 0;
	switch (stats.state) {
	case CDP_STATE_NONE:
		if (stats.thread_state != CDP_STATE_PLAY) {
			break;
		}
		if (stats.search != CDP_STATE_NONE) {
			stats.state = stats.search;
			break;
		}
		if (stats.unk_0B81 == 1) {
			stats.unk_0B81 = 0;
		} else {
			stats.unk_0B81 = 1;
		}
		ret = 1;
		break;
	case CDP_STATE_PLAY:
		Playfunction();
		ret = 1;
		*mode = 0;
		*step = 0;
		break;
	case CDP_STATE_PAUSE:
		if (StopFunction()) {
			stats.info = 0;
			stats.thread_state = CDP_STATE_PAUSE;
			stats.state = CDP_STATE_NONE;
			*step = 0;
		}
		break;
	case CDP_STATE_STOP:
		if (StopFunction()) {
			stats.info = 0;
			stats.thread_state = CDP_STATE_STOP;
			stats.state = CDP_STATE_NONE;
			stats.pos[2] = 0;
			stats.pos[1] = 0;
			stats.pos[3] = 0;
			stats.disc_pos[1] = 0;
			stats.disc_pos[2] = 0;
			stats.disc_pos[3] = 0;
			stats.index = 1;
			*step = 0;
		}
		break;
	case CDP_STATE_FORWARD:
		if (*step != 4) {
			stats.state = CDP_STATE_PLAY;
			break;
		}
		dspWriteBufferResetZero(DSP_RESET_FADEOUT);
		if (stats.thread_state == CDP_STATE_PLAY) {
			stats.lsn =
			    _sceCdPosToInt(stats.disc_pos[0], stats.disc_pos[1], stats.disc_pos[2], stats.disc_pos[3]);
			if (stats.lsn + CD_FRAMES < stats.lead_out) {
				stats.lsn += CD_FRAMES;
				stats.state = CDP_STATE_NONE;
				if (stats.volume_set == 1) {
					stats.volume_set = 0;
				}
				*mode = 1;
			} else {
				stats.state = CDP_STATE_STOP;
				stats.info = 1;
				stats.pos[0] = itob(stats.track_count + 1);
				switch (stats.repeat_mode) {
				case CDP_REPEAT_OFF:
					if (stats.play_mode != CDP_PLAY_NORMAL) {
						if (GetTocInfNum(stats.list_index + 1) >= 0) {
							SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_PLAY,
							    stats.list_index + 2);
						} else {
							stats.error = CDP_ERROR_DISC_END;
							if (stats.command_id != -1) {
								SetCommandRusult(stats.command_id, -1);
							}
						}
					} else {
						stats.error = CDP_ERROR_DISC_END;
						if (stats.command_id != -1) {
							SetCommandRusult(stats.command_id, -1);
						}
					}
					break;
				case CDP_REPEAT_ONE:
					SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_PLAY, stats.list_index + 1);
					break;
				case CDP_REPEAT_ALL:
					if (GetTocInfNum(stats.list_index + 1) >= 0) {
						SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_PLAY, stats.list_index + 2);
					} else {
						SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_PLAY, 1);
					}
					break;
				}
			}
		}
		sec = btoi(stats.disc_pos[1]) * CD_SECS + btoi(stats.disc_pos[2]) + 1;
		stats.disc_pos[1] = itob(sec / CD_SECS);
		stats.disc_pos[2] = itob(sec % CD_SECS);
		n = GetTocInfNum(stats.list_index);
		if (n == -1) {
			stats.error = CDP_ERROR_NO_TRACK;
			if (stats.command_id != -1) {
				SetCommandRusult(stats.command_id, -1);
			}
			stats.state = CDP_STATE_STOP;
			stats.info = 1;
			break;
		}
		GetTimeFlag = 0;
		if (stats.index) {
			sec = btoi(stats.pos[1]) * CD_SECS + btoi(stats.pos[2]) + 1;
			stats.pos[1] = itob(sec / CD_SECS);
			stats.pos[2] = itob(sec % CD_SECS);
			cur = (btoi(stats.disc_pos[1]) * CD_SECS + btoi(stats.disc_pos[2])) * CD_FRAMES;
			if (_sceCdPosToInt(stats.toc[n].pos[0], stats.toc[n].pos[1], stats.toc[n].pos[2],
			        stats.toc[n].pos[3])
			        + stats.toc[n].length
			    < cur) {
				if (stats.play_mode == CDP_PLAY_PROGRAM || stats.play_mode == CDP_PLAY_SHUFFLE) {
					ret = 1;
					GetTimeFlag = 1;
				} else {
					switch (stats.repeat_mode) {
					case CDP_REPEAT_ONE:
						stats.state = CDP_STATE_STOP;
						stats.info = 1;
						SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_PLAY, stats.list_index + 1);
						break;
					case CDP_REPEAT_OFF:
						GetTimeFlag = 1;
						break;
					case CDP_REPEAT_ALL:
						GetTimeFlag = 1;
						break;
					}
				}
			}
		} else {
			ret = 1;
			GetTimeFlag = 1;
		}
		if (v >= 6) {
			v = 0;
			ret = 1;
		} else {
			v++;
		}
		break;
	case CDP_STATE_REWIND:
		if (*step != 4) {
			stats.state = CDP_STATE_PLAY;
			break;
		}
		dspWriteBufferResetZero(DSP_RESET_FADEOUT);
		if (stats.thread_state == CDP_STATE_PLAY) {
			stats.lsn =
			    _sceCdPosToInt(stats.disc_pos[0], stats.disc_pos[1], stats.disc_pos[2], stats.disc_pos[3]);
			n = GetTocInfNum(stats.list_index);
			if (n == -1) {
				stats.error = CDP_ERROR_NO_TRACK;
				if (stats.command_id != -1) {
					SetCommandRusult(stats.command_id, -1);
				}
				stats.state = CDP_STATE_STOP;
				stats.info = 1;
				break;
			}
			if (_sceCdPosToInt(stats.toc[n].pos[0], stats.toc[n].pos[1], stats.toc[n].pos[2],
			        stats.toc[n].pos[3])
			    < stats.lsn - CD_FRAMES) {
				stats.lsn -= CD_FRAMES;
				stats.state = CDP_STATE_NONE;
				if (stats.volume_set == 1) {
					stats.volume_set = 0;
				}
				*mode = 1;
			} else if (stats.repeat_mode == CDP_REPEAT_ONE) {
				stats.state = CDP_STATE_STOP;
				stats.info = 1;
				SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_PLAY, stats.list_index + 1);
				break;
			} else if (stats.play_mode == CDP_PLAY_PROGRAM || stats.play_mode == CDP_PLAY_SHUFFLE) {
				stats.state = CDP_STATE_STOP;
				stats.info = 1;
				SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_PLAY, stats.list_index + 1);
				break;
			} else if (stats.list_index > 0) {
				prev = stats.list_index - 1;
				i = GetTocInfNum(prev);
				if (n - 1 != i) {
					if (stats.volume_set == 1) {
						stats.volume_set = 0;
					}
					i++;
					x = _sceCdPosToInt(stats.toc[i].pos[0], stats.toc[i].pos[1],
					    stats.toc[i].pos[2], stats.toc[i].pos[3]);
					stats.now.rel[0] = itob(stats.list[prev]);
					do {
						req.command = CDP_STREAM_SEEK;
						req.lsn = stats.lsn;
						if (ioctl(stats.fd, PS2CDVDIO_STREAM, &req) < 0) {
							SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_STOP, 0);
							break;
						}
					} while (!seeked); /* NOTE: bug: seeked is never set */
					readSUBQ();
				}
				stats.list_index = prev;
				stats.pos[0] = itob(stats.list[prev]);
				*mode = 1;
			} else {
				stats.error = CDP_ERROR_FIRST_TRACK;
				if (stats.command_id != -1) {
					SetCommandRusult(stats.command_id, -1);
				}
				stats.state = CDP_STATE_STOP;
				stats.info = 1;
				stats.pos[0] = itob(stats.track_count + 1);
				break;
			}
		}
		sec = btoi(stats.disc_pos[1]) * CD_SECS + btoi(stats.disc_pos[2]) - 1;
		stats.disc_pos[1] = itob(sec / CD_SECS);
		stats.disc_pos[2] = itob(sec % CD_SECS);
		if (stats.index) {
			sec = btoi(stats.pos[1]) * CD_SECS + btoi(stats.pos[2]) - 1;
			stats.pos[1] = itob(sec / CD_SECS);
			stats.pos[2] = itob(sec % CD_SECS);
			second = stats.toc[n].pos[2];
			CDP_DPRINTF(("StatusControl: track %d starts at second %02x\n", n, second));
			GetTimeFlag = 0;
			x = _sceCdPosToInt(stats.toc[n].pos[0], stats.toc[n].pos[1], second, stats.toc[n].pos[3]);
			if (sec < 0) {
				x = itob(stats.list[stats.list_index]);
				n = GetTocInfNum(stats.list_index);
				if (x != 0) {
					t = (btoi(stats.disc_pos[1]) * CD_SECS + btoi(stats.disc_pos[2])) * CD_FRAMES;
					t = (t
					        - _sceCdPosToInt(stats.toc[n].pos[0], stats.toc[n].pos[1],
					            stats.toc[n].pos[2], stats.toc[n].pos[3]))
					    / CD_FRAMES;
					stats.pos[0] = x;
					stats.pos[1] = itob(t / CD_SECS);
					stats.pos[2] = itob(t % CD_SECS);
				}
			}
		} else {
			ret = 1;
			GetTimeFlag = 1;
		}
		if (v >= 6) {
			v = 0;
			ret = 1;
		} else {
			v++;
		}
		break;
	}
	return ret;
}

/* Sets the reading mode of the stream. */
int CDDAInit(void)
{
	req.trycount = 1;
	req.spindlctrl = 2;
	req.datapattern = 0;
	return 0;
}

/* Clears the PCM buffer and the sound buffer. */
int CDDADataClear(void)
{
	memset(pcmBuf, 0, sizeof(pcmBuf));
	dspWriteBufferResetZero(DSP_RESET_FADEOUT);
	return 0;
}
