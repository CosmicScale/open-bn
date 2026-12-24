/*
 * The file API of the Net MD recorders: each call opens the AV/C descriptor it needs, reads or writes its info
 * block and closes it again. A read that fails is retried once after opening the descriptor (the recorder keeps
 * the last one open).
 */
#include <sys/types.h>
#include <string.h>

#include "../../sonyusb.h"
#include "NetMDAPI.h"
#include "AVC.h"

/* The mode of NetMDPlayAudio: FORWARD, the normal play of the AV/C PLAY command. */
#define NETMD_PLAY 0x75

/* Whether the two bytes at str are a Shift-JIS character. */
static int IS2BYTE(unsigned char *str)
{
	if (((str[0] >= 0x81 && str[0] <= 0x9f) || (str[0] >= 0xe0 && str[0] <= 0xfc))
	    && ((str[1] >= 0x40 && str[1] <= 0x7e) || (str[1] >= 0x80 && str[1] <= 0xfc)))
		return 1;
	return 0;
}

/* The number of half-width (1-byte) characters of str. */
int HalfCount(char *str)
{
	int count = 0;

	while (*str) {
		if (IS2BYTE((unsigned char *)str)) {
			str += 2;
		} else {
			str++;
			count++;
		}
	}
	return count;
}

int NetMDEnumerateDevice(void)
{
	return SonyUsbEnumerateDevices();
}

int NetMDGetDeviceName(int index, int *device)
{
	if (device == NULL) {
		return 0;
	}
	return SonyUsbGetDeviceName(index, device);
}

int NetMDGetDiscCount(int fd)
{
	int count = 1;

	if (ReadMediaAndEditStatusInfoBlock(fd, &count)) {
		return count;
	}
	if (OpenDiscSubunitStatusDescriptorToRead(fd) && ReadMediaAndEditStatusInfoBlock(fd, &count)) {
		return count;
	}
	return -1;
}

int NetMDGetRecordingParameters(int fd, char *codec, int *channels, int *bitrate, unsigned char *unknown)
{
	unsigned char format;
	unsigned char mono;

	if (!OpenDiscSubunitStatusDescriptorToRead(fd) || !ReadPlugConfigurationInfoBlock(fd, &format, &mono, unknown)
	    || !CloseDiscSubunitStatusDescriptor(fd)) {
		return 0;
	}
	if (format == NETMD_FORMAT_LP2) {
		strcpy(codec, "AT3");
		*bitrate = 132000;
	} else if (format == NETMD_FORMAT_LP4) {
		strcpy(codec, "AT3");
		*bitrate = 66000;
	} else if (format == NETMD_FORMAT_SP) {
		strcpy(codec, "AT1");
		if (mono == 0) {
			*bitrate = 292000;
		} else {
			*bitrate = 146000;
		}
	}
	if (mono) {
		*channels = 1;
	} else {
		*channels = 2;
	}
	return 1;
}

int NetMDOpen(char *device, int *fd)
{
	if (device == NULL || fd == NULL) {
		return 0;
	}
	return SonyUsbOpen(device, fd);
}

int NetMDClose(int fd)
{
	return SonyUsbClose(fd) != 0;
}

int NetMDGetDiscName(int fd, char *name, int kind)
{
	if (name == NULL) {
		return 0;
	}
	if (OpenDescriptorToRead(fd, NETMD_DESC_DISC_TITLE) && ReadInfoBlockForDiscTitle(fd, name, kind)) {
		return CloseDescriptor(fd, NETMD_DESC_DISC_TITLE) != 0;
	}
	return 0;
}

int NetMDGetCharacterCode(int fd, unsigned char *code, int kind)
{
	if (code == NULL) {
		return 0;
	}
	if (OpenDescriptorToRead(fd, NETMD_DESC_DISC_TITLE) && ReadInfoBlockForCharacterCode(fd, code, kind)) {
		return CloseDescriptor(fd, NETMD_DESC_DISC_TITLE) != 0;
	}
	return 0;
}

/* Replaces the disc title; the old title is read first for its length. */
int NetMDSetDiscName(int fd, char *name, int kind, unsigned char charset)
{
	char old[1792];
	unsigned short length;
	int descriptor;

	if (name == NULL) {
		return 0;
	}
	descriptor = kind ? NETMD_DESC_TITLE_HALF : NETMD_DESC_TITLE_FULL;
	if (!NetMDGetDiscName(fd, old, kind)) {
		return 0;
	}
	if (kind) {
		length = strlen(old);
	} else {
		length = strlen(old) + HalfCount(old);
	}
	if (OpenDescriptorToWrite(fd, NETMD_DESC_DISC_TITLE)) {
		if (WriteInfoBlockForDiscTitle(fd, name, length, descriptor, charset)) {
			return CloseDescriptor(fd, NETMD_DESC_DISC_TITLE) != 0;
		}
		CloseDescriptor(fd, NETMD_DESC_DISC_TITLE);
	}
	return 0;
}

int NetMDPutCharacterCode(int fd, unsigned char code, int kind)
{
	int descriptor = kind ? NETMD_DESC_TITLE_HALF : NETMD_DESC_TITLE_FULL;

	if (OpenDescriptorToWrite(fd, NETMD_DESC_DISC_TITLE)) {
		if (WriteInfoBlockForCharacterCode(fd, code, descriptor)) {
			return CloseDescriptor(fd, NETMD_DESC_DISC_TITLE) != 0;
		}
		CloseDescriptor(fd, NETMD_DESC_DISC_TITLE);
	}
	return 0;
}

int NetMDWriteProtected(int fd, int *protect)
{
	if (OpenDescriptorToRead(fd, NETMD_DESC_DISC) && ReadDiscRecordableInformation(fd, protect)) {
		return CloseDescriptor(fd, NETMD_DESC_DISC) != 0;
	}
	return 0;
}

int NetMDDeleteFile(int fd, int track)
{
	if (track != 0) {
		return EraseAudioTrack(fd, track) ? 0 : -1;
	}
	return -2;
}

int NetMDPlayNthAudioTrack(int fd, int track)
{
	if (NetMDSearchAudioTrack(fd, track)) {
		return NetMDPlayAudio(fd, NETMD_PLAY) ? 0 : -1;
	}
	return -2;
}

int NetMDStopPlay(int fd)
{
	return Stop(fd, 0);
}

int NetMDStopRecord(int fd)
{
	return Stop(fd, 1) != 0;
}

int NetMDFileCount(int fd)
{
	int count;

	if (OpenDescriptorToRead(fd, NETMD_DESC_TRACKS) && ReadCurrentTotalNumberOfItemsInfoBlock(fd, &count)
	    && CloseDescriptor(fd, NETMD_DESC_TRACKS)) {
		return count;
	}
	return -1;
}

/* The space left on the disc: in seconds when kind is nonzero, otherwise in the units of the format. */
int NetMDFileSpace(int fd, int kind)
{
	NETMD_CAPACITY capacity;
	unsigned char format;
	unsigned char mono;
	unsigned char unknown;

	if (!OpenDescriptorToRead(fd, NETMD_DESC_DISC) || !ReadAVObjectTypeSpecificCapacityInfoBlock(fd, &capacity)
	    || !CloseDescriptor(fd, NETMD_DESC_DISC) || !OpenDiscSubunitStatusDescriptorToRead(fd)
	    || !ReadPlugConfigurationInfoBlock(fd, &format, &mono, &unknown) || !CloseDiscSubunitStatusDescriptor(fd)) {
		return -1;
	}
	if (format == NETMD_FORMAT_SP) {
		if (mono == 0) {
			if (kind) {
				capacity.remain *= 384;
			}
		} else if (mono == 1) {
			if (kind) {
				capacity.remain *= 192;
			} else {
				capacity.remain /= 2;
			}
		}
	} else if (format == NETMD_FORMAT_LP2) {
		if (kind) {
			capacity.remain *= 192;
		} else {
			capacity.remain /= 2;
		}
	} else if (format == NETMD_FORMAT_LP4) {
		if (kind) {
			capacity.remain *= 96;
		} else {
			capacity.remain /= 4;
		}
	}
	return capacity.remain;
}

int NetMDGetMusicTitle(int fd, int track, char *title, int kind)
{
	int descriptor = kind ? NETMD_DESC_TITLE_HALF : NETMD_DESC_TITLE_FULL;

	if (title == NULL) {
		return 0;
	}
	if (!ReadInfoBlockForAudioTrackTitle(fd, descriptor, track, title, NULL)) {
		if (!OpenDescriptorToRead(fd, descriptor)) {
			return 0;
		}
		if (!ReadInfoBlockForAudioTrackTitle(fd, descriptor, track, title, NULL)) {
			return 0;
		}
	}
	return 1;
}

int NetMDGetMusicAttribution(int fd, int track, NETMD_ATTR *attr)
{
	if (attr == NULL) {
		return 0;
	}
	if (!ReadInfoBlockForAudioRecordingParameter(fd, NETMD_DESC_TRACKS, track, attr)) {
		if (!OpenDescriptorToRead(fd, NETMD_DESC_TRACKS)) {
			return 0;
		}
		if (!ReadInfoBlockForAudioRecordingParameter(fd, NETMD_DESC_TRACKS, track, attr)) {
			return 0;
		}
	}
	if (!ReadInfoBlockForSizeIndicator(fd, NETMD_DESC_TRACKS, track, attr)) {
		return 0;
	}
	return ReadInfoBlockForTrackAttributes(fd, NETMD_DESC_TRACKS, track, attr) != 0;
}

int NetMDGetMusicDuration(int fd, int track, int *duration)
{
	NETMD_ATTR attr;

	if (!ReadInfoBlockForSizeIndicator(fd, NETMD_DESC_TRACKS, track, &attr)) {
		if (!OpenDescriptorToRead(fd, NETMD_DESC_TRACKS)) {
			return 0;
		}
		if (!ReadInfoBlockForSizeIndicator(fd, NETMD_DESC_TRACKS, track, &attr)) {
			return 0;
		}
	}
	*duration = attr.length;
	return 1;
}

int NetMDGetPlayCounter(int fd, int *track, int *position)
{
	if (track == NULL || position == NULL) {
		return 0;
	}
	if (!ReadCurrentPositionIndicatorInfoBlock(fd, track, position)) {
		if (!OpenDiscSubunitStatusDescriptorToRead(fd)) {
			return 0;
		}
		if (!ReadCurrentPositionIndicatorInfoBlock(fd, track, position)) {
			return 0;
		}
	}
	return 1;
}

int NetMDWriteMusicTitle(int fd, int track, char *title, int format, int kind, unsigned char charset)
{
	int descriptor = kind ? NETMD_DESC_TITLE_HALF : NETMD_DESC_TITLE_FULL;

	if (title == NULL) {
		return 0;
	}
	if (OpenDescriptorToWrite(fd, descriptor)) {
		if (WriteInfoBlockForAudioTrackTitle(fd, descriptor, track, title, 0, format, charset)) {
			return CloseDescriptor(fd, descriptor) != 0;
		}
		CloseDescriptor(fd, descriptor);
	}
	return 0;
}

/* Replaces the title of a track; the old title is read first for its length. */
int NetMDChangeMusicTitle(int fd, int track, char *title, int kind, unsigned char charset)
{
	char old[1792];
	int lp;
	unsigned short length;
	int format = 0;
	int descriptor = kind ? NETMD_DESC_TITLE_HALF : NETMD_DESC_TITLE_FULL;

	if (title == NULL) {
		return 0;
	}
	if (!OpenDescriptorToRead(fd, descriptor)
	    || !ReadInfoBlockForAudioTrackTitle(fd, descriptor, track, old, &lp)) {
		return 0;
	}
	if (!CloseDescriptor(fd, descriptor)) {
		return 0;
	}
	if (kind) {
		length = strlen(old);
	} else {
		length = strlen(old) + HalfCount(old);
	}
	if (lp) {
		length += 3; /* the "LP:" mark */
		format = NETMD_RECORD_ATRAC3_132;
	}
	if (OpenDescriptorToWrite(fd, descriptor)) {
		if (WriteInfoBlockForAudioTrackTitle(fd, descriptor, track, title, length, format, charset)) {
			return CloseDescriptor(fd, descriptor) != 0;
		}
		CloseDescriptor(fd, descriptor);
	}
	return 0;
}

/* The capacity of the disc, converted from the units of the recording format into seconds. */
int NetMDGetDeviceInfo(int fd, NETMD_CAPACITY *info)
{
	unsigned char format;
	unsigned char mono;
	unsigned char unknown;

	if (info == NULL) {
		return 0;
	}
	if (!OpenDescriptorToRead(fd, NETMD_DESC_DISC) || !ReadAVObjectTypeSpecificCapacityInfoBlock(fd, info)
	    || !CloseDescriptor(fd, NETMD_DESC_DISC) || !OpenDiscSubunitStatusDescriptorToRead(fd)
	    || !ReadPlugConfigurationInfoBlock(fd, &format, &mono, &unknown) || !CloseDiscSubunitStatusDescriptor(fd)) {
		return 0;
	}
	if (format == NETMD_FORMAT_SP) {
		if (mono == 0) {
			info->remain *= 384;
			info->total *= 384;
		} else if (mono == 1) {
			info->remain *= 192;
			info->total *= 192;
		}
	} else if (format == NETMD_FORMAT_LP2) {
		info->remain *= 192;
		info->total *= 192;
	} else if (format == NETMD_FORMAT_LP4) {
		info->remain *= 96;
		info->total *= 96;
	}
	return 1;
}

int NetMDGetMusicInfo(int fd, int track, NETMD_ATTR *info)
{
	if (info == NULL) {
		return -1;
	}
	if (NetMDGetMusicAttribution(fd, track, info)) {
		return NetMDGetMusicTitle(fd, track, info->title, 1) ? 0 : -1;
	}
	return -1;
}

int NetMDGetDiscOperatingModeStatus(int fd, int *mode)
{
	if (mode == NULL) {
		return 0;
	}
	if (!ReadOperatingModeInfoBlock(fd, mode)) {
		if (!OpenDiscSubunitStatusDescriptorToRead(fd)) {
			return 0;
		}
		if (!ReadOperatingModeInfoBlock(fd, mode)) {
			return 0;
		}
	}
	return 1;
}

/* The size a file of size bytes takes on the disc: whole blocks of a data part and a 16-byte header. */
int NetMDCalcFileSizeOnNetMD(unsigned int size, int unknown1, char *codec, int unknown3, unsigned short bitrate)
{
	unsigned int block;

	if (strcmp(codec, "AT3") == 0 && strcmp(codec, "AT1") == 0 && strcmp(codec, "PCM") == 0) {
		return -1;
	}
	if (strcmp(codec, "AT3") == 0) {
		switch (bitrate) {
		case 132:
		case 66:
			block = 16128;
			break;
		case 105:
			block = 16112;
			break;
		default:
			return -1;
		}
	} else if (strcmp(codec, "PCM") == 0) {
		block = size - 16;
	} else if (strcmp(codec, "AT1") == 0) {
		block = 16112;
	} else {
		return -1;
	}
	if (size % (block + 16) != 0) {
		return size / (block + 16) * block + block;
	}
	return size / (block + 16) * block;
}

void log_start(void)
{}

void log_end(void)
{}

void avclog_start(void)
{}

void avclog_end(void)
{}
