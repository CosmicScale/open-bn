/*
 * The tracks of an open MQT file as the MQT file layer keeps them: the access information of the sound and video
 * tracks, a buffer for a sample of each, the sample each one is at, and the parameters of the ATRAC3 track.
 */
#include <sys/types.h>
#include <stdlib.h>
#include <string.h>

#include "tc_log.h"
#include "ri_mqt_params.h"
#include "mf_mqt.h"

/*
 * Reads the tracks of the MQT file fd into mqt. Returns MQT_RET_OK, or the result of the MQT library,
 * MQT_RET_MALLOC_FAILED or MQT_RET_INVALID_AT3_PARAMS, logged with the line.
 */
mqt_ret_t mfMqtInit(int fd, MfMqt *mqt)
{
	mqt_ret_t ret;
	int line;
	u_int32_t i;

	memset(mqt, 0, sizeof(MfMqt));
	if ((ret = mqtFGetTrackNum(fd, &mqt->ntracks)) != MQT_RET_OK) {
		line = __LINE__;
		goto error;
	}
	mqt->attr = malloc(sizeof(MqtTrackAttr) * mqt->ntracks);
	if (mqt->attr == NULL) {
		ret = MQT_RET_MALLOC_FAILED;
		line = __LINE__;
		goto error;
	}
	if ((ret = mqtFGetTrackAttr(fd, mqt->ntracks, mqt->attr)) != MQT_RET_OK) {
		line = __LINE__;
		goto error;
	}
	mqt->track = malloc(sizeof(MfTrack) * mqt->ntracks);
	if (mqt->track == NULL) {
		ret = MQT_RET_MALLOC_FAILED;
		line = __LINE__;
		goto error;
	}
	mqt->access_info = malloc(sizeof(MqtMediaAccessInfo) * mqt->ntracks);
	if (mqt->access_info == NULL) {
		ret = MQT_RET_MALLOC_FAILED;
		line = __LINE__;
		goto error;
	}
	mqt->sample_no = malloc(sizeof(u_int32_t) * mqt->ntracks);
	if (mqt->sample_no == NULL) {
		ret = MQT_RET_MALLOC_FAILED;
		line = __LINE__;
		goto error;
	}

	for (i = 0; i < mqt->ntracks; i++) {
		if (mqt->attr[i].media_type == MQT_TYPE_SOUN) {
			if ((ret = mqtFGetMediaAccessInfo(fd, mqt->attr[i].offset, &mqt->access_info[i]))
			    != MQT_RET_OK) {
				line = __LINE__;
				goto error;
			}
			mqt->track[i].buf_size = mqtGetMaxSampleSize(&mqt->access_info[i].mard.stsz);
			mqt->track[i].buf = malloc(mqt->track[i].buf_size);
			if (mqt->track[i].buf == NULL) {
				ret = MQT_RET_MALLOC_FAILED;
				line = __LINE__;
				goto error;
			}
			mqt->track[i].seek_time = mqtConvMSecToScaledTime(0, mqt->access_info[i].time_scale);
			if ((ret = mqtGetBytesBetweenSamples(&mqt->access_info[i].mard.stsz, 0,
			         mqt->access_info[i].mard.stsz.NumberOfEntries, &mqt->at3_data_size))
			    != MQT_RET_OK) {
				line = __LINE__;
				goto error;
			}
			mqt->at3_su_size = 0;
			mqt->at3_bitrate_valid = 0;
			mqt->at3_bitrate = 0;
			mqt->sample_no[i] = 0;
			if (mqt->attr[i].data_format == MQT_TYPE_AT3 || mqt->attr[i].data_format == MQT_TYPE_DRMA) {
				if (mqt->access_info[i].mard.stsz.SampleSize != 0) {
					mqt->at3_su_size = mqt->access_info[i].mard.stsz.SampleSize;
				} else {
					ret = MQT_RET_INVALID_AT3_PARAMS;
					line = __LINE__;
					goto error;
				}
			} else {
				ret = MQT_RET_INVALID_AT3_PARAMS;
				line = __LINE__;
				goto error;
			}
		} else if (mqt->attr[i].media_type == MQT_TYPE_VIDE) {
			if ((ret = mqtFGetMediaAccessInfo(fd, mqt->attr[i].offset, &mqt->access_info[i]))
			    != MQT_RET_OK) {
				line = __LINE__;
				goto error;
			}
			mqt->track[i].buf_size = mqtGetMaxSampleSize(&mqt->access_info[i].mard.stsz);
			mqt->track[i].buf = malloc(mqt->track[i].buf_size);
			if (mqt->track[i].buf == NULL) {
				ret = MQT_RET_MALLOC_FAILED;
				line = __LINE__;
				goto error;
			}
			mqt->track[i].seek_time = mqtConvMSecToScaledTime(0, mqt->access_info[i].time_scale);
			mqt->sample_no[i] = 0;
		}
	}
	return MQT_RET_OK;

error:
	mfMqtRelease(mqt);
	write_log(TC_LOG_ERR, "%s() mqt_ret_t = [%d] line = [%d]", __FUNCTION__, ret, line);
	return ret;
}

/* Frees what mfMqtInit() allocated in mqt. */
mqt_ret_t mfMqtRelease(MfMqt *mqt)
{
	u_int32_t i;

	for (i = 0; i < mqt->ntracks; i++) {
		if (mqt->attr != NULL && &mqt->attr[i] != NULL
		    && mqt->attr[i].media_type == MF_FOURCC('s', 'o', 'u', 'n')) {
			if (mqt->track != NULL && &mqt->track[i] != NULL && mqt->track[i].buf != NULL) {
				free(mqt->track[i].buf);
				mqt->track[i].buf = NULL;
			}
			if (mqt->access_info != NULL && &mqt->access_info[i] != NULL)
				mqtFreeMediaAccessInfo(&mqt->access_info[i]);
		} else if (mqt->attr != NULL && &mqt->attr[i] != NULL
		    && mqt->attr[i].media_type == MF_FOURCC('v', 'i', 'd', 'e')) {
			if (mqt->track != NULL && &mqt->track[i] != NULL && mqt->track[i].buf != NULL) {
				free(mqt->track[i].buf);
				mqt->track[i].buf = NULL;
			}
			if (mqt->access_info != NULL && &mqt->access_info[i] != NULL)
				mqtFreeMediaAccessInfo(&mqt->access_info[i]);
		}
	}
	if (mqt->sample_no != NULL) {
		free(mqt->sample_no);
		mqt->sample_no = NULL;
	}
	if (mqt->access_info != NULL) {
		free(mqt->access_info);
		mqt->access_info = NULL;
	}
	if (mqt->track != NULL) {
		free(mqt->track);
		mqt->track = NULL;
	}
	if (mqt->attr != NULL) {
		free(mqt->attr);
		mqt->attr = NULL;
	}
	return MQT_RET_OK;
}

/*
 * Reads the next sample of the track track_no of the MQT file fd into the buffer of the track; its size goes to
 * *size_p and its time, in ms, to *time_p.
 */
mqt_ret_t mfMqtGetAudioData(int fd, MfMqt *mqt, u_int32_t track_no, u_int32_t *time_p, u_int32_t *size_p)
{
	mqt_ret_t ret;

	if ((ret = mqtFGetMediaDataOfASample(fd, mqt->sample_no[track_no], size_p, mqt->track[track_no].buf,
	         &mqt->access_info[track_no]))
	    != MQT_RET_OK)
		return ret;
	if ((ret = mqtConvSampleNumToTime(&mqt->access_info[track_no].mard.stts, mqt->sample_no[track_no],
	         &mqt->track[track_no].sample_time))
	    != MQT_RET_OK)
		return ret;
	*time_p = mqtConvScaledTimeToMSec(mqt->track[track_no].sample_time, mqt->access_info[track_no].time_scale);
	mqt->sample_no[track_no]++;
	return MQT_RET_OK;
}

/*
 * Reads the next nsu samples (sound units) of the track track_no of the MQT file fd into buf; their size goes to
 * *size_p and the time of the first one, in ms, to *time_p.
 */
mqt_ret_t mfMqtGetAudioDataBySU(int fd, MfMqt *mqt, u_int32_t track_no, u_int32_t nsu, u_int32_t *time_p, u_char *buf,
    u_int32_t *size_p)
{
	mqt_ret_t ret;

	if ((ret = mqtFGetMediaDataBySample(fd, mqt->sample_no[track_no], nsu, buf, size_p,
	         &mqt->access_info[track_no]))
	    != MQT_RET_OK)
		return ret;
	if ((ret = mqtConvSampleNumToTime(&mqt->access_info[track_no].mard.stts, mqt->sample_no[track_no],
	         &mqt->track[track_no].sample_time))
	    != MQT_RET_OK)
		return ret;
	*time_p = mqtConvScaledTimeToMSec(mqt->track[track_no].sample_time, mqt->access_info[track_no].time_scale);
	mqt->sample_no[track_no] += nsu;
	return MQT_RET_OK;
}

/*
 * Moves the track track_no to the sample before the one at the time *time_p, in ms (to the first sample at the
 * start), and puts the time of the sample at *time_p in *time_p.
 */
mqt_ret_t mfMqtSearchAudioTime(int fd, MfMqt *mqt, u_int32_t track_no, u_int32_t *time_p)
{
	mqt_ret_t ret;
	MqtMediaAccessPos access;
	u_int32_t scaled_time;
	u_int32_t media_no = track_no;

	scaled_time = mqtConvMSecToScaledTime(*time_p, mqt->access_info[media_no].time_scale);
	access.status = MQT_MAP_STAT_INIT_DONE;
	if ((ret = mqtConvTimeToSampleNum(&mqt->access_info[media_no].mard.stts, scaled_time, &access)) != MQT_RET_OK)
		goto end;
	*time_p = mqtConvScaledTimeToMSec(access.regular_time, mqt->access_info[media_no].time_scale);
	if (access.sample_num != 0) {
		access.sample_num--;
		if ((ret = mqtConvSampleNumToTime(&mqt->access_info[media_no].mard.stts, access.sample_num,
		         &scaled_time))
		    != MQT_RET_OK)
			goto end;
		mqt->track[track_no].seek_time = scaled_time;
	} else {
		mqt->track[track_no].seek_time = access.regular_time;
	}
	if ((ret = mqtGetBytesBetweenSamples(&mqt->access_info[media_no].mard.stsz, access.sample_num,
	         mqt->access_info[media_no].mard.stsz.NumberOfEntries, &mqt->at3_data_size))
	    != MQT_RET_OK)
		goto end;
	mqt->sample_no[track_no] = access.sample_num;
	return MQT_RET_OK;

end:
	return ret;
}

/* Puts the duration of the movie of the MQT file fd in *duration_p. */
mqt_ret_t mfMqtGetMovieDuration(int fd, MfMqt *mqt, u_int32_t *duration_p)
{
	return mqtFGetMovieDuration(fd, duration_p);
}

/* Returns the size of the largest sample of the track track_no. */
u_int32_t mfMqtGetRequiredSize(MfMqt *mqt, u_int32_t track_no)
{
	return mqt->track[track_no].buf_size;
}
