/*
 * The check-out context of a Memory Stick Walkman (MSWM): the preparation of the memory stick and of its playback
 * list, the setup of the check-out from the track of an MQT file, and its end.
 */
#include <stdlib.h>
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_mqt.h"
#include "tc_cid.h"
#include "tc_pd.h"
#include "pd_drm.h"
#include "pd_utils.h"
#include "ri.h"
#include "mf_api.h"
#include "tc_get_contents_info.h"
#include "tc_error_map.h"
#include "tc_misc.h"
#include "tc_ms_device.h"
#include "tc_ms_directory.h"
#include "mswm_co_context.h"
#include "mswm_co.h"

/* The version the playback list is written with. */
#define MSWM_PBLIST_VERSION 21

/*
 * Prepares the memory stick of the device *pd_p for a check-out into data: the stick must be present and
 * writable, and its playback list is read, or created when the stick has none.
 */
tc_result_t mswm_init(mswm_co_data_t *data, tc_pd_t *pd_p)
{
	mswm_ms_t *ms = &data->ms;
	MGRMS *mgrms = &ms->mgrms;
	Pblist *pblist = &ms->pblist;
	unsigned int unit;
	u_char *mgid;
	int ret;
	tc_result_t result;

	memset(mgrms, 0, sizeof(MGRMS));
	ms->unk_00 = 0;
	unit = pd_p->unit;
	if (unit >= 26) {
		write_log(TC_LOG_ERR, "%s() failed. Illegal unit no.", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	tc_mgms_ekb_create(&mgrms->ekb, unit, 0);
	MGPDCmd_Init(&mgrms->cmd, pd_p->fd, ms->unit, 2);
	if (!MGPDCmd_IsMediaExist(&mgrms->cmd)) {
		write_log(TC_LOG_ERR, "%s() failed. MemoryStick not found.", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	mgrms->writable = !MGPDCmd_IsWriteProtected(&mgrms->cmd);
	if (!mgrms->writable) {
		write_log(TC_LOG_ERR, "%s() failed. MemoryStick is write protected.", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	mgrms->icv_size = 5120;
	mgrms->session_size = 1024;
	mgrms->unk_2908 = ms->unk_00;
	mgrms->unit = unit;
	ms->unit = unit;
	mgid = MGRMS_GetMemoryStickMGID(mgrms);
	if (mgid == NULL) {
		write_log(TC_LOG_ERR, "%s() error. Can't get MGID", __FUNCTION__);
		return TC_ERR_DEVICE_AUTH;
	}
	memcpy(data->mgid, mgid, sizeof(data->mgid));
	memset(ms->trkinf.ck_kstm, 0xFF, sizeof(ms->trkinf.ck_kstm));
	memset(ms->trkinf.ck_kek, 0xFF, sizeof(ms->trkinf.ck_kek));
	memset(ms->trkinf.unk_18, 0xFF, sizeof(ms->trkinf.unk_18));
	Pblist_create(pblist, unit);
	if (!Pblist_load(pblist)) {
		ret = tc_ms_mkdir(unit, "/HIFI");
		if (ret != 0 && ret != 3) {
			write_log(TC_LOG_ERR, "%s() failed. Can't make directory on MemoryStick.", __FUNCTION__);
			return TC_ERR_DEVICE_IO;
		}
		Pblist_init(&ms->pblist);
		if (!Pblist_save(&ms->pblist, 0)) {
			write_log(TC_LOG_ERR, "%s() failed. Can't Pblist_save", __FUNCTION__);
			return TC_ERR_FATAL;
		}
	} else {
		memset(pblist->file.content_key, 0xFF, sizeof(pblist->file.content_key));
		memset(pblist->file.unk_338, 0xFF, sizeof(pblist->file.unk_338));
		BE_Write2(pblist->file.version, MSWM_PBLIST_VERSION);
		BE_Write2(pblist->file.tail_version, MSWM_PBLIST_VERSION);
	}
	result = MGRMS_Init(mgrms);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. MGRMS_Init error.", __FUNCTION__);
		return result;
	}
	return TC_OK;
}

/*
 * Sets up the check-out of the track track_no of mqt_context to the Memory Stick Walkman *pd_p, with the usage rule
 * of the file ur_path, and returns it in *checkout_context_p. *total_p receives the size of the track.
 */
tc_result_t mswm_checkout_init_context(tc_mqt_context_t mqt_context, unsigned int track_no, char *ur_path,
    tc_pd_t *pd_p, void *track_name_p, tc_checkout_context_t *checkout_context_p, unsigned int *total_p)
{
	tc_at3_info_t at3_info;
	char secinfo[0x2800];
	tc_cid_t cid;
	int free_size;
	unsigned int time;
	mswm_checkout_context_t **context_p = (mswm_checkout_context_t **)checkout_context_p;
	mswm_checkout_context_t *context;
	mswm_co_data_t *data;
	tc_result_t result;

	write_log(TC_LOG_DEBUG, "%s() start", __FUNCTION__);
	if (mqt_context->mqt_info.track_info_p[track_no].media_data != TC_TRACK_MEDIA_DATA_AUDIO) {
		write_log(TC_LOG_ERR, "%s() This track is unknown media data", __FUNCTION__);
		return TC_ERR_MQT_TRACK_MEDIA_DATA_UNKNOWN;
	}
	if (mqt_context->mqt_info.track_info_p[track_no].codec != TC_TRACK_CODEC_AT3) {
		write_log(TC_LOG_ERR, "%s() This track is unknown codec", __FUNCTION__);
		return TC_ERR_MQT_TRACK_CODEC_UNKNOWN;
	}
	*context_p = malloc(sizeof(mswm_checkout_context_t));
	if (*context_p == NULL) {
		write_log(TC_LOG_ERR, "%s() Can't malloc checkout_context", __FUNCTION__);
		return TC_ERR_OUT_OF_MEM;
	}
	result = mswm_init(&(*context_p)->data, pd_p);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() error. mswm init failed", __FUNCTION__);
		goto free_context;
	}
	result = get_track_cid(mqt_context, track_no, cid);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() get_track_cid() tc_result_t = %d", __FUNCTION__, result);
		goto free_context;
	}
	result = pd_drm_init(ur_path, cid, &(*context_p)->data.drm_data, &(*context_p)->colist_handle);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() pd_drm_init error", __FUNCTION__);
		goto free_context;
	}
	(*context_p)->common.mqt_context = mqt_context;
	(*context_p)->common.track_no = track_no;
	(*context_p)->common.pd = *pd_p;
	(*context_p)->track_name = *(mswm_track_name_t *)track_name_p;
	context = *context_p;
	data = &context->data;
	result = tc_get_audio_info(context->common.mqt_context, context->common.track_no, &at3_info);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() error. Can't get audio info", __FUNCTION__);
		goto fin;
	}
	set_in_at3_info(at3_info, &data->at3_param);
	if (!get_mqt_secinfo((*context_p)->common.mqt_context, (*context_p)->common.track_no, secinfo,
	        (size_t *)&data->drm_data.sinfo_size)) {
		write_log(TC_LOG_ERR, "%s() error. Can't get mqt secinfo.", __FUNCTION__);
		result = TC_ERR_MQT_CORRUPT;
		goto fin;
	}
	data->drm_data.sinfo = secinfo;
	data->drm_data.ftable.uright_p = data->drm_data.ur_data;
	data->drm_data.ftable.uright_size = data->drm_data.ur_size;
	data->drm_data.ftable.mqt_sec_info_p = data->drm_data.sinfo;
	data->drm_data.ftable.mqt_sec_info_size = data->drm_data.sinfo_size;
	result = pd_get_encck(4, &data->drm_data);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() error. Can't get enc ck", __FUNCTION__);
		goto fin;
	}
	result = tc_get_track_size(mqt_context, track_no, (size_t *)&data->track_size);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() error. Can't get track size", __FUNCTION__);
		goto fin;
	}
	*total_p = data->track_size;
	data->block_count =
	    ROUND_UP(data->track_size, (int)data->at3_param.block_size) / (int)data->at3_param.block_size;
	data->converted = 0;
	result = lcm_vmc_generate_cid(&data->drm_data, (u_char *)data->cid, 20);
	if (result != TC_SUCCESS) {
		write_log(TC_LOG_ERR, "%s() lcm_vmc_generate_cid() = %d", __FUNCTION__, result);
		result = tc_error_map(result, "lcm_vmc_generate_cid()");
		goto fin;
	}
	data->mqt_fd = mqt_context->fd;
	if (tc_ms_get_info(pd_p->unit, &free_size) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. Can't get MemoryStick remain space.", __FUNCTION__);
		result = TC_ERR_DEVICE_IO;
		goto fin;
	}
	data->remain = free_size;
	if (data->remain <= (data->block_count + 1) * 0x4000) {
		write_log(TC_LOG_ERR, "%s() failed. Insufficient Space in MGMS.", __FUNCTION__);
		result = TC_ERR_DEVICE_OUT_OF_SPACE;
		goto fin;
	}
	time = 0;
	result = mfCSeekFromTime((*context_p)->common.mqt_context->mqt_wrapper, (*context_p)->common.track_no, &time);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() tc_result_t = [%d] line = [%d]", __FUNCTION__, result, __LINE__);
		if (result == TC_ERR_END_OF_TRACK || result == TC_ERR_MQT_NOT_READY) {
			result = TC_ERR_MQT_CORRUPT;
		}
		goto fin;
	}
	result = mswm_co_init(data, track_name_p);
	if (result == TC_OK) {
		return TC_OK;
	}
	write_log(TC_LOG_ERR, "%s() failed", __FUNCTION__);

fin:
	pd_drm_fin(&(*context_p)->data.drm_data, (*context_p)->colist_handle);
free_context:
	free(*context_p);
	return result;
}

/* Returns the memory stick and the content of the check-out context checkout_context in *checkout_info_p. */
tc_result_t mswm_checkout_get_checkout_info(tc_checkout_context_t checkout_context, void *checkout_info_p)
{
	mswm_checkout_context_t *context = (mswm_checkout_context_t *)checkout_context;
	mswm_checkout_info_t *info = (mswm_checkout_info_t *)checkout_info_p;

	info->cid[0] = context->data.cid[0];
	info->cid[1] = context->data.cid[1];
	info->cid[2] = context->data.cid[2];
	info->cid[3] = context->data.cid[3];
	info->cid[4] = context->data.cid[4];
	info->pd_type = TC_PD_MSWM;
	info->mgid[0] = ((u_int *)context->data.mgid)[0];
	info->mgid[1] = ((u_int *)context->data.mgid)[1];
	info->mgid[2] = ((u_int *)context->data.mgid)[2];
	info->mgid[3] = ((u_int *)context->data.mgid)[3];
	info->fno = context->data.fno;
	return TC_OK;
}

/*
 * Ends the check-out context checkout_context and frees it. A completed check-out returns its information in
 * *checkout_info_p.
 */
tc_result_t mswm_checkout_fin_context(tc_checkout_context_t checkout_context, void *checkout_info_p, void *id_p)
{
	tc_result_t result;

	result = mswm_co_fin((mswm_checkout_context_t *)checkout_context, checkout_info_p, id_p);
	if (result == TC_OK) {
		result = mswm_checkout_get_checkout_info(checkout_context, checkout_info_p);
	}
	free(checkout_context);
	return result;
}
