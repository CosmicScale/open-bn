/*
 * Opening and closing of an MQT file: the MQT context holds the open file, the wrapper of the MQT library around
 * it and the information on its tracks in the types of the core.
 */
#include <sys/types.h>
#include <errno.h>
#include <stdlib.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_mqt.h"
#include "tc_get_contents_info.h"
#include "tc_system.h"
#include "track_context.h"
#include "tc_init_context.h"

/* The size of the buffer a track is read with when its format does not ask for another one. */
#define MIN_BUF_SIZE 0x10000

static tc_result_t init_mqt_info(tc_mqt_context_t *mqt_context_p);
static tc_result_t init_min_buf_size(tc_mqt_context_t mqt_context, unsigned int track_no, size_t *min_buf_size_p);
static tc_result_t init_mqt_track_info(MQTInf mqt_inf, tc_mqt_context_t *mqt_context_p);

/*
 * Opens the MQT library on the file of mqt_context and fills in the information on its tracks. Returns TC_OK, or
 * the result of the MQT library or TC_ERR_OUT_OF_MEM, logged with the line.
 */
tc_result_t init_mqt_context(tc_mqt_context_t mqt_context)
{
	tc_result_t result;
	int line;

	result = mfCInit(mqt_context->fd, &mqt_context->mqt_wrapper);
	if (result != TC_OK) {
		line = __LINE__;
		goto end;
	}
	if ((result = init_mqt_info(&mqt_context)) != TC_OK) {
		line = __LINE__;
		goto release;
	}
	/*
	 * The contexts of the tracks start out NULL: calloc() clears them.
	 */
	mqt_context->tracks = calloc(mqt_context->mqt_info.ntracks, sizeof(tc_track_context_t));
	if (mqt_context->tracks == NULL) {
		result = TC_ERR_OUT_OF_MEM;
		line = __LINE__;
		free(mqt_context->mqt_info.track_info_p);
		goto release;
	}

	mqt_context->pos = -1;
	mqt_context->is_initialized = TC_TRUE;
	return TC_OK;

release:
	mfCRelease(mqt_context->mqt_wrapper);
end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/*
 * Fills in the information on the MQT file *mqt_context_p and on its tracks. Returns TC_OK, or the result of the
 * MQT library or TC_ERR_OUT_OF_MEM or the result of init_mqt_track_info(), logged with the line.
 */
static tc_result_t init_mqt_info(tc_mqt_context_t *mqt_context_p)
{
	MQTInf mqt_inf;
	tc_result_t result;
	int line;

	mqt_inf.track_inf = malloc(mfCGetNTracks((*mqt_context_p)->mqt_wrapper) * sizeof(MQTTrkInf));
	if (mqt_inf.track_inf == NULL) {
		line = __LINE__;
		result = TC_ERR_OUT_OF_MEM;
		goto end;
	}

	result = mfCGetMQTInfo((*mqt_context_p)->mqt_wrapper, &mqt_inf);
	if (result != TC_OK) {
		line = __LINE__;
		goto error;
	}

	/*
	 * The number of tracks and the duration are copied as they are; the information on each track is converted
	 * by init_mqt_track_info() into the array track_info_p.
	 */
	(*mqt_context_p)->mqt_info.ntracks = mqt_inf.track_num;
	(*mqt_context_p)->mqt_info.duration = mqt_inf.duration;

	/*
	 * mqt_inf is still needed by init_mqt_track_info(): its track_inf is freed only after it.
	 */
	(*mqt_context_p)->mqt_info.track_info_p = malloc(mqt_inf.track_num * sizeof(tc_mqt_track_info_t));
	if ((*mqt_context_p)->mqt_info.track_info_p == NULL) {
		line = __LINE__;
		result = TC_ERR_OUT_OF_MEM;
		goto error;
	}
	if ((result = init_mqt_track_info(mqt_inf, mqt_context_p)) != TC_OK) {
		free((*mqt_context_p)->mqt_info.track_info_p);
		line = __LINE__;
		goto error;
	}

	free(mqt_inf.track_inf);
	return TC_OK;

error:
	free(mqt_inf.track_inf);
end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/* Sets *min_buf_size_p to the size of the buffer the ATRAC3 track track_no of mqt_context is read with. */
static tc_result_t init_min_buf_size(tc_mqt_context_t mqt_context, unsigned int track_no, size_t *min_buf_size_p)
{
	*min_buf_size_p = MIN_BUF_SIZE;
	return TC_OK;
}

/*
 * Converts the information mqt_inf of the MQT library on the tracks of *mqt_context_p into the types of the core.
 * Returns TC_OK, or TC_ERR_MQT_CORRUPT, logged.
 */
static tc_result_t init_mqt_track_info(MQTInf mqt_inf, tc_mqt_context_t *mqt_context_p)
{
	tc_mqt_track_info_t *track_info_p;
	unsigned int i;

	track_info_p = (*mqt_context_p)->mqt_info.track_info_p;
	for (i = 0; i < (*mqt_context_p)->mqt_info.ntracks; i++, track_info_p++) {
		switch (mqt_inf.track_inf[i].media) {
		case MQT_MEDIA_AUDIO:
			track_info_p->media_data = TC_TRACK_MEDIA_DATA_AUDIO;
			break;
		case MQT_MEDIA_UNKNOWN:
			track_info_p->media_data = TC_TRACK_MEDIA_DATA_UNKNOWN;
			break;
		case MQT_MEDIA_VIDEO:
			track_info_p->media_data = TC_TRACK_MEDIA_DATA_VIDEO;
			break;
		default:
			track_info_p->media_data = TC_TRACK_MEDIA_DATA_UNKNOWN;
			break;
		}

		switch (mqt_inf.track_inf[i].format) {
		case MQT_FORMAT_ATRAC3:
			track_info_p->codec = TC_TRACK_CODEC_AT3;
			if (init_min_buf_size(*mqt_context_p, i, &track_info_p->min_buf_size) != TC_OK) {
				write_log(TC_LOG_ERR,
				    "%s() init_min_buf_size() unknown bitrate"); /* NOTE: bug: no argument */
				return TC_ERR_MQT_CORRUPT;
			}
			break;
		case MQT_FORMAT_UNKNOWN:
			track_info_p->codec = TC_TRACK_CODEC_UNKNOWN;
			track_info_p->min_buf_size = 0;
			break;
		case MQT_FORMAT_MPEG4:
			track_info_p->codec = TC_TRACK_CODEC_MPEG4;
			track_info_p->min_buf_size = 0;
			break;
		case MQT_FORMAT_JPEG:
			track_info_p->codec = TC_TRACK_CODEC_JPEG;
			track_info_p->min_buf_size = mfCGetRequiredSize((*mqt_context_p)->mqt_wrapper, i);
			break;
		default:
			track_info_p->codec = TC_TRACK_CODEC_UNKNOWN;
			track_info_p->min_buf_size = 0;
			break;
		}

		track_info_p->encrypted = mqt_inf.track_inf[i].encrypted;
	}
	return TC_OK;
}

/*
 * Opens the MQT file mqt_path and sets *mqt_context_p to a new MQT context on it. Returns TC_OK, or
 * TC_ERR_OUT_OF_MEM, TC_ERR_MQT_NOT_FOUND, TC_ERR_MQT_IO, TC_ERR_FATAL or the result of init_mqt_context(), logged.
 */
tc_result_t tc_init_mqt_context(const char *mqt_path, tc_mqt_context_t *mqt_context_p)
{
	tc_result_t result;

	*mqt_context_p = malloc(sizeof(struct tc_mqt_context));
	if (*mqt_context_p == NULL) {
		write_log(TC_LOG_ERR, "%s() memory allocation error(mqt_context)", __FUNCTION__);
		return TC_ERR_OUT_OF_MEM;
	}

	(*mqt_context_p)->fd = tc_open_rdonly(mqt_path);
	if ((*mqt_context_p)->fd < 0) {
		free(*mqt_context_p);
		write_log(TC_LOG_ERR, "%s() Can't open MQT file", __FUNCTION__);
		switch (errno) {
		case EACCES:
		case EROFS:
		case ELOOP:
			return TC_ERR_MQT_IO;
		case ENOENT:
		case EFAULT:
		case ENOTDIR:
		case EISDIR:
		case ETXTBSY:
			return TC_ERR_MQT_NOT_FOUND;
		case ENOMEM:
			return TC_ERR_OUT_OF_MEM;
		default:
			return TC_ERR_FATAL;
		}
	}

	result = init_mqt_context(*mqt_context_p);
	if (result != TC_OK) {
		tc_close((*mqt_context_p)->fd);
		free(*mqt_context_p);
		write_log(TC_LOG_ERR, "%s() init_mqt_context() tc_result_t = [%d]", __FUNCTION__, result);
		return result;
	}
	return TC_OK;
}

/* Closes the MQT file of mqt_context and frees the context. Returns TC_OK, or TC_ERR_MQT_IO. */
tc_result_t tc_fin_mqt_context(tc_mqt_context_t mqt_context)
{
	unsigned int i;

	if (mqt_context->is_initialized) {
		for (i = 0; i < mqt_context->mqt_info.ntracks; i++) {
			fin_track_context(mqt_context, i);
		}
		free(mqt_context->tracks);
		free(mqt_context->mqt_info.track_info_p);
		mfCRelease(mqt_context->mqt_wrapper);
	}

	if (tc_close(mqt_context->fd) < 0) {
		tc_close(mqt_context->fd); /* NOTE: bug: the file is closed twice */
		free(mqt_context);
		return TC_ERR_MQT_IO;
	}
	free(mqt_context);
	return TC_OK;
}
