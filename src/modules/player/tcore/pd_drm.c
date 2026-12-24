/*
 * The DRM side of a check-out or a check-in to a portable device: the usage right of the track and the DRM
 * context of its service, the content key encrypted for the device, and the completion that updates the usage
 * status and the check-out list.
 */
#include <sys/types.h>
#include <stdlib.h>
#include <string.h>

#include "tsalwrap.h"
#include "tsalwrap_drm.h"
#include "tc_types.h"
#include "tc_log.h"
#include "tc_error_map.h"
#include "tc_icvman.h"
#include "tc_internal.h"
#include "tc_init_drm_table_wrapper.h"
#include "tc_dataloader.h"
#include "ri.h"
#include "pdlcm.h"
#include "mqt_utils.h"
#include "colist_man.h"
#include "pd_drm.h"

/* The files of the DRM file table a check-out or a check-in uses. */
#define PD_DRM_FTABLE_FLAGS \
	(DRM_FTABLE_URIGHT | DRM_FTABLE_MQT_SEC_INFO | DRM_FTABLE_USTAT | DRM_FTABLE_SMD | DRM_FTABLE_ICV | DRM_FTABLE_DNK)

/* The size of the buffer the security information with the local EKB is made in. */
#define PD_SEC_INFO_MAX 10240

/*
 * Loads the usage right ur_path of the track whose content ID is cid into drm_data, opens the DRM context of its
 * service and loads the check-out list into drm_data, opened in *colist_handle_p.
 */
tc_result_t pd_drm_init(char *ur_path, u_char *cid, DRMDataForLCM *drm_data, tc_icv_handle_t *colist_handle_p)
{
	char service_id[3];
	tc_result_t result;

	if ((result = load_ur_data(ur_path, &drm_data->ur_data, &drm_data->ur_size)) != TC_OK) {
		write_log(TC_LOG_ERR, "%s() Can't load UsageRight data load_ur_data() tc_result_t = %d", __FUNCTION__,
		    result);
		return result;
	}
	if ((result = get_service_id((char *)drm_data->ur_data, drm_data->ur_size, service_id)) != TC_OK) {
		write_log(TC_LOG_ERR, "%s() Can't get ServiceID get_service_id() tc_result_t = %d", __FUNCTION__,
		    result);
		free(drm_data->ur_data);
		return result;
	}
	if (memcmp(service_id, cid, 1) != 0) {
		write_log(TC_LOG_ERR, "%s() Service ID isn't equal ContentID", __FUNCTION__);
		free(drm_data->ur_data);
		return TC_ERR_RIGHT_MISMATCH;
	}
	memcpy(drm_data->ftable.sp_id, service_id, sizeof(drm_data->ftable.sp_id));
	if ((result = tc_error_map(drm_init((u_char *)service_id, &drm_data->drm_context), "drm_init()")) != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. drm_init()", __FUNCTION__);
		free(drm_data->ur_data);
		return result;
	}
	if ((result = get_co_list(drm_data, colist_handle_p)) != TC_OK) {
		write_log(TC_LOG_ERR, "%s() get_co_list() tc_result_t = %d", __FUNCTION__, result);
		free(drm_data->ur_data);
		drm_fin(&drm_data->drm_context);
		return result;
	}
	return TC_OK;
}

/*
 * Completes the check-out or the check-in of the LCM domain_id: the DRM updates the usage status, and the
 * check-out list is saved to colist_handle.
 */
tc_result_t pd_drm_complete(int domain_id, DRMDataForLCM *drm_data, tc_icv_handle_t colist_handle)
{
	tc_drm_table_handle_t table_handle;
	tc_result_t result;
	tc_icvman_result_t ret;

	drm_data->ftable.flag = PD_DRM_FTABLE_FLAGS;
	drm_data->ftable.mqt_sec_info_size = drm_data->sinfo_size;
	drm_data->ftable.uright_size = drm_data->ur_size;
	drm_data->ftable.mqt_sec_info_p = drm_data->sinfo;
	drm_data->ftable.uright_p = drm_data->ur_data;
	if ((result = tc_init_drm_table_wrap(&drm_data->ftable, &table_handle, 0)) != TC_OK) {
		write_log(TC_LOG_ERR, "%s() tc_init_drm_table_wrap() tc_result_t = %d", __FUNCTION__, result);
		return result;
	}
	if ((result = tc_error_map(drm_data->drm_context.complete(domain_id, &drm_data->ftable, &drm_data->drm_session),
	         "pd_drm_complete()"))
	    != TC_OK) {
		/* Nothing of the table is saved. */
		drm_data->ftable.flag = 0;
		fin_drm_table(table_handle, &drm_data->ftable);
		write_log(TC_LOG_ERR, "%s() drm_context.complete()", __FUNCTION__);
		return result;
	}
	if ((result = set_co_list(drm_data, colist_handle)) != TC_OK) {
		write_log(TC_LOG_ERR, "%s() set_co_list() failed", __FUNCTION__);
		drm_data->ftable.flag = 0;
		fin_drm_table(table_handle, &drm_data->ftable);
		return result;
	}
	if ((ret = fin_drm_table(table_handle, &drm_data->ftable)) != TC_ICVMAN_OK) {
		write_log(TC_LOG_ERR, "%s() fin_drm_table() = %d", __FUNCTION__, ret);
		switch (ret) {
		case TC_ICVMAN_ERR_ICV:
			return TC_ERR_SYSTEM_DATA;
		case TC_ICVMAN_ERR_FILE_IO:
			return TC_ERR_FATAL;
		default:
			return TC_ERR_SYSTEM_DATA;
		}
	}
	return TC_OK;
}

/* Releases what pd_drm_init() loaded and opened. */
tc_result_t pd_drm_fin(DRMDataForLCM *drm_data, tc_icv_handle_t colist_handle)
{
	tc_result_t result;

	free(drm_data->ur_data);
	if ((result = fin_co_list(drm_data, colist_handle)) != TC_OK) {
		write_log(TC_LOG_ERR, "%s() fin_co_list()", __FUNCTION__);
		drm_fin(&drm_data->drm_context);
		return result;
	}
	if ((result = tc_error_map(drm_fin(&drm_data->drm_context), "drm_fin()")) != TC_OK) {
		write_log(TC_LOG_ERR, "%s() drm_fin()", __FUNCTION__);
		return result;
	}
	return TC_OK;
}

/*
 * Has the DRM encrypt the content key of the track for the LCM domain_id, with the security information of the
 * track carrying the local EKB of the usage right.
 */
tc_result_t pd_get_encck(int domain_id, DRMDataForLCM *drm_data)
{
	u_char sinfo[PD_SEC_INFO_MAX];
	tc_drm_table_handle_t table_handle;
	int sinfo_size = sizeof(sinfo);
	u_char *mqt_sec_info_p;
	int mqt_sec_info_size;
	tc_result_t result;

	drm_data->ftable.mqt_sec_info_size = drm_data->sinfo_size;
	drm_data->ftable.uright_size = drm_data->ur_size;
	if ((result = tc_error_map(lcm_vmc_create_senddata_to_drm(drm_data), "lcm_vmc_create_senddata_to_drm()"))
	    != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. lcm_vmc_create_senddata_to_drm()", __FUNCTION__);
		return result;
	}
	drm_data->ftable.flag = PD_DRM_FTABLE_FLAGS;
	if ((result = tc_init_drm_table_wrap(&drm_data->ftable, &table_handle, 1)) != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. tc_init_drm_table_wrap() tc_result_t = %d", __FUNCTION__, result);
		return result;
	}
	mqt_sec_info_p = drm_data->ftable.mqt_sec_info_p;
	mqt_sec_info_size = drm_data->ftable.mqt_sec_info_size;
	if ((result = tc_convert_secinfo(mqt_sec_info_p, mqt_sec_info_size, sinfo, &sinfo_size,
	         drm_data->ftable.uright_p, drm_data->ftable.uright_size))
	    != TC_OK) {
		drm_data->ftable.flag = 0;
		fin_drm_table(table_handle, &drm_data->ftable);
		write_log(TC_LOG_ERR, "%s() failed. tc_convert_secinfo() tc_result_t = %d", __FUNCTION__, result);
		return result;
	}

	/* The DRM reads the converted security information, and the table keeps the one of the track. */
	drm_data->ftable.mqt_sec_info_p = sinfo;
	drm_data->ftable.mqt_sec_info_size = sinfo_size;
	if ((result =
	            tc_error_map(drm_data->drm_context.get_encck(domain_id, &drm_data->ftable, &drm_data->drm_session),
	                "drm.get_encck()"))
	    != TC_OK) {
		write_log(TC_LOG_ERR, "%s() get_encck()", __FUNCTION__);
		drm_data->ftable.mqt_sec_info_p = mqt_sec_info_p;
		drm_data->ftable.mqt_sec_info_size = mqt_sec_info_size;
		drm_data->ftable.flag = 0;
		fin_drm_table(table_handle, &drm_data->ftable);
		return result;
	}
	drm_data->ftable.mqt_sec_info_p = mqt_sec_info_p;
	drm_data->ftable.mqt_sec_info_size = mqt_sec_info_size;
	fin_drm_table(table_handle, &drm_data->ftable);
	return TC_OK;
}
