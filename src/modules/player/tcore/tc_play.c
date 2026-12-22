/*
 * Playback of an MQT track: the play context checks the usage right against the track and sets up
 * the renderer, which decrypts (and for ATRAC3 decodes) the track block by block.
 */
#include <sys/types.h>
#include <stdlib.h>
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_internal.h"
#include "tc_mqt.h"
#include "tc_dataloader.h"
#include "tc_system.h"
#include "ri.h"
#include "track_context.h"
#include "tc_get_contents_info.h"
#include "tc_init_context.h"
#include "tc_play.h"

static tc_result_t play_init_audio_at3(tc_play_context_t play_context, u_char *ur_data, int ur_size, char *secinfo,
    size_t secinfo_size);
static tc_result_t play_init_video_jpeg(tc_play_context_t play_context, u_char *ur_data, int ur_size, char *secinfo,
    size_t secinfo_size);
static tc_result_t check_at3_decoder(tc_play_context_t play_context);
static tc_result_t fin_at3_decoder(tc_play_context_t play_context);
static tc_result_t play_progress_audio_at3(tc_play_context_t play_context, u_char *buf, unsigned int *size_p);

/* The file a stream is written to; it is unlinked at once, so it lives only as long as it is open. */
#define STREAM_TMP_PATH "/opt1/MusicCh/openmg/stream.tmp"

/* The ATRAC3 sound units read and rendered at a time. */
#define AT3_SU_PER_BLOCK 16

/* The largest block of a picture rendered at a time. */
#define FRINGE_BLOCK_MAX 0x10000

/* The size of the DES blocks a picture is encrypted in, and of the IV that chains them. */
#define FRINGE_IV_SIZE 8

/*
 * Creates in *mqt_context_p an MQT context with no file behind it yet: the stream is appended to it
 * with tc_append_to_mqt until its header is complete.
 */
tc_result_t tc_init_mqt_context_for_streaming(tc_mqt_context_t *mqt_context_p)
{
	*mqt_context_p = malloc(sizeof(struct tc_mqt_context));
	if (*mqt_context_p == NULL) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_OUT_OF_MEM, __LINE__);
		return TC_ERR_OUT_OF_MEM;
	}

	(*mqt_context_p)->fd = tc_open_rdwr(STREAM_TMP_PATH);
	if ((*mqt_context_p)->fd < 0) {
		free(*mqt_context_p);
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_MQT_IO, __LINE__);
		return TC_ERR_MQT_IO;
	}
	if (tc_unlink(STREAM_TMP_PATH) < 0) {
		tc_close((*mqt_context_p)->fd);
		free(*mqt_context_p);
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_FATAL, __LINE__);
		return TC_ERR_FATAL;
	}

	(*mqt_context_p)->is_initialized = TC_FALSE;
	return TC_OK;
}

/*
 * Creates in *play_context_p the play context of track track_no of the open MQT file mqt_context
 * with the usage right at ur_path, which must belong to the service of the track.
 *
 * Returns TC_OK, or:
 *   TC_ERR_RIGHT_MISMATCH               the usage right is of another service;
 *   TC_ERR_MQT_TRACK_CODEC_UNKNOWN      the track is not ATRAC3 audio or a JPEG picture;
 *   TC_ERR_MQT_TRACK_MEDIA_DATA_UNKNOWN the track is neither audio nor video;
 *   the result of the step that failed otherwise.
 */
tc_result_t tc_play_init_context(tc_mqt_context_t mqt_context, unsigned int track_no, char *ur_path,
    tc_play_context_t *play_context_p)
{
	tc_result_t result;
	char service_id[3];
	tc_cid_t cid;
	u_char *ur_data;
	int ur_size;
	char *secinfo;
	size_t secinfo_size;

	*play_context_p = malloc(sizeof(struct tc_play_context));
	if (*play_context_p == NULL) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_OUT_OF_MEM, __LINE__);
		return TC_ERR_OUT_OF_MEM;
	}

	if ((result = tc_get_track_info(mqt_context, track_no, &(*play_context_p)->track_info)) != TC_OK) {
		free(*play_context_p);
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	(*play_context_p)->mqt_context = mqt_context;
	(*play_context_p)->track_no = track_no;
	memset((*play_context_p)->crypt.fringe_iv, 0, FRINGE_IV_SIZE);
	(*play_context_p)->time = 0;
	(*play_context_p)->seek_requested = TC_FALSE;
	(*play_context_p)->crypt.render.decoder = NULL;

	if ((result = load_ur_data(ur_path, &ur_data, &ur_size)) != TC_OK) {
		free(*play_context_p);
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}

	/* The usage right must be of the service the track was issued by. */
	if ((result = get_service_id((char *)ur_data, ur_size, service_id)) != TC_OK) {
		free(*play_context_p);
		tc_free_data(ur_data);
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	if ((result = get_track_cid(mqt_context, track_no, cid)) != TC_OK) {
		free(*play_context_p);
		tc_free_data(ur_data);
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	if (memcmp(service_id, cid, 1) != 0) {
		free(*play_context_p);
		tc_free_data(ur_data);
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_RIGHT_MISMATCH, __LINE__);
		return TC_ERR_RIGHT_MISMATCH;
	}

	if ((result = get_track_secinfo(mqt_context, track_no, &secinfo, &secinfo_size)) != TC_OK) {
		free(*play_context_p);
		tc_free_data(ur_data);
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}

	switch ((*play_context_p)->track_info.media_data) {
	case TC_TRACK_MEDIA_DATA_AUDIO:
		if ((*play_context_p)->track_info.codec == TC_TRACK_CODEC_AT3) {
			result = play_init_audio_at3(*play_context_p, ur_data, ur_size, secinfo, secinfo_size);
			if (result != TC_OK) {
				free(*play_context_p);
				tc_free_data(ur_data);
				write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
				return result;
			}
		} else {
			free(*play_context_p);
			tc_free_data(ur_data);
			write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_MQT_TRACK_CODEC_UNKNOWN,
			    __LINE__);
			return TC_ERR_MQT_TRACK_CODEC_UNKNOWN;
		}
		break;
	case TC_TRACK_MEDIA_DATA_VIDEO:
		if ((*play_context_p)->track_info.codec == TC_TRACK_CODEC_JPEG) {
			result = play_init_video_jpeg(*play_context_p, ur_data, ur_size, secinfo, secinfo_size);
			if (result != TC_OK) {
				free(*play_context_p);
				tc_free_data(ur_data);
				write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
				return result;
			}
		} else {
			free(*play_context_p);
			tc_free_data(ur_data);
			write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_MQT_TRACK_CODEC_UNKNOWN,
			    __LINE__);
			return TC_ERR_MQT_TRACK_CODEC_UNKNOWN;
		}
		break;
	default:
		free(*play_context_p);
		tc_free_data(ur_data);
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_MQT_TRACK_MEDIA_DATA_UNKNOWN,
		    __LINE__);
		return TC_ERR_MQT_TRACK_MEDIA_DATA_UNKNOWN;
	}

	tc_free_data(ur_data);
	return TC_OK;
}

/*
 * Renders the next block of the track into buf and returns its size in *size_p: 0 at the end of the
 * track. TC_ERR_MQT_NOT_READY (not logged) if the data of the block has not arrived yet.
 */
tc_result_t tc_play_progress(tc_play_context_t play_context, u_char *buf, unsigned int *size_p)
{
	tc_result_t result;
	unsigned int time;
	int size;
	unsigned int out_size;
	u_char *src;
	int src_size;
	unsigned int len;
	unsigned int n;

	switch (play_context->track_info.media_data) {
	case TC_TRACK_MEDIA_DATA_AUDIO:
		if (play_context->track_info.codec == TC_TRACK_CODEC_AT3) {
			result = play_progress_audio_at3(play_context, buf, size_p);
			if (result == TC_ERR_MQT_NOT_READY)
				return result;
			if (result != TC_OK) {
				write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
				return result;
			}
		}
		break;
	case TC_TRACK_MEDIA_DATA_VIDEO:
		if (play_context->track_info.codec == TC_TRACK_CODEC_JPEG) {
			result = mfCGetEncFringeData(play_context->mqt_context->mqt_wrapper, play_context->track_no,
			    &time, &size, &play_context->crypt);
			switch (result) {
			case TC_OK:
				break;
			case TC_ERR_END_OF_TRACK:
				*size_p = 0;
				return TC_OK;
			case TC_ERR_MQT_NOT_READY:
				return TC_ERR_MQT_NOT_READY;
			default:
				write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
				return result;
			}

			/*
			 * The picture is decrypted in whole DES blocks, at most FRINGE_BLOCK_MAX bytes at a
			 * time, each chained to the last cipher block of the one before; the tail that does
			 * not fill a DES block is not encrypted.
			 */
			src = mfCGetFringeBuf(play_context->mqt_context->mqt_wrapper, play_context->track_no);
			src_size = size;
			len = src_size / FRINGE_IV_SIZE * FRINGE_IV_SIZE;
			*size_p = 0;
			while (len != 0) {
				if (len < FRINGE_BLOCK_MAX)
					n = len;
				else
					n = FRINGE_BLOCK_MAX;
				result = render_fringe_convblk(buf, &out_size, src, n, play_context->crypt.fringe_iv,
				    &play_context->crypt.render);
				if (result != TC_OK) {
					write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
					return result;
				}
				buf += out_size;
				*size_p += out_size;
				memcpy(play_context->crypt.fringe_iv, &src[n - FRINGE_IV_SIZE], FRINGE_IV_SIZE);
				src += n;
				len -= n;
			}
			if (*size_p < src_size) {
				memcpy(buf, src, src_size - *size_p);
				*size_p = src_size;
			}
		}
		break;
	}
	return TC_OK;
}

/*
 * Appends size bytes of a stream at buf to the end of the file of mqt_context, leaving the file
 * position where it was. Once the file holds the whole header (the movie resource), the context is
 * initialized from it. Returns in *initialized_p whether the context is initialized.
 */
tc_result_t tc_append_to_mqt(tc_mqt_context_t mqt_context, u_char *buf, size_t size, tc_bool_t *initialized_p)
{
	tc_result_t result;
	off_t pos;
	unsigned int file_size;
	u_int64_t header_end;

	if ((pos = tc_lseek_cur(mqt_context->fd, 0)) < 0) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_FATAL, __LINE__);
		return TC_ERR_FATAL;
	}
	if (tc_lseek_end(mqt_context->fd, 0) < 0) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_FATAL, __LINE__);
		tc_lseek_set(mqt_context->fd, pos);
		return TC_ERR_FATAL;
	}
	if (tc_write(mqt_context->fd, buf, size) < 0) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_FATAL, __LINE__);
		tc_lseek_set(mqt_context->fd, pos);
		return TC_ERR_FATAL;
	}

	if (!mqt_context->is_initialized) {
		file_size = tc_lseek_end(mqt_context->fd, 0);
		/* Where the header ends can be read only once the file has its first 64 bytes. */
		if (file_size >= 64) {
			if (mqtFGetMovieResourceEndOffset(mqt_context->fd, &header_end) != 1) {
				write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_MQT_CORRUPT, __LINE__);
				tc_lseek_set(mqt_context->fd, pos);
				return TC_ERR_MQT_CORRUPT;
			}
			if (header_end <= file_size) {
				if ((result = init_mqt_context(mqt_context)) != TC_OK) {
					write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
					tc_lseek_set(mqt_context->fd, pos);
					return result;
				}
			}
		}
	}

	if (tc_lseek_set(mqt_context->fd, pos) < 0) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_FATAL, __LINE__);
		return TC_ERR_FATAL;
	}
	*initialized_p = mqt_context->is_initialized;
	return TC_OK;
}

tc_result_t tc_play_fin_context(tc_play_context_t play_context)
{
	tc_result_t result;

	switch (play_context->track_info.media_data) {
	case TC_TRACK_MEDIA_DATA_AUDIO:
		if (play_context->track_info.codec == TC_TRACK_CODEC_AT3) {
			if ((result = fin_at3_decoder(play_context)) != TC_OK) {
				write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
				return result;
			}
			if ((result = render_service_fin(&play_context->crypt.render)) != TC_OK) {
				write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
				return result;
			}
		}
		break;
	case TC_TRACK_MEDIA_DATA_VIDEO:
		if (play_context->track_info.codec == TC_TRACK_CODEC_JPEG) {
			if ((result = render_fringe_fin(&play_context->crypt.render)) != TC_OK) {
				write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
				return result;
			}
		}
		break;
	}
	free(play_context);
	return TC_OK;
}

/* Moves the playback to time ms; the next block rendered starts there. */
tc_result_t tc_seek(tc_play_context_t play_context, unsigned int time)
{
	play_context->seek_requested = TC_TRUE;
	play_context->time = time;
	return TC_OK;
}

/* Sets up the renderer of an ATRAC3 track for its bitrate and seeks to the start of the track. */
static tc_result_t play_init_audio_at3(tc_play_context_t play_context, u_char *ur_data, int ur_size, char *secinfo,
    size_t secinfo_size)
{
	tc_result_t result;
	tc_at3_info_t at3_info;

	if (tc_get_audio_info(play_context->mqt_context, play_context->track_no, &at3_info) != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_MQT_CORRUPT, __LINE__);
		return TC_ERR_MQT_CORRUPT;
	}

	switch (at3_info.bitrate) {
	case TC_AT3_BITRATE_33K:
		play_context->at3_bitrate = 0;
		play_context->at3_mode = 1;
		break;
	case TC_AT3_BITRATE_47K:
		play_context->at3_bitrate = 1;
		play_context->at3_mode = 1;
		break;
	case TC_AT3_BITRATE_66K:
		play_context->at3_bitrate = 2;
		play_context->at3_mode = 1;
		break;
	case TC_AT3_BITRATE_94K:
		play_context->at3_bitrate = 3;
		play_context->at3_mode = 1;
		break;
	case TC_AT3_BITRATE_105K:
		play_context->at3_bitrate = 4;
		play_context->at3_mode = 0;
		break;
	case TC_AT3_BITRATE_132K:
		play_context->at3_bitrate = 5;
		play_context->at3_mode = 0;
		break;
	case TC_AT3_BITRATE_146K:
		play_context->at3_bitrate = 6;
		play_context->at3_mode = 0;
		break;
	case TC_AT3_BITRATE_176K:
		play_context->at3_bitrate = 7;
		play_context->at3_mode = 0;
		break;
	default:
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_MQT_CORRUPT, __LINE__);
		return TC_ERR_MQT_CORRUPT;
	}

	result = render_service_init(ur_data, ur_size, secinfo, secinfo_size, play_context->at3_bitrate,
	    play_context->at3_mode, &play_context->crypt.render);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}

	result = mfCSeekFromTime(play_context->mqt_context->mqt_wrapper, play_context->track_no, &play_context->time);
	switch (result) {
	case TC_OK:
		break;
	case TC_ERR_MQT_NOT_READY:
	case TC_ERR_END_OF_TRACK:
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_MQT_CORRUPT, __LINE__);
		return TC_ERR_MQT_CORRUPT;
	default:
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	return TC_OK;
}

/* Sets up the renderer of a JPEG track and seeks to the start of the track. */
static tc_result_t play_init_video_jpeg(tc_play_context_t play_context, u_char *ur_data, int ur_size, char *secinfo,
    size_t secinfo_size)
{
	tc_result_t result;

	result = render_fringe_init(ur_data, ur_size, secinfo, secinfo_size, &play_context->crypt.render);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	result =
	    mfCSeekFringeFromTime(play_context->mqt_context->mqt_wrapper, play_context->track_no, &play_context->time);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	return TC_OK;
}

/* Starts the ATRAC3 decoder if it is not running. */
static tc_result_t check_at3_decoder(tc_play_context_t play_context)
{
	tc_result_t result;
	int line;

	if (play_context->crypt.render.decoder == NULL) {
		result = tc_error_map(rend_mqt2pcm_init(play_context->at3_bitrate, play_context->at3_mode,
		                          &play_context->crypt.render.decoder),
		    "rend_mqt2pcm_init");
		if (result != TC_OK) {
			line = __LINE__;
			goto error;
		}
	}
	return TC_OK;

error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/* Stops the ATRAC3 decoder if it is running. */
static tc_result_t fin_at3_decoder(tc_play_context_t play_context)
{
	tc_result_t result;
	tsalwrap_ret_code_t sal_result;
	int line;

	if (play_context->crypt.render.decoder != NULL) {
		sal_result = rend_mqt2pcm_fin(play_context->crypt.render.decoder);
		play_context->crypt.render.decoder = NULL;
		result = tc_error_map(sal_result, "rend_mqt2pcm_fin");
		if (result != TC_OK) {
			line = __LINE__;
			goto error;
		}
	}
	return TC_OK;

error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/*
 * Renders the next AT3_SU_PER_BLOCK sound units of an ATRAC3 track into buf, after a pending seek:
 * seeking to the start restarts the decoder, seeking elsewhere decodes the sound unit before the
 * position first, which the decoder needs to start from. At the end of the track *size_p is 0.
 */
static tc_result_t play_progress_audio_at3(tc_play_context_t play_context, u_char *buf, unsigned int *size_p)
{
	u_char su_buf[8192];
	unsigned int tmp;
	unsigned int su_size;
	tc_result_t result;
	int line;

	if ((result = check_at3_decoder(play_context)) != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}

	if (play_context->seek_requested) {
		tmp = play_context->time;
		if ((result = mfCSeekFromTime(play_context->mqt_context->mqt_wrapper, play_context->track_no, &tmp))
		    != TC_OK) {
			line = __LINE__;
			goto error;
		}
		play_context->time = tmp;
		if ((result = mfCFixEncAudioDataIV(play_context->mqt_context->mqt_wrapper, play_context->track_no, &tmp,
		         &play_context->crypt))
		    != TC_OK) {
			line = __LINE__;
			goto error;
		}
		if (play_context->time == 0) {
			if ((result = fin_at3_decoder(play_context)) != TC_OK) {
				line = __LINE__;
				goto error;
			}
			if ((result = check_at3_decoder(play_context)) != TC_OK) {
				line = __LINE__;
				goto error;
			}
		} else {
			su_size = sizeof(su_buf);
			if ((result = mfCGetEncAT3SU(play_context->mqt_context->mqt_wrapper, play_context->track_no, 1,
			         &tmp, su_buf, &su_size))
			    != TC_OK) {
				line = __LINE__;
				goto error;
			}
			play_context->time = tmp;
			tmp = *size_p;
			if ((result = render_service_convblk(buf, &tmp, su_buf, su_size, &play_context->crypt.render))
			    != TC_OK) {
				line = __LINE__;
				goto error;
			}
		}
		play_context->seek_requested = TC_FALSE;
	}

	su_size = sizeof(su_buf);
	if ((result = mfCGetEncAT3SU(play_context->mqt_context->mqt_wrapper, play_context->track_no, AT3_SU_PER_BLOCK,
	         &play_context->time, su_buf, &su_size))
	    != TC_OK) {
		line = __LINE__;
		goto error;
	}
	if ((result = render_service_convblk(buf, size_p, su_buf, su_size, &play_context->crypt.render)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	return TC_OK;

error:
	switch (result) {
	case TC_ERR_END_OF_TRACK:
		*size_p = 0;
		return TC_OK;
	case TC_ERR_MQT_NOT_READY:
		return result;
	default:
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
		return result;
	}
}
