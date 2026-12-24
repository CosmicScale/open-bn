/*
 * The check-out context of a Net MD recorder: its setup from the track of an MQT file, and the end of the check-out,
 * completed or aborted.
 */
#include <stdlib.h>
#include <string.h>

#include "tc_types.h"
#include "tc_cid.h"
#include "tc_log.h"
#include "tc_pd.h"
#include "pd_drm.h"
#include "pd_utils.h"
#include "netmd_utils.h"
#include "ri.h"
#include "mf_api.h"
#include "tc_get_contents_info.h"
#include "tc_error_map.h"
#include "netmd_co_context.h"
#include "netmd_co.h"

tc_result_t netmd_checkout_init_context(tc_mqt_context_t mqt_context, unsigned int track_no, char *ur_path,
    tc_pd_t *pd_p, void *track_name_p, tc_checkout_context_t *checkout_context_p, unsigned int *total_p)
{
	tc_at3_info_t at3_info;
	char secinfo[0x2800];
	tc_cid_t cid;
	size_t secinfo_size;
	unsigned int time;
	netmd_checkout_context_t **context_p = (netmd_checkout_context_t **)checkout_context_p;
	tc_result_t result;

	result = check_mqt_netmd(mqt_context, track_no, &at3_info);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() check_mqt() tc_result_t = %d", __FUNCTION__, result);
		return result;
	}
	result = get_track_cid(mqt_context, track_no, cid);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() get_track_cid() tc_result_t = %d", __FUNCTION__, result);
		return result;
	}
	if (!get_mqt_secinfo(mqt_context, track_no, secinfo, &secinfo_size)) {
		write_log(TC_LOG_ERR, "%s() get_mqt_secinfo() failed", __FUNCTION__);
		return TC_ERR_MQT_CORRUPT;
	}
	*context_p = malloc(sizeof(netmd_checkout_context_t));
	if (*context_p == NULL) {
		write_log(TC_LOG_ERR, "%s() Can't malloc checkout_context", __FUNCTION__);
		return TC_ERR_OUT_OF_MEM;
	}
	result = pd_drm_init(ur_path, cid, &(*context_p)->data.drm_data, &(*context_p)->colist_handle);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() pd_drm_init() tc_result_t = %d", __FUNCTION__, result);
		goto free_context;
	}
	(*context_p)->common.mqt_context = mqt_context;
	(*context_p)->common.track_no = track_no;
	(*context_p)->common.pd = *pd_p;
	(*context_p)->track_name = *(netmd_track_name_t *)track_name_p;
	set_in_at3_info(at3_info, &(*context_p)->data.at3_param);
	(*context_p)->data.drm_data.ftable.uright_p = (*context_p)->data.drm_data.ur_data;
	(*context_p)->data.drm_data.ftable.uright_size = (*context_p)->data.drm_data.ur_size;
	(*context_p)->data.drm_data.sinfo = secinfo;
	(*context_p)->data.drm_data.ftable.mqt_sec_info_p = (*context_p)->data.drm_data.sinfo;
	(*context_p)->data.drm_data.sinfo_size = secinfo_size;
	(*context_p)->data.drm_data.ftable.mqt_sec_info_size = (*context_p)->data.drm_data.sinfo_size;
	memcpy((*context_p)->data.cont, "\x01\x0f\x50\x00\x00\x06\x00\x00\x00\x00\x00\x00\x00\x00\x00\x01", 16);
	result = pd_get_encck(4, &(*context_p)->data.drm_data);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() pd_get_encck() failed", __FUNCTION__);
		goto fin;
	}
	result = tc_get_track_size(mqt_context, track_no, (size_t *)&(*context_p)->data.track_size);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() tc_get_track_size() tc_result_t = %d", __FUNCTION__, result);
		goto fin;
	}
	*total_p = (*context_p)->data.track_size;
	(*context_p)->data.block_count =
	    ROUND_UP((*context_p)->data.track_size, (int)(*context_p)->data.at3_param.block_size)
	    / (int)(*context_p)->data.at3_param.block_size;
	(*context_p)->data.unk_120 = 1;
	(*context_p)->data.fd = (*context_p)->common.pd.fd;
	(*context_p)->data.remain = NetMDFileSpace((*context_p)->data.fd, 1);
	if ((*context_p)->data.remain == -1) {
		write_log(TC_LOG_ERR, "%s() NetMDFileSpace() is failed", __FUNCTION__);
		result = TC_ERR_DEVICE_IO;
		goto fin;
	}
	if ((*context_p)->data.remain < (*context_p)->data.track_size + (*context_p)->data.block_count * 16) {
		result = TC_ERR_DEVICE_OUT_OF_SPACE;
		write_log(TC_LOG_ERR, "Insufficient Space in NetMD for CO. remain: %d < block_count * 16: %d",
		    (*context_p)->data.remain, (*context_p)->data.block_count * 16);
		goto fin;
	}
	(*context_p)->data.converted = 0;
	result = tc_error_map(lcm_vmc_generate_cid(&(*context_p)->data.drm_data, (*context_p)->data.cid, 20),
	    "lcm_vmc_generate_cid()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() lcm_vmc_generate_cid()", __FUNCTION__);
		goto fin;
	}
	(*context_p)->data.mqt_fd = mqt_context->fd;
	time = 0;
	result = mfCSeekFromTime((*context_p)->common.mqt_context->mqt_wrapper, (*context_p)->common.track_no, &time);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() mfCSeekFromTime() tc_result_t = [%d] line = [%d]", __FUNCTION__, result,
		    __LINE__);
		if (result == TC_ERR_END_OF_TRACK || result == TC_ERR_MQT_NOT_READY) {
			result = TC_ERR_MQT_CORRUPT;
		}
		goto fin;
	}
	(*context_p)->data.track = NetMDFileCount((*context_p)->data.fd);
	if ((*context_p)->data.track < 0) {
		result = TC_ERR_DEVICE_IO;
		goto fin;
	}
	(*context_p)->data.track++;
	if (!NetMDSendRecv((*context_p)->data.fd, NETMD_AUTHENTICATION_START, NULL, 0, 0, 0)) {
		write_log(TC_LOG_ERR, "%s() NetMDSendRecv(AUTHENTICATION_START) is failed", __FUNCTION__);
		result = TC_ERR_DEVICE_IO;
		goto fin;
	}
	result = netmd_co_init(&(*context_p)->data);
	if (result == TC_OK) {
		return TC_OK;
	}
	write_log(TC_LOG_ERR, "%s() netmd_co_init() tc_result_t = %d", __FUNCTION__, result);

fin:
	pd_drm_fin(&(*context_p)->data.drm_data, (*context_p)->colist_handle);
free_context:
	free(*context_p);
	return result;
}

tc_result_t netmd_checkout_fin_context(tc_checkout_context_t checkout_context, void *checkout_info_p, void *id_p)
{
	netmd_checkout_context_t *context = (netmd_checkout_context_t *)checkout_context;
	netmd_checkout_info_t *checkout_info = checkout_info_p;
	tc_result_t result;

	if (context->data.remain > 0) {
		write_log(TC_LOG_ERR, "%s() CO size remain = %ld", __FUNCTION__, context->data.remain);
		result = TC_OK;
		goto abort;
	}
	if (context->state == 0) {
		result = TC_OK;
		goto abort;
	}
	result = netmd_co_fin(context, checkout_info, id_p);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() netmd_co_fin() tc_result_t = %d", __FUNCTION__, result);
		goto abort;
	}
	result = netmd_complete_checkout(&context->data, context->colist_handle);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() netmd_complete_checkout() tc_result_t = %d", __FUNCTION__, result);
		goto abort;
	}
	if (context->state == 1 && context->data.remain == 0) {
		memset(checkout_info->cid, 0, sizeof(checkout_info->cid));
		checkout_info->pd_type = TC_PD_NETMD;
		memset(checkout_info->mgid, 0, sizeof(checkout_info->mgid));
		checkout_info->hash_id[0] = context->data.hash_id[0];
		checkout_info->hash_id[1] = context->data.hash_id[1];
		checkout_info->fno = 0;
	}
	result = pd_drm_fin(&context->data.drm_data, context->colist_handle);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. pd_drm_fin() tc_result_t = %d", __FUNCTION__, result);
		goto end;
	}
	NetMDSendRecv(context->data.fd, NETMD_AUTHENTICATION_END, NULL, 0, 0, 0);
	free(context);
	return TC_OK;

abort:
	pd_drm_fin(&context->data.drm_data, context->colist_handle);
	NetMDSendRecv(context->data.fd, NETMD_SEND_CONTENTS_DATA, NULL, -1, 0, 0);
	NetMDTerminate(context->data.fd, 0);
end:
	NetMDSendRecv(context->data.fd, NETMD_AUTHENTICATION_END, NULL, 0, 0, 0);
	free(context);
	return result;
}
