/*
 * The check-out context of a Memory Card (VMC) or a Falcon device: its setup from the track of an MQT file, and the
 * end of the check-out, completed or aborted.
 */
#include <stdlib.h>
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_mqt.h"
#include "tc_cid.h"
#include "tc_pd.h"
#include "pd_drm.h"
#include "vmc_co.h"
#include "vmc_co_context.h"
#include "ri.h"
#include "pd_utils.h"
#include "tc_get_contents_info.h"
#include "tc_error_map.h"

/*
 * Sets up the check-out of the track track_no of mqt_context to the device *pd_p, with the usage rule of the file
 * ur_path, and returns it in *checkout_context_p. *total_p receives the bytes the device takes for the track.
 */
tc_result_t vmc_checkout_init_context(tc_mqt_context_t mqt_context, unsigned int track_no, char *ur_path, tc_pd_t *pd_p,
    void *track_name_p, tc_checkout_context_t *checkout_context_p, unsigned int *total_p)
{
	tc_at3_info_t at3_info;
	char secinfo[0x2800];
	tc_cid_t cid;
	size_t secinfo_size;
	vmc_checkout_context_t **context_p = (vmc_checkout_context_t **)checkout_context_p;
	tc_result_t result;

	result = vmc_check_mqt(mqt_context, track_no, &at3_info);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d vmc_check_mqt() tc_result_t = %d", __FUNCTION__, __LINE__, result);
		return result;
	}
	result = get_track_cid(mqt_context, track_no, cid);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d get_track_cid() tc_result_t = %d", __FUNCTION__, __LINE__, result);
		return result;
	}
	if (!get_mqt_secinfo(mqt_context, track_no, secinfo, &secinfo_size)) {
		write_log(TC_LOG_ERR, "%s() %d get_mqt_secinfo() failed", __FUNCTION__, __LINE__);
		return TC_ERR_MQT_CORRUPT;
	}
	*context_p = malloc(sizeof(vmc_checkout_context_t));
	if (*context_p == NULL) {
		write_log(TC_LOG_ERR, "%s() %d Can't malloc checkout_context", __FUNCTION__, __LINE__);
		return TC_ERR_OUT_OF_MEM;
	}
	memset(*context_p, 0, sizeof(vmc_checkout_context_t));
	(*context_p)->data.rest_size = 0;
	(*context_p)->data.sent_size = 0;
	(*context_p)->data.state = VMC_CO_STATE_INIT;
	result = pd_drm_init(ur_path, cid, &(*context_p)->data.drm_data, &(*context_p)->colist_handle);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d pd_drm_init() tc_result_t = %d", __FUNCTION__, __LINE__, result);
		goto free_context;
	}
	(*context_p)->mqt_context = mqt_context;
	(*context_p)->track_no = track_no;
	(*context_p)->pd = *pd_p;
	(*context_p)->track_name = *(vmc_track_name_t *)track_name_p;
	set_in_at3_info(at3_info, &(*context_p)->data.at3_param);
	(*context_p)->data.drm_data.sinfo = secinfo;
	(*context_p)->data.drm_data.sinfo_size = secinfo_size;
	(*context_p)->data.drm_data.ftable.uright_p = (*context_p)->data.drm_data.ur_data;
	(*context_p)->data.drm_data.ftable.uright_size = (*context_p)->data.drm_data.ur_size;
	(*context_p)->data.drm_data.ftable.mqt_sec_info_p = (*context_p)->data.drm_data.sinfo;
	(*context_p)->data.drm_data.ftable.mqt_sec_info_size = (*context_p)->data.drm_data.sinfo_size;
	result = pd_get_encck(2, &(*context_p)->data.drm_data);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d pd_get_encck() tc_result_t = %d", __FUNCTION__, __LINE__, result);
		goto fin;
	}
	result = tc_get_track_size(mqt_context, track_no, (size_t *)&(*context_p)->data.data_end);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d tc_get_track_size() tc_result_t = %d", __FUNCTION__, __LINE__, result);
		goto fin;
	}
	if (pd_p->type == TC_PD_VMC) {
		*total_p = ROUND_UP((*context_p)->data.data_end + VMC_HEADER_SIZE, 0x400);
		(*context_p)->data.total_size = *total_p;
		result = vmc_co_init(*context_p);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s() %d vmc_co_init() tc_result_t = %d", __FUNCTION__, __LINE__, result);
			goto fin;
		}
	} else {
		*total_p = (*context_p)->data.data_end;
		(*context_p)->data.total_size = *total_p;
		result = falcon_co_init((struct falcon_co_context *)*context_p);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s() %d falcon_co_init() tc_result_t = %d", __FUNCTION__, __LINE__,
			    result);
			goto fin;
		}
	}
	if ((*context_p)->data.space < (*context_p)->data.total_size) {
		write_log(TC_LOG_ERR, "%s() %d Insufficient Space in PD for CO. remain: %d < vmc_content_size: %d",
		    __FUNCTION__, __LINE__, (*context_p)->data.space, (*context_p)->data.total_size);
		result = TC_ERR_DEVICE_OUT_OF_SPACE;
		goto fin;
	}
	result = tc_error_map(lcm_vmc_generate_cid(&(*context_p)->data.drm_data, (u_char *)(*context_p)->data.cid, 20),
	    "lcm_vmc_generate_cid()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d lcm_vmc_generate_cid() tc_result_t = %d", __FUNCTION__, __LINE__,
		    result);
		goto fin;
	}
	if (pd_p->type == TC_PD_VMC) {
		result = vmc_co_auth(*context_p);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s() %d vmc_co_auth() tc_result_t = %d", __FUNCTION__, __LINE__, result);
			goto fin;
		}
	} else {
		result = falcon_co_auth((struct falcon_co_context *)*context_p);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s() %d falcon_co_auth() tc_result_t = %d", __FUNCTION__, __LINE__,
			    result);
			goto fin;
		}
	}
	(*context_p)->valid = TC_TRUE;
	return TC_OK;

fin:
	pd_drm_fin(&(*context_p)->data.drm_data, (*context_p)->colist_handle);
free_context:
	free(*context_p);
	return result;
}

/* Returns the device and the content of the check-out context checkout_context in *checkout_info_p. */
tc_result_t vmc_checkout_get_checkout_info(tc_checkout_context_t checkout_context, void *checkout_info_p)
{
	vmc_checkout_context_t *context = (vmc_checkout_context_t *)checkout_context;
	vmc_checkout_info_t *info = (vmc_checkout_info_t *)checkout_info_p;

	info->pd_type = context->pd.type;
	info->mgid[0] = ((u_int *)context->data.mgid)[0];
	info->mgid[1] = ((u_int *)context->data.mgid)[1];
	info->mgid[2] = ((u_int *)context->data.mgid)[2];
	info->mgid[3] = ((u_int *)context->data.mgid)[3];
	info->cid[0] = context->data.cid[0];
	info->cid[1] = context->data.cid[1];
	info->cid[2] = context->data.cid[2];
	info->cid[3] = context->data.cid[3];
	info->cid[4] = context->data.cid[4];
	return TC_OK;
}

/*
 * Ends the check-out context checkout_context and frees it. A check-out that sent the whole track returns its
 * information in *checkout_info_p and in *id_p which of its names were written to the device; any other is
 * cancelled on the device.
 */
tc_result_t vmc_checkout_fin_context(tc_checkout_context_t checkout_context, void *checkout_info_p, void *id_p)
{
	vmc_checkout_context_t *context = (vmc_checkout_context_t *)checkout_context;
	u_int *id = (u_int *)id_p;
	tc_result_t result;

	if (!context->valid) {
		result = TC_OK;
		goto cancel;
	}
	if (context->data.sent_size != context->data.total_size) {
		write_log(TC_LOG_ERR, "%s() %d CO size remain = %ld", __FUNCTION__, __LINE__,
		    context->data.total_size - context->data.sent_size);
		result = TC_OK;
		goto cancel;
	}
	result = vmc_checkout_get_checkout_info(checkout_context, checkout_info_p);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d vmc_checkout_get_checkout_info() tc_result_t = %d", __FUNCTION__,
		    __LINE__, result);
		goto cancel;
	}
	id[0] = context->data.name_set[0];
	id[1] = context->data.name_set[1];
	id[2] = context->data.name_set[2];
	id[3] = context->data.name_set[3];
	id[4] = context->data.name_set[4];
	id[5] = context->data.name_set[5];
	result = pd_drm_fin(&context->data.drm_data, context->colist_handle);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d pd_drm_fin() tc_result_t = %d", __FUNCTION__, __LINE__, result);
		goto fin;
	}
	free(context);
	return TC_OK;

cancel:
	if (context->data.state == VMC_CO_STATE_SEND) {
		if (context->pd.type == TC_PD_VMC) {
			vmc_cancel_vmc_progress(&context->pd);
		} else {
			falcon_cancel_falcon_progress((struct falcon_progress *)&context->pd);
		}
	}
	pd_drm_fin(&context->data.drm_data, context->colist_handle);
fin:
	if (context->data.state == VMC_CO_STATE_COMPLETE || context->data.state == VMC_CO_STATE_SEND) {
		result = TC_ERR_DEVICE_IO_CONTENT;
	}
	free(context);
	return result;
}

/*
 * Checks that the track track_no of mqt_context can be checked out to the device: an ATRAC3 audio track. Its ATRAC3
 * information goes to *at3_info_p.
 */
tc_result_t vmc_check_mqt(tc_mqt_context_t mqt_context, unsigned int track_no, tc_at3_info_t *at3_info_p)
{
	tc_result_t result;

	if (mqt_context->mqt_info.track_info_p[track_no].media_data != TC_TRACK_MEDIA_DATA_AUDIO) {
		write_log(TC_LOG_ERR, "%s() %d This track is unknown media data", __FUNCTION__, __LINE__);
		return TC_ERR_MQT_TRACK_MEDIA_DATA_UNKNOWN;
	}
	if (mqt_context->mqt_info.track_info_p[track_no].codec != TC_TRACK_CODEC_AT3) {
		write_log(TC_LOG_ERR, "%s() %d This track is unknown codec", __FUNCTION__, __LINE__);
		return TC_ERR_MQT_TRACK_CODEC_UNKNOWN;
	}
	result = tc_get_audio_info(mqt_context, track_no, at3_info_p);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d tc_get_audio_info() tc_result_t = %d", __FUNCTION__, __LINE__, result);
		return result;
	}
	return TC_OK;
}
