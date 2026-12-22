/*
 * The information on an open MQT file and on its tracks: the file information, the offset and the size of a
 * track, what kind of track it is and the parameters of its audio.
 */
#include <sys/types.h>
#include <stdlib.h>
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_mqt.h"
#include "tc_get_contents_info.h"
#include "mf_mqt.h"
#include "mf_api.h"

/* The format the failures of the MQT library are logged with. */
#define MQT_LIB_ERROR_LOG_FORMAT "%s() MQT Lib error mqt_ret_t = %d"

/* Copies the information on the MQT file mqt_context into *mqt_info_p. */
tc_result_t tc_get_mqt_info(tc_mqt_context_t mqt_context, tc_mqt_info_t *mqt_info_p)
{
	memcpy(mqt_info_p, &mqt_context->mqt_info, sizeof(tc_mqt_info_t));
	return TC_OK;
}

/*
 * Sets *track_offset_p to the offset of track track_no in the MQT file mqt_context. Returns TC_OK, or
 * TC_ERR_OUT_OF_MEM or the result of the MQT library, logged with the line.
 */
tc_result_t get_track_offset(tc_mqt_context_t mqt_context, unsigned int track_no, off_t *track_offset_p)
{
	MQTInf mqt_inf;
	tc_result_t result;
	int line;

	mqt_inf.track_inf = malloc(mfCGetNTracks(mqt_context->mqt_wrapper) * sizeof(MQTTrkInf));
	if (mqt_inf.track_inf == NULL) {
		line = __LINE__;
		result = TC_ERR_OUT_OF_MEM;
		goto end;
	}
	result = mfCGetMQTInfo(mqt_context->mqt_wrapper, &mqt_inf);
	if (result != TC_OK) {
		line = __LINE__;
		goto error;
	}

	*track_offset_p = mqt_inf.track_inf[track_no].offset;
	free(mqt_inf.track_inf);
	return TC_OK;

error:
	free(mqt_inf.track_inf);
end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/*
 * Sets *track_size_p to the size of the data of track track_no in the MQT file mqt_context. Returns TC_OK, or
 * the result of get_track_offset() or TC_ERR_MQT_IO, logged with the line.
 */
tc_result_t tc_get_track_size(tc_mqt_context_t mqt_context, unsigned int track_no, size_t *track_size_p)
{
	MqtMediaAccessInfo access_info;
	off_t track_offset;
	tc_result_t result;
	mqt_ret_t mqt_ret;
	int line;

	memset(&access_info, 0, sizeof(access_info));
	result = get_track_offset(mqt_context, track_no, &track_offset);
	if (result != TC_OK) {
		line = __LINE__;
		goto end;
	}

	mqt_ret = mqtFGetMediaAccessInfo(mqt_context->fd, track_offset, &access_info);
	if (mqt_ret != MQT_RET_OK) {
		mqtFreeMediaAccessInfo(&access_info);
		line = __LINE__;
		result = TC_ERR_MQT_IO;
		write_log(TC_LOG_ERR, MQT_LIB_ERROR_LOG_FORMAT, __FUNCTION__, mqt_ret);
		goto end;
	}

	*track_size_p = mqtCountDataSize(&access_info.mard.stsz);
	mqtFreeMediaAccessInfo(&access_info);
	return TC_OK;

end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/* Copies the kind of track track_no of the MQT file mqt_context into *track_info_p, in the types of the API. */
tc_result_t tc_get_track_info2(tc_mqt_context_t mqt_context, unsigned int track_no, tc_mqt_track_info2_t *track_info_p)
{
	switch (mqt_context->mqt_info.track_info_p[track_no].media_data) {
	case TC_TRACK_MEDIA_DATA_AUDIO:
		track_info_p->media_data = TC_MEDIA_DATA_AUDIO;
		break;
	case TC_TRACK_MEDIA_DATA_VIDEO:
		track_info_p->media_data = TC_MEDIA_DATA_VIDEO;
		break;
	case TC_TRACK_MEDIA_DATA_UNKNOWN:
		track_info_p->media_data = TC_MEDIA_DATA_UNKNOWN;
		break;
	default:
		track_info_p->media_data = TC_MEDIA_DATA_UNKNOWN;
		break;
	}

	switch (mqt_context->mqt_info.track_info_p[track_no].codec) {
	case TC_TRACK_CODEC_AT3:
		track_info_p->codec = TC_CODEC_AT3;
		break;
	case TC_TRACK_CODEC_JPEG:
		track_info_p->codec = TC_CODEC_JPEG;
		break;
	case TC_TRACK_CODEC_MPEG4:
		track_info_p->codec = TC_CODEC_MPEG4;
		break;
	case TC_TRACK_CODEC_UNKNOWN:
		track_info_p->codec = TC_CODEC_UNKNOWN;
		break;
	default:
		track_info_p->codec = TC_CODEC_UNKNOWN;
		break;
	}

	track_info_p->min_buf_size = mqt_context->mqt_info.track_info_p[track_no].min_buf_size;
	track_info_p->encrypted = mqt_context->mqt_info.track_info_p[track_no].encrypted;
	return TC_OK;
}

/*
 * Copies the sampling rate, the bitrate (in bit/s) and the stereo mode of the ATRAC3 track track_no of the MQT
 * file mqt_context into *audio_info_p. Returns TC_OK, or TC_ERR_FATAL for a bitrate ATRAC3 does not have.
 */
tc_result_t tc_get_audio_info2(tc_mqt_context_t mqt_context, unsigned int track_no, tc_audio_info_t *audio_info_p)
{
	audio_info_p->sampling_rate = mfCGetAudioSamplingRate(mqt_context->mqt_wrapper, track_no);

	switch (mfCGetAtrac3Bitrate(mqt_context->mqt_wrapper, track_no)) {
	case 33:
		audio_info_p->bitrate = 33000;
		audio_info_p->stereo_mode = TC_STEREO_MODE_STEREO_JOINT;
		break;
	case 47:
		audio_info_p->bitrate = 47000;
		audio_info_p->stereo_mode = TC_STEREO_MODE_STEREO_JOINT;
		break;
	case 66:
		audio_info_p->bitrate = 66000;
		audio_info_p->stereo_mode = TC_STEREO_MODE_STEREO_JOINT;
		break;
	case 94:
		audio_info_p->bitrate = 84000; /* NOTE: bug: 94000 */
		audio_info_p->stereo_mode = TC_STEREO_MODE_STEREO_JOINT;
		break;
	case 105:
		audio_info_p->bitrate = 105000;
		audio_info_p->stereo_mode = TC_STEREO_MODE_STEREO_DUAL;
		break;
	case 132:
		audio_info_p->bitrate = 132000;
		audio_info_p->stereo_mode = TC_STEREO_MODE_STEREO_DUAL;
		break;
	case 146:
		audio_info_p->bitrate = 146000;
		audio_info_p->stereo_mode = TC_STEREO_MODE_STEREO_DUAL;
		break;
	case 176:
		audio_info_p->bitrate = 176000;
		audio_info_p->stereo_mode = TC_STEREO_MODE_STEREO_DUAL;
		break;
	default:
		return TC_ERR_FATAL;
	}
	return TC_OK;
}

/* Copies the kind of track track_no of the MQT file mqt_context into *track_info_p. */
tc_result_t tc_get_track_info(tc_mqt_context_t mqt_context, unsigned int track_no, tc_mqt_track_info_t *track_info_p)
{
	*track_info_p = mqt_context->mqt_info.track_info_p[track_no];
	return TC_OK;
}

/*
 * Copies the sampling rate, the bitrate and the stereo mode of the ATRAC3 track track_no of the MQT file
 * mqt_context into *at3_info_p. Returns TC_OK, or TC_ERR_FATAL for a bitrate ATRAC3 does not have.
 */
tc_result_t tc_get_audio_info(tc_mqt_context_t mqt_context, unsigned int track_no, tc_at3_info_t *at3_info_p)
{
	at3_info_p->sampling_rate = mfCGetAudioSamplingRate(mqt_context->mqt_wrapper, track_no);

	switch (mfCGetAtrac3Bitrate(mqt_context->mqt_wrapper, track_no)) {
	case 33:
		at3_info_p->bitrate = TC_AT3_BITRATE_33K;
		at3_info_p->stereo_mode = TC_AT3_MODE_STEREO_JOINT;
		break;
	case 47:
		at3_info_p->bitrate = TC_AT3_BITRATE_47K;
		at3_info_p->stereo_mode = TC_AT3_MODE_STEREO_JOINT;
		break;
	case 66:
		at3_info_p->bitrate = TC_AT3_BITRATE_66K;
		at3_info_p->stereo_mode = TC_AT3_MODE_STEREO_JOINT;
		break;
	case 94:
		at3_info_p->bitrate = TC_AT3_BITRATE_94K;
		at3_info_p->stereo_mode = TC_AT3_MODE_STEREO_JOINT;
		break;
	case 105:
		at3_info_p->bitrate = TC_AT3_BITRATE_105K;
		at3_info_p->stereo_mode = TC_AT3_MODE_STEREO_DUAL;
		break;
	case 132:
		at3_info_p->bitrate = TC_AT3_BITRATE_132K;
		at3_info_p->stereo_mode = TC_AT3_MODE_STEREO_DUAL;
		break;
	case 146:
		at3_info_p->bitrate = TC_AT3_BITRATE_146K;
		at3_info_p->stereo_mode = TC_AT3_MODE_STEREO_DUAL;
		break;
	case 176:
		at3_info_p->bitrate = TC_AT3_BITRATE_176K;
		at3_info_p->stereo_mode = TC_AT3_MODE_STEREO_DUAL;
		break;
	default:
		return TC_ERR_FATAL;
	}
	return TC_OK;
}

/* Sets *ntracks_p to the number of tracks of the MQT file mqt_context. */
tc_result_t tc_get_ntracks(tc_mqt_context_t mqt_context, unsigned int *ntracks_p)
{
	*ntracks_p = mqt_context->mqt_info.ntracks;
	return TC_OK;
}
