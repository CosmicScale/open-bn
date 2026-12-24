/*
 * The MQT file layer of the core: the tracks of an open MQT file, the ATRAC3 data of its sound tracks read by
 * sound units, and the information on the file, with the results of the MQT library mapped to tc_result_t.
 */
#include <sys/types.h>
#include <stdlib.h>
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_mqt.h"
#include "tc_error_map_mqt.h"
#include "mf_mqt.h"
#include "mf_api.h"
#include "tc_play.h"

/* The ATRAC3 bit rates, in kbps, and the sound units of a block and the size of a sound unit at each. */
static const int _gnAT3EncodeParam[8] = { 33, 47, 66, 94, 105, 132, 146, 176 };
static const int _AT3SuCount[8] = { 169, 119, 84, 59, 53, 42, 38, 31 };
static const int _AT3SuSize[8] = { 96, 136, 192, 272, 304, 384, 424, 512 };

/*
 * Sets the ATRAC3 parameters at3 of the sound track of mqt from its bit rate or, if the file has none, from the
 * size of its sound units. Returns 0, or TC_ERR_MQT_CORRUPT if the file has neither.
 */
static int InitAt3Param(MfMqt *mqt, MfAt3Param *at3)
{
	int i;

	if (mqt->at3_bitrate_valid) {
		at3->bitrate = mqt->at3_bitrate;
		for (i = 0; i < 8; i++) {
			if (at3->bitrate == _gnAT3EncodeParam[i]) {
				at3->bitrate_index = i;
				at3->su_count = _AT3SuCount[i];
				at3->su_size = _AT3SuSize[i];
				at3->total_su = mqt->at3_data_size / at3->su_size;
				at3->cur_su = 0;
				break;
			}
		}
	} else if (mqt->at3_su_size) {
		for (i = 0; i < 8; i++) {
			if (mqt->at3_su_size == _AT3SuSize[i]) {
				at3->bitrate_index = i;
				at3->su_count = _AT3SuCount[i];
				at3->su_size = _AT3SuSize[i];
				at3->total_su = mqt->at3_data_size / at3->su_size;
				at3->cur_su = 0;
				break;
			}
		}
		at3->bitrate = _gnAT3EncodeParam[at3->bitrate_index];
	} else {
		return TC_ERR_MQT_CORRUPT;
	}
	return 0;
}

/* Opens the MQT file fd in api: reads its tracks and sets up the ATRAC3 parameters of its protected sound tracks. */
tc_result_t mfApiInit(tc_mqt_wrapper_t api, int fd)
{
	tc_result_t result;
	int line;
	u_int32_t i;

	memset(api, 0, sizeof(struct mf_api_t));
	api->fd = fd;
	if ((result = tc_error_map_mqt(mfMqtInit(fd, &api->mqt), "mfMqtInit")) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	api->at3 = malloc(sizeof(MfAt3Param *) * api->mqt.ntracks);
	if (api->at3 == NULL) {
		result = TC_ERR_OUT_OF_MEM;
		line = __LINE__;
		goto error;
	}
	for (i = 0; i < api->mqt.ntracks; i++) {
		if (api->mqt.attr[i].media_type == MQT_TYPE_SOUN) {
			if (api->mqt.attr[i].data_format == MQT_TYPE_DRMA) {
				if (api->mqt.attr[i].data_format2 == MQT_TYPE_AT3) {
					api->at3[i] = malloc(sizeof(MfAt3Param));
					if (api->at3[i] == NULL) {
						result = TC_ERR_OUT_OF_MEM;
						line = __LINE__;
						goto error;
					}
					if ((result = InitAt3Param(&api->mqt, api->at3[i])) != TC_OK) {
						line = __LINE__;
						goto error;
					}
				} else {
					api->at3[i] = NULL;
				}
			} else {
				api->at3[i] = NULL;
			}
		} else {
			api->at3[i] = NULL;
		}
	}
	api->seek_time = 0;
	return TC_OK;

error:
	mfApiRelease(api);
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result == TC_ERR_END_OF_TRACK ? TC_ERR_MQT_CORRUPT : result;
}

/* Frees what mfApiInit() allocated in api. */
void mfApiRelease(tc_mqt_wrapper_t api)
{
	u_int32_t i;

	for (i = 0; i < api->mqt.ntracks; i++) {
		if (&api->mqt != NULL && api->mqt.attr != NULL && &api->mqt.attr[i] != NULL
		    && api->mqt.attr[i].media_type == MQT_TYPE_SOUN) {
			if (api->at3 != NULL && api->at3[i] != NULL) {
				free(api->at3[i]);
				api->at3[i] = NULL;
			}
		}
	}
	if (api->at3 != NULL) {
		free(api->at3);
		api->at3 = NULL;
	}
	mfMqtRelease(&api->mqt);
}

/*
 * Reads the next nsu sound units of the ATRAC3 track track_no, at most a block and no further than the end of the
 * track, into buf; their size goes to *size_p and their time, in ms, to *time_p if it is not NULL. Returns
 * TC_ERR_END_OF_TRACK at the end of the track.
 */
tc_result_t mfCGetEncAT3SU(tc_mqt_wrapper_t api, unsigned int track_no, int nsu, unsigned int *time_p, u_char *buf,
    unsigned int *size_p)
{
	tc_result_t result;
	MfAt3Param *at3;
	unsigned int time;
	int count;

	at3 = api->at3[track_no];
	if (at3->cur_su >= at3->total_su)
		return TC_ERR_END_OF_TRACK;
	count = (nsu > at3->su_count) ? at3->su_count : nsu;
	if (at3->cur_su + count > at3->total_su)
		count = at3->total_su - at3->cur_su;
	result = tc_error_map_mqt(mfMqtGetAudioDataBySU(api->fd, &api->mqt, track_no, count, &time, buf, size_p),
	    "mfMqtGetAudioDataBySU");
	switch (result) {
	case TC_OK:
		at3->cur_su += count;
		if (time_p != NULL)
			*time_p = time;
		break;
	case TC_ERR_MQT_NOT_READY:
	case TC_ERR_END_OF_TRACK:
		return result;
	default:
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	return TC_OK;
}

/*
 * Reads the next block of sound units of the ATRAC3 track track_no (whole_block), or the next nsu of them, no
 * further than the end of the track, into the buffer of the track; their size goes to *size_p.
 */
tc_result_t mfCPDGetEncAudioDataBySU(tc_mqt_wrapper_t api, tc_bool_t whole_block, u_char *buf, int nsu,
    unsigned int track_no, unsigned int *size_p)
{
	tc_result_t result;
	int line;
	MfAt3Param *at3;
	unsigned int time;

	at3 = api->at3[track_no];
	if (at3->cur_su >= at3->total_su) {
		line = __LINE__;
		result = TC_ERR_MQT_CORRUPT;
		goto error;
	}
	if (whole_block) {
		if (at3->cur_su + (int)at3->su_count > at3->total_su)
			nsu = at3->total_su - at3->cur_su;
		else
			nsu = at3->su_count;
		at3->cur_su += nsu;
	} else {
		if (nsu > at3->su_count) {
			result = TC_ERR_MQT_CORRUPT;
			line = __LINE__;
			goto error;
		}
		if (at3->cur_su + nsu > at3->total_su)
			nsu = at3->total_su - at3->cur_su;
		at3->cur_su += nsu;
	}
	result = tc_error_map_mqt(mfMqtGetAudioDataBySU(api->fd, &api->mqt, track_no, nsu, &time, at3->buf, size_p),
	    "mfMqtGetAudioDataBySU");
	if (result != TC_OK) {
		line = __LINE__;
		goto error;
	}
	return TC_OK;

error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result == TC_ERR_END_OF_TRACK ? TC_ERR_MQT_CORRUPT : result;
}

/*
 * Reads the next sample of the track track_no (a picture) into the buffer of the track; its size goes to *size_p
 * and its time, in ms, to *time_p.
 */
tc_result_t mfCGetEncFringeData(tc_mqt_wrapper_t api, unsigned int track_no, unsigned int *time_p, int *size_p,
    struct tc_play_crypt *crypt_p)
{
	tc_result_t result;

	result = tc_error_map_mqt(mfMqtGetAudioData(api->fd, &api->mqt, track_no, time_p, (u_int32_t *)size_p),
	    "mfMqtGetAudioData");
	if (result == TC_OK)
		return TC_OK;
	if (result != TC_ERR_END_OF_TRACK && result != TC_ERR_MQT_NOT_READY) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
	}
	return result;
}

/*
 * Moves the ATRAC3 track track_no, if it is one (not negative), to the sound unit before the time *time_p, in ms,
 * and puts the time of that sound unit in *time_p.
 */
tc_result_t mfCSeekFromTime(tc_mqt_wrapper_t api, int track_no, unsigned int *time_p)
{
	tc_result_t result;
	MfAt3Param *at3;

	if (track_no >= 0) {
		at3 = api->at3[track_no];
		result = tc_error_map_mqt(mfMqtSearchAudioTime(api->fd, &api->mqt, track_no, time_p),
		    "mfMqtSearchAudioTime");
		switch (result) {
		case TC_OK:
			break;
		default:
			write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
			/* FALLTHROUGH */
		case TC_ERR_MQT_NOT_READY:
		case TC_ERR_END_OF_TRACK:
			return result;
		}
		at3->total_su = api->mqt.at3_data_size / at3->su_size;
		at3->cur_su = 0;
		api->seek_time = *time_p;
	}
	return TC_OK;
}

/*
 * Moves the track track_no (pictures), if it is one (not negative), to the sample before the time *time_p, in ms,
 * and puts the time of that sample in *time_p.
 */
tc_result_t mfCSeekFringeFromTime(tc_mqt_wrapper_t api, int track_no, unsigned int *time_p)
{
	tc_result_t result;
	int line;

	if (track_no >= 0) {
		result = tc_error_map_mqt(mfMqtSearchAudioTime(api->fd, &api->mqt, track_no, time_p),
		    "mfMqtSearchAudioTime");
		if (result != TC_OK) {
			line = __LINE__;
			goto error;
		}
		api->seek_time = *time_p;
	}
	return TC_OK;

error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result == TC_ERR_END_OF_TRACK ? TC_ERR_MQT_CORRUPT : result;
}

/*
 * Sets the IV of the decryption of the ATRAC3 track track_no after a seek: the last 8 bytes of the sound unit
 * before the current one, which is read again. At the first sound unit there is no IV.
 */
tc_result_t mfCFixEncAudioDataIV(tc_mqt_wrapper_t api, unsigned int track_no, unsigned int *time_p,
    struct tc_play_crypt *crypt_p)
{
	tc_result_t result;
	u_char buf[0x4000];
	unsigned int size;

	if (api->mqt.sample_no[track_no] == 0) {
		crypt_p->render.iv_valid = TC_FALSE;
		return TC_OK;
	}
	api->mqt.sample_no[track_no]--;
	result = tc_error_map_mqt(mfMqtGetAudioDataBySU(api->fd, &api->mqt, track_no, 1, time_p, buf, &size),
	    "mfMqtGetAudioDataBySU");
	switch (result) {
	case TC_OK:
		break;
	default:
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		/* FALLTHROUGH */
	case TC_ERR_MQT_NOT_READY:
	case TC_ERR_END_OF_TRACK:
		return result;
	}
	if (size < 8) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_MQT_CORRUPT, __LINE__);
		return TC_ERR_MQT_CORRUPT;
	}
	crypt_p->render.iv_valid = TC_TRUE;
	memcpy(crypt_p->render.iv, buf + size - 8, 8);
	return TC_OK;
}

/* Puts the media, the format, the place and the protection of each track and the duration of the movie in *mqt_inf. */
tc_result_t mfCGetMQTInfo(tc_mqt_wrapper_t api, MQTInf *mqt_inf)
{
	tc_result_t result;
	u_int32_t i;
	int line;

	mqt_inf->track_num = api->mqt.ntracks;
	for (i = 0; i < api->mqt.ntracks; i++) {
		mqt_inf->track_inf[i].encrypted = 0;
		if (api->mqt.attr[i].media_type == MQT_TYPE_SOUN) {
			mqt_inf->track_inf[i].media = MQT_MEDIA_AUDIO;
			if (api->mqt.attr[i].data_format == MF_FOURCC('d', 'r', 'm', 'a')) {
				mqt_inf->track_inf[i].encrypted = 1;
				if (api->mqt.attr[i].data_format2 == MF_FOURCC('a', 't', '3', ' '))
					mqt_inf->track_inf[i].format = MQT_FORMAT_ATRAC3;
				else
					mqt_inf->track_inf[i].format = MQT_FORMAT_UNKNOWN;
			} else {
				mqt_inf->track_inf[i].format = MQT_FORMAT_UNKNOWN;
			}
		} else if (api->mqt.attr[i].media_type == MQT_TYPE_VIDE) {
			mqt_inf->track_inf[i].media = MQT_MEDIA_VIDEO;
			if (api->mqt.attr[i].data_format == MF_FOURCC('d', 'r', 'm', 'v')) {
				mqt_inf->track_inf[i].encrypted = 1;
				if (api->mqt.attr[i].data_format2 == MF_FOURCC('m', 'p', '4', 'v'))
					mqt_inf->track_inf[i].format = MQT_FORMAT_MPEG4;
				else if (api->mqt.attr[i].data_format2 == MF_FOURCC('j', 'p', 'e', 'g'))
					mqt_inf->track_inf[i].format = MQT_FORMAT_JPEG;
				else
					mqt_inf->track_inf[i].format = MQT_FORMAT_UNKNOWN;
			} else if (api->mqt.attr[i].data_format == MF_FOURCC('j', 'p', 'e', 'g')) {
				mqt_inf->track_inf[i].format = MQT_FORMAT_JPEG;
			} else {
				mqt_inf->track_inf[i].format = MQT_FORMAT_UNKNOWN;
			}
		} else if (api->mqt.attr[i].media_type == MQT_TYPE_TEXT) {
			mqt_inf->track_inf[i].media = MQT_MEDIA_VIDEO;
			mqt_inf->track_inf[i].format = MQT_FORMAT_TEXT;
		} else {
			mqt_inf->track_inf[i].media = MQT_MEDIA_UNKNOWN;
			mqt_inf->track_inf[i].format = MQT_FORMAT_UNKNOWN;
		}
		mqt_inf->track_inf[i].offset = api->mqt.attr[i].offset;
	}
	result =
	    tc_error_map_mqt(mfMqtGetMovieDuration(api->fd, &api->mqt, &mqt_inf->duration), "mfMqtGetMovieDuration");
	if (result != TC_OK) {
		line = __LINE__;
		goto error;
	}
	return TC_OK;

error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result == TC_ERR_END_OF_TRACK ? TC_ERR_MQT_CORRUPT : result;
}

/* Returns the size of the largest sample of the track track_no. */
size_t mfCGetRequiredSize(tc_mqt_wrapper_t api, unsigned int track_no)
{
	return mfMqtGetRequiredSize(&api->mqt, track_no);
}

unsigned int mfCGetNTracks(tc_mqt_wrapper_t api)
{
	return api->mqt.ntracks;
}

/* Returns the buffer of a block of sound units of the ATRAC3 track track_no. */
u_char *mfCGetAudioBuf(tc_mqt_wrapper_t api, unsigned int track_no)
{
	return api->at3[track_no]->buf;
}

unsigned int mfCGetAudioSamplingRate(tc_mqt_wrapper_t api, unsigned int track_no)
{
	return 44100;
}

unsigned int mfCGetAudioDecodeFrameSize(tc_mqt_wrapper_t api, unsigned int track_no)
{
	return api->at3[track_no]->frame_size;
}

/* Returns the bit rate of the ATRAC3 track track_no, in kbps. */
unsigned int mfCGetAtrac3Bitrate(tc_mqt_wrapper_t api, unsigned int track_no)
{
	return api->at3[track_no]->bitrate;
}

/* Returns the buffer of a sample of the track track_no. */
u_char *mfCGetFringeBuf(tc_mqt_wrapper_t api, unsigned int track_no)
{
	return api->mqt.track[track_no].buf;
}
