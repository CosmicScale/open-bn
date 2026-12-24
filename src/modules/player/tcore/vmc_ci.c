/*
 * Check-in of tracks from a Memory Card (VMC) or a Falcon device: every track of the array is checked in on its
 * own, and the check-in goes on with the next track after the failures that concern only one track.
 */
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_mqt.h"
#include "tc_pd.h"
#include "pd_drm.h"
#include "ri.h"
#include "tc_error_map.h"
#include "vmc_ci.h"

static tc_result_t vmc_ci_is_continue(vmc_ci_track_t *track, tc_result_t result);

/* Checks in one track from the device pd_p. */
static tc_result_t vmc_ci_track(tc_pd_t *pd_p, vmc_ci_track_t *track)
{
	tc_result_t result;
	struct falcon_track track_data;
	tc_mqt_context_t mqt_context = track->mqt_context;
	unsigned int track_no = track->track_no;
	char secinfo[10240];
	tc_cid_t cid;
	size_t secinfo_size;
	tc_icv_handle_t colist_handle;

	memset(&track_data, 0, sizeof(track_data));
	if (mqt_context->mqt_info.track_info_p[track_no].media_data != TC_TRACK_MEDIA_DATA_AUDIO) {
		write_log(TC_LOG_ERR, "%s() %d This track is unknown media data", __FUNCTION__, __LINE__);
		return TC_ERR_MQT_TRACK_MEDIA_DATA_UNKNOWN;
	}
	if (mqt_context->mqt_info.track_info_p[track_no].codec != TC_TRACK_CODEC_AT3) {
		write_log(TC_LOG_ERR, "%s() %d This track is unknown codec", __FUNCTION__, __LINE__);
		return TC_ERR_MQT_TRACK_CODEC_UNKNOWN;
	}
	result = get_track_cid(mqt_context, track_no, cid);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d failed. get_track_cid() tc_result_t = %d", __FUNCTION__, __LINE__,
		    result);
		return result;
	}
	if (memcmp(track->ur->service_id, cid, sizeof(tc_cid_t)) != 0) {
		write_log(TC_LOG_ERR, "%s() %d Mismatch service_id", __FUNCTION__, __LINE__);
		return TC_ERR_RIGHT_MISMATCH;
	}
	if (!get_mqt_secinfo(mqt_context, track_no, secinfo, &secinfo_size)) {
		write_log(TC_LOG_ERR, "%s() %d failed. get_mqt_secinfo()", __FUNCTION__, __LINE__);
		return TC_ERR_MQT_CORRUPT;
	}
	result = pd_drm_init(track->ur_path, cid, &track_data.drm_data, &colist_handle);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d failed. pd_drm_init() tc_result_t = %d", __FUNCTION__, __LINE__, result);
		return result;
	}
	track_data.rest_size = 0;
	track_data.written = 0;
	track_data.drm_data.ftable.uright_p = track_data.drm_data.ur_data;
	track_data.drm_data.ftable.uright_size = track_data.drm_data.ur_size;
	track_data.drm_data.sinfo = secinfo;
	track_data.drm_data.ftable.mqt_sec_info_p = track_data.drm_data.sinfo;
	track_data.drm_data.sinfo_size = secinfo_size;
	track_data.drm_data.ftable.mqt_sec_info_size = track_data.drm_data.sinfo_size;
	result = pd_get_encck(3, &track_data.drm_data);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d failed. pd_get_encck() tc_result_t = %d", __FUNCTION__, __LINE__,
		    result);
		goto fin;
	}
	result = tc_error_map(lcm_vmc_generate_cid(&track_data.drm_data, track_data.content_id, 20),
	    "lcm_vmc_generate_cid()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d failed. lcm_vmc_generate_cid() tc_result_t = %d", __FUNCTION__, __LINE__,
		    result);
		goto fin;
	}
	if (pd_p->type == TC_PD_VMC) {
		result = vmc_ci_init(pd_p, &track_data);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s() %d failed. vmc_ci_init() tc_result_t = %d", __FUNCTION__, __LINE__,
			    result);
			goto fin;
		}
		result = vmc_ci_auth(pd_p, &track_data);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s() %d failed. vmc_ci_auth() tc_result_t = %d", __FUNCTION__, __LINE__,
			    result);
			goto fin;
		}
	} else {
		result = falcon_ci_init((struct falcon_progress *)pd_p, &track_data);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s() %d failed. falcon_ci_init() tc_result_t = %d", __FUNCTION__,
			    __LINE__, result);
			goto fin;
		}
		result = falcon_ci_auth((struct falcon_progress *)pd_p, &track_data);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s() %d failed. falcon_ci_auth() tc_result_t = %d", __FUNCTION__,
			    __LINE__, result);
			goto fin;
		}
	}
	result = tc_error_map(lcm_vmc_ci_complete(track_data.mgid, &track_data.drm_data), "lcm_vmc_ci_complete()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d failed. lcm_vmc_ci_complete() tc_result_t = %d", __FUNCTION__, __LINE__,
		    result);
		goto fin;
	}
	result = pd_drm_complete(3, &track_data.drm_data, colist_handle);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d failed. pd_drm_complete() tc_result_t = %d", __FUNCTION__, __LINE__,
		    result);
		goto fin;
	}
	result = pd_drm_fin(&track_data.drm_data, colist_handle);
	if (result != TC_OK)
		write_log(TC_LOG_ERR, "%s() %d failed. pd_drm_fin() tc_result_t = %d", __FUNCTION__, __LINE__, result);
	return result;

fin:
	pd_drm_fin(&track_data.drm_data, colist_handle);
	return result;
}

/* Checks in the ntracks tracks of the array tracks from the device pd_p. */
tc_result_t vmc_ci(tc_pd_t *pd_p, int ntracks, void *tracks)
{
	vmc_ci_track_t *track = (vmc_ci_track_t *)tracks;
	tc_result_t result = TC_OK;
	unsigned int i;

	for (i = 0; i < ntracks && result == TC_OK; i++) {
		track[i].result = TC_OK;
		result = vmc_ci_track(pd_p, &track[i]);
		if (result != TC_OK)
			result = vmc_ci_is_continue(&track[i], result);
	}
	return result;
}

/*
 * Records result as the result of the check-in of track and tells whether the check-in goes on with the next track:
 * TC_OK after the failures that concern only this track, result otherwise.
 */
static tc_result_t vmc_ci_is_continue(vmc_ci_track_t *track, tc_result_t result)
{
	switch (result) {
	case TC_ERR_MQT_TRACK_CODEC_UNKNOWN:
	case TC_ERR_MQT_TRACK_MEDIA_DATA_UNKNOWN:
		track->result = result;
		return TC_OK;
	case TC_ERR_RIGHT_CONDITION:
		track->result = result;
		return TC_OK;
	case TC_ERR_RIGHT_MISMATCH:
	case TC_ERR_RIGHT_CORRUPT:
	case TC_ERR_RIGHT_IO:
	case TC_ERR_RIGHT_NOT_FOUND:
		track->result = result;
		return TC_OK;
	case TC_ERR_MQT_CORRUPT:
	case TC_ERR_MQT_IO:
		track->result = result;
		return TC_OK;
	default:
		track->result = result;
		return result;
	}
}
