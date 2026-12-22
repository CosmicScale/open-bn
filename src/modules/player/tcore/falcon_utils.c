/*
 * Steps of the check-out to a Falcon device and of the check-in from it.
 */
#include <sys/types.h>
#include <stdlib.h>
#include <string.h>
#include <netinet/in.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_error_map.h"
#include "pdlcm.h"
#include "falcon_utils.h"
#include "../nwwm/nwwmee/nwwm.h"

/* The size of a block of a file on the device. */
#define FALCON_BLOCK_SIZE 16384

static int get_falcon_codec_info(struct falcon_codec *codec);

/* Reads the identity, the free space and the next file number of the device of context. */
tc_result_t falcon_co_init(struct falcon_co_context *context)
{
	int fd = context->progress.fd;
	FALCON_DEVICE_INFO info;
	struct falcon_track *track = &context->track;

	if (!FalconGetDeviceInfo(fd, &info)) {
		write_log(TC_LOG_ERR, "%s() %d FalconGetDeviceInfo()", __FUNCTION__, __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	memcpy(track->mgid, info.mgid, sizeof(track->mgid));
	strcpy(context->track.pd_id, "nwwm");
	track->fno = FalconFileCount(fd);
	if (track->fno < 0) {
		write_log(TC_LOG_ERR, "%s() %d FalconFileCount() fno = %d", __FUNCTION__, __LINE__, track->fno);
		return TC_ERR_DEVICE_IO;
	}
	track->fno++;
	track->space = FalconFileSpace(fd);
	if (track->space < 0) { /* NOTE: bug: space is unsigned, the test is never true */
		write_log(TC_LOG_ERR, "%s() %d FalconFileSpace()", __FUNCTION__, __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	return TC_OK;
}

/* The mutual authentication of the check-out with the device of context. */
tc_result_t falcon_co_auth(struct falcon_co_context *context)
{
	int fd = context->progress.fd;
	lcm_vmc_co_cont_t cont;
	struct falcon_command command;
	tc_result_t result;

	cont.pd_id_p = context->track.pd_id;
	if ((result = tc_error_map(lcm_vmc_co_auth_step1(&cont, &context->track.drm_data), "lcm_vmc_co_auth_step1()"))
	    != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d lcm_vmc_co_auth_step1() tc_result_t = %d", __FUNCTION__, __LINE__,
		    result);
		return result;
	}
	memset(&command, 0, sizeof(command));
	command.type = FALCON_AUTH_REQ;
	command.length = htonl(24);
	memcpy(command.data, cont.random, sizeof(cont.random));
	command.data[23] = cont.generation;
	if (!FalconSendCommand(fd, &command)) {
		write_log(TC_LOG_ERR, "%s() %d FalconSendCommand() Failed to send Checkout challenge.", __FUNCTION__,
		    __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	memset(&command, 0, sizeof(command));
	command.type = FALCON_AUTH_ACK;
	command.length = htonl(40);
	if (!FalconReceiveCommand(fd, &command)) {
		write_log(TC_LOG_ERR, "%s() %d FalconReceiveCommand() Failed to receive checkout response.",
		    __FUNCTION__, __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	memcpy(cont.response, command.data, sizeof(cont.response) + sizeof(cont.seed));
	if ((result = tc_error_map(lcm_vmc_co_auth_step2(context->track.mgid, &cont, &context->track.drm_data),
	         "lcm_vmc_co_auth_step2()"))
	    != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d lcm_vmc_co_auth_step2() tc_result_t = %d", __FUNCTION__, __LINE__,
		    result);
		return result;
	}
	memset(&command, 0, sizeof(command));
	command.type = FALCON_CONTENTS_KEY_IND;
	command.length = htonl(32);
	memcpy(command.data, cont.cid_ckey, sizeof(cont.cid_ckey));
	if (!FalconSendCommand(fd, &command)) {
		write_log(TC_LOG_ERR, "%s() %d FalconSendCommand() Failed to send Checkout challenge.", __FUNCTION__,
		    __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	return TC_OK;
}

/* Creates the file of the track on the device with its names, before its data is sent. */
tc_result_t falcon_co_send_data_prepare(struct falcon_co_context *context, struct falcon_track_name *name)
{
	int fd = context->progress.fd;
	struct falcon_track *track = &context->track;
	static u_char apdx[256];
	int codec;
	tc_result_t result;

	if ((result = tc_error_map(lcm_nwwm_get_iv(context->track.iv, &context->track.drm_data), "lcm_nwwm_get_iv()"))
	    != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d lcm_nwwm_get_iv() tc_result_t = %d", __FUNCTION__, __LINE__, result);
		return result;
	}
	memset(apdx, 0, sizeof(apdx));
	apdx[0] = 2;
	apdx[1] = 1;
	if ((codec = get_falcon_codec_info(&context->track.codec)) < 0) {
		write_log(TC_LOG_ERR, "%s() %d get_falcon_codec_info() error", __FUNCTION__, __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	if (FalconWriteFileLength(fd, track->file_size, track->fno, codec, apdx) < 0) {
		write_log(TC_LOG_ERR, "%s() %d FalconWriteFileLength() error", __FUNCTION__, __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	track->stopped = 0;
	if (name->title != NULL) {
		if (!FalconWriteMusicTitle(fd, track->fno, name->title, strlen(name->title) + 1)) {
			write_log(TC_LOG_ERR, "%s() %d FalconWriteMusicTitle() error", __FUNCTION__, __LINE__);
			falcon_cancel_falcon_progress(&context->progress);
			return TC_ERR_DEVICE_IO;
		}
		track->has_title = 1;
	} else
		track->has_title = 0;
	if (name->artist != NULL) {
		if (!FalconWriteMusicArtist(fd, track->fno, name->artist, strlen(name->artist) + 1)) {
			write_log(TC_LOG_ERR, "%s() %d FalconWriteMusicArtist() error", __FUNCTION__, __LINE__);
			falcon_cancel_falcon_progress(&context->progress);
			return TC_ERR_DEVICE_IO;
		}
		track->has_artist = 1;
	} else
		track->has_artist = 0;
	track->buffered = 0;
	track->buffered_blocks = 0;
	track->written = 0;
	track->sent = 0;
	track->sent_blocks = 0;
	return TC_OK;
}

/* Encrypts the size bytes at data and writes them to the file of the track on the device. */
tc_result_t falcon_co_send_data(struct falcon_co_context *context, u_char *data, int *size_p)
{
	int fd = context->progress.fd;
	struct falcon_track *track = &context->track;
	u_char iv[8];
	int block;
	tc_result_t result;

	memcpy(iv, data + *size_p - sizeof(iv), sizeof(iv));
	if ((result = tc_error_map(lcm_vmc_get_vmc_data(data, *size_p, context->track.iv, &context->track.drm_data),
	         "lcm_vmc_get_vmc_data()"))
	    != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d lcm_vmc_get_vmc_data() tc_result_t = %d", __FUNCTION__, __LINE__,
		    result);
		return result;
	}
	memcpy(track->iv, iv, sizeof(iv));
	block = track->written / FALCON_BLOCK_SIZE;
	if (track->written + *size_p >= track->file_size)
		block = -1; /* the last block */
	if (FalconWriteFile(fd, data, *size_p, block) < 0) {
		write_log(TC_LOG_ERR, "%s() %d FalconWriteFile() error", __FUNCTION__, __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	return TC_OK;
}

/* Reads the identity of the device and removes from it the files of the content of track. */
tc_result_t falcon_ci_init(struct falcon_progress *progress, struct falcon_track *track)
{
	int fd = progress->fd;
	FALCON_DEVICE_INFO info;
	FALCON_CHECKOUT music;
	int fno;
	int count;

	if (!FalconGetDeviceInfo(fd, &info)) {
		write_log(TC_LOG_ERR, "%s() %d FalconGetDeviceInfo() error", __FUNCTION__, __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	memcpy(track->mgid, info.mgid, sizeof(track->mgid));
	strcpy(track->pd_id, "nwwm");
	if ((count = FalconFileCount(fd)) < 0) {
		write_log(TC_LOG_ERR, "%s() %d FalconFileCount() error", __FUNCTION__, __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	if (count == 0)
		return TC_OK;
	for (fno = 1; fno < count + 1; fno++) {
		if (FalconGetMusicInfo(fd, fno, &music) < 0) {
			write_log(TC_LOG_ERR, "%s() %d FalconGetMusicInfo() error", __FUNCTION__, __LINE__);
			return TC_ERR_DEVICE_IO;
		}
		if (memcmp(track->content_id, music.content_id, sizeof(track->content_id)) == 0) {
			if (FalconDeleteFile(fd, fno) < 0) {
				write_log(TC_LOG_ERR, "%s() %d FalconDeleteFile() error", __FUNCTION__, __LINE__);
				return TC_ERR_DEVICE_IO;
			}
			if ((count = FalconFileCount(fd)) < 0) {
				write_log(TC_LOG_ERR, "%s() %d FalconFileCount() error", __FUNCTION__, __LINE__);
				return TC_ERR_DEVICE_IO;
			}
			if (count == 0)
				return TC_OK;
			fno = 0;
		}
	}
	return TC_OK;
}

/* The mutual authentication of the check-in of track with the device of progress. */
tc_result_t falcon_ci_auth(struct falcon_progress *progress, struct falcon_track *track)
{
	int fd = progress->fd;
	lcm_vmc_ci_cont_t cont;
	struct falcon_command command;
	tc_result_t result;

	cont.pd_id_p = track->pd_id;
	cont.content_id_p = track->content_id;
	cont.vmc_id_p = track->mgid;
	if ((result = tc_error_map(lcm_vmc_ci_auth_step1(&cont, &track->drm_data), "lcm_vmc_ci_auth_step1()"))
	    != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d lcm_vmc_ci_auth_step1() tc_result_t = %d", __FUNCTION__, __LINE__,
		    result);
		return result;
	}
	memset(&command, 0, sizeof(command));
	command.type = FALCON_CHECK_CONTENTS_REQ;
	command.length = htonl(40);
	memcpy(command.data, cont.random, sizeof(cont.random));
	memcpy(command.data + sizeof(cont.random), track->content_id, sizeof(track->content_id));
	command.data[39] = cont.generation;
	if (!FalconSendCommand(fd, &command)) {
		write_log(TC_LOG_ERR, "%s() %d FalconSendCommand()", __FUNCTION__, __LINE__);
		return result; /* NOTE: bug: result is TC_OK here, the failure is not reported */
	}
	memset(&command, 0, sizeof(command));
	command.type = FALCON_CHECK_CONTENTS_ACK;
	command.length = htonl(24);
	if (!FalconReceiveCommand(fd, &command)) {
		write_log(TC_LOG_ERR, "%s() %d FalconRecieveCommand()", __FUNCTION__, __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	memcpy(cont.response, command.data, sizeof(cont.response));
	if ((result = tc_error_map(lcm_vmc_ci_auth_step2(&cont, &track->drm_data), "lcm_vmc_ci_auth_step2()"))
	    != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d lcm_vmc_ci_auth_step2() tc_result_t = %d", __FUNCTION__, __LINE__,
		    result);
		return result;
	}
	return TC_OK;
}

/* The codec code of the device for the ATRAC3 track of codec: the sampling flag and the bit rate, or -1. */
static int get_falcon_codec_info(struct falcon_codec *codec)
{
	int code = codec->lp ? 0x180 : 0x100;

	switch (codec->bitrate) {
	case 176:
		code |= 0x70;
		break;
	case 146:
		code |= 0x60;
		break;
	case 132:
		code |= 0x50;
		break;
	case 105:
		code |= 0x40;
		break;
	case 94:
		code |= 0x30;
		break;
	case 66:
		code |= 0x20;
		break;
	case 47:
		code |= 0x10;
		break;
	case 33:
		break;
	default:
		code = -1;
		write_log(TC_LOG_ERR, "%s() %d Unsupported AT3 bitrate (%d)", __FUNCTION__, __LINE__, codec->bitrate);
		break;
	}
	return code;
}

/* Stops the transfer in progress on the device. */
tc_result_t falcon_cancel_falcon_progress(struct falcon_progress *progress)
{
	if (!FalconReadWriteStop(progress->fd)) {
		write_log(TC_LOG_ERR, "%s() %d FalconReadWriteStop() error", __FUNCTION__, __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	return TC_OK;
}
