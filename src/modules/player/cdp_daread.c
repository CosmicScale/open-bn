/*
 * Reading of the disc while it plays: the position from the Q subchannel, the seek to a track and the search of
 * the next track at the end of one.
 */

#include "cdp_common.h"

static int debug_cnt;

int _sceCdGetError(void)
{
	return 0;
}

int _sceCddaStream(int mode, int sector, int count, u_char *buf)
{
	return 0;
}

int _sceCdReadSUBQ(u_char *q, u_char *stat)
{
	return 0;
}

int CDDAReadToDev(int sector, int count)
{
	return 0;
}

int CddaRead(int sector, int count, u_char *buf)
{
	return 0;
}

/* Splits size bytes of 16-bit stereo samples into the left and the right channel. */
void CddaDivide(u_char *src, u_int size, u_short *left, u_short *right)
{
	u_int i;

	size /= 4;
	for (i = 0; i < size; i++) {
		*left++ = src[0] | src[1] << 8;
		src += 2;
		*right++ = src[0] | src[1] << 8;
		src += 2;
	}
}

/* Moves play to the track at index track of the TOC, entry index of the play list. */
int SeekTrack(int index, int track)
{
	if (stats.search == CDP_STATE_NONE && stats.volume_set == 1) {
		stats.volume_set = 0;
	}
	stats.lsn = _sceCdPosToInt(stats.toc[track].pos[0], stats.toc[track].pos[1], stats.toc[track].pos[2],
	    stats.toc[track].pos[3]);
	stats.list_index = index;
	stats.pos[0] = itob(stats.list[index]);
	if (AddStreamBuff() == 0) {
		stats.error = CDP_ERROR_SEEK;
		if (stats.command_id != -1) {
			SetCommandRusult(stats.command_id, -1);
		}
		stats.state = CDP_STATE_STOP;
		stats.info = 1;
		return -1;
	}
	if (stats.search == CDP_STATE_NONE && stats.volume_set == 0) {
		stats.volume_set = 1;
	}
	return 0;
}

/* Reads the position of play and updates the state from it: 1 if it was read, -1 at the end of the play list. */
int PlayInfo(int set)
{
	u_char track;
	int i, ret;

	track = stats.index;
	ret = 0;
	switch (GetPlayInfo(stats.now.rel, &track)) {
	case 0:
		break;
	case 1:
		if (stats.play_mode) {
			for (i = 0; i < 256; i++) {
				if (itob(stats.list[i]) == stats.now.rel[0]) {
					stats.list_index = i;
					break;
				}
			}
		}
		SetPlayTime(stats.now, track, set);
		ret = 1;
		break;
	case 3:
		if (stats.search == CDP_STATE_REWIND) {
			return 1;
		}
		if (stats.repeat_mode == CDP_REPEAT_ONE) {
			stats.state = CDP_STATE_STOP;
			stats.info = 1;
			SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_PLAY, stats.list_index + 1);
			ret = -1;
			break;
		} else if (stats.play_mode == CDP_PLAY_NORMAL) {
			if (stats.list[stats.list_index] >= btoi(stats.now.rel[0])) {
				return 0;
			}
		}
		return 0;
	default:
		ret = 0;
		break;
	}
	return ret;
}

/* Copies the position just read to the position of play. */
void SetPlayTime(CDP_TRACK now, u_char track, int set)
{
	stats.index = track;
	if (set) {
		stats.disc_pos[0] = stats.now.pos[0];
		stats.disc_pos[1] = stats.now.pos[1];
		stats.disc_pos[2] = stats.now.pos[2];
		stats.disc_pos[3] = stats.now.pos[3];
		stats.pos[0] = stats.now.rel[0];
		stats.pos[1] = stats.now.rel[1];
		stats.pos[2] = stats.now.rel[2];
		stats.pos[3] = stats.now.rel[3];
	}
}

/*
 * Reads the Q subchannel twice and stores the position in pos (track, minute, second, frame relative to the
 * track, then at 8 the same absolute) and the index in *index. Returns 1, 3 when play moved to another track, 0
 * when nothing was read, a negative number for a bad read.
 */
int GetPlayInfo(u_char *pos, u_char *index)
{
	static int beforetime = 0;
	static int TimeRecv = 0;
	static int iChkTrackFlg = 0;
	u_char q[32];
	u_char q2[32];
	u_char stat[16];
	u_char oldtrack;
	int ret;
	int t, old, n;
	u_int cur;

	oldtrack = pos[0];
	ret = _sceCdReadSUBQ(q, stat);
	if (ret) {
		if (q[1] >= 0x9A) {
			return -10;
		}
		if (q[2] >= 0x9A) {
			return -11;
		}
		if (q[3] >= 0x9A) {
			return -12;
		}
		if (q[4] >= 0x9A) {
			return -13;
		}
		if (q[5] >= 0x9A) {
			return -14;
		}
		if (q[7] >= 0x9A) {
			return -15;
		}
		if (q[8] >= 0x9A) {
			return -16;
		}
		if (q[9] >= 0x9A) {
			return -17;
		}
		if ((q[0] & 0x0F) != 1) {
			return -2;
		}
		if (q[1] == 0) {
			return -20;
		}
		if (q[2] >= 0x99) {
			return -21;
		}
		if (q[4] >= 0x60) {
			return -22;
		}
		if (q[5] >= 0x75) {
			return -23;
		}
		if (q[6] != 0) {
			return -24;
		}
		if (q[8] >= 0x60) {
			return -25;
		}
		if (q[9] >= 0x75) {
			return -26;
		}
		ret = _sceCdReadSUBQ(q2, stat);
		if (ret == 0) {
			return 0;
		}
		if (pos[0] != q[1]) {
			ret = 3;
		}
		if (pos[0] != q[1]) {
			if (q[1] != q2[1]) {
				if (btoi(q[1]) + 1 != btoi(q2[1]) || btoi(q[1]) - 1 != btoi(q2[1])) {
					return -3;
				}
			}
			if (stats.search == CDP_STATE_REWIND && btoi(pos[0]) < btoi(q[1]) - 1) {
				return -4;
			}
			if (stats.search == CDP_STATE_FORWARD && btoi(pos[0]) > btoi(q[1])) {
				return -5;
			}
		} else if (stats.search == CDP_STATE_NONE) {
			old = btoi(pos[1]) * CD_SECS + btoi(pos[2]);
			t = btoi(q[3]) * CD_SECS + btoi(q[4]);
			if (t < old - 1 && t > old + 1) {
				if (t >= beforetime - 1 && t <= beforetime + 2) {
					if (TimeRecv >= 2) {
						TimeRecv = 0;
					} else {
						TimeRecv++;
						beforetime = t;
						return -7;
					}
				} else {
					beforetime = t;
					return -7;
				}
			}
			beforetime = t;
		}
		if (q[2] != q2[2]) {
			return -6;
		}
		pos[0] = q[1];
		if (q[3] == q2[3]) {
			pos[1] = q[3];
		}
		if (q[4] == q2[4]) {
			pos[2] = q[4];
		} else if (btoi(q[4]) + 1 == btoi(q2[4])) {
			pos[2] = q[4];
		} else if (q[4] == 0x59 && q2[4] == 0) {
			pos[2] = q[4];
		}
		pos[3] = q[5];
		pos[8] = q[1];
		if (q[7] == q2[7]) {
			pos[9] = q[7];
		}
		if (q[8] == q2[8]) {
			pos[10] = q[8];
		} else if (btoi(q[8]) + 1 == btoi(q2[8])) {
			pos[10] = q[8];
		} else if (q[8] == 0x59 && q2[8] == 0) {
			pos[10] = q[8];
		}
		pos[11] = q[9];
		if (q[2] == q2[2]) {
			*index = btoi(q[2]);
		}
	}
	if (ret == 1) {
		n = GetTocInfNum(stats.list_index);
		cur = _sceCdPosToInt(q[1], q[7], q[8], q[9]);
		if (cur >= _sceCdPosToInt(stats.toc[n].pos[0], stats.toc[n].pos[1], stats.toc[n].pos[2],
		               stats.toc[n].pos[3])
		        + stats.toc[n].length - 35) {
			if (iChkTrackFlg == 0) {
				ret = 3;
				iChkTrackFlg = 1;
			}
		} else {
			iChkTrackFlg = 0;
		}
		if (oldtrack != pos[0] && iChkTrackFlg == 0) {
			ret = 3;
			iChkTrackFlg = 1;
		}
	}
	return ret;
}
/* Moves play past the last entry of the play list: to the next entry, or back to the first when repeating. */
void LastTrackFind(void)
{
	stats.state = CDP_STATE_STOP;
	stats.info = 1;
	switch (stats.repeat_mode) {
	case CDP_REPEAT_OFF:
		if (stats.play_mode == CDP_PLAY_NORMAL || GetTocInfNum(stats.list_index + 1) < 0) {
			stats.error = CDP_ERROR_LAST_TRACK;
			if (stats.command_id != -1) {
				SetCommandRusult(stats.command_id, -1);
			}
		} else {
			SetCommandInnerQueue(CDP_TYPE_PLAY, CDP_CMD_PLAY, stats.list_index + 2);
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
