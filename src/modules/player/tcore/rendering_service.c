/*
 * The renderer of the OpenMG core: it opens the DRM session a track is decrypted with (the encrypted
 * content key of the track, from its usage right and security information) and decrypts the track
 * block by block, ATRAC3 audio to PCM and pictures to their plain bytes. The renderer OCM is loaded
 * once for all the open renderers.
 */
#include <sys/types.h>
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_internal.h"
#include "tc_ocmloader.h"
#include "tc_init_drm_table_wrapper.h"
#include "tsalwrap_drm.h"
#include "mqt_utils.h"
#include "pd_drm.h"
#include "ri.h"
#include "rendering_service.h"

/* The largest security information tc_convert_secinfo() converts. */
#define RENDER_SECINFO_MAX 10240

/* The files of the DRM table the renderer loads: usage right, security information, usage status,
 * SMD, ICV, DNK and the ECDSA certificate. */
#define RENDER_FTABLE_FLAGS                                                                                \
	(0x1 | 0x2 | DRM_FTABLE_USTAT | DRM_FTABLE_SMD | DRM_FTABLE_ICV | DRM_FTABLE_DNK | DRM_FTABLE_CERT_ECDSA)

/* The open renderers: the renderer OCM is initialized by the first and finalized by the last. */
int service_count = 0;

tc_result_t render_service_init(u_char *ur_data, int ur_size, char *secinfo, size_t secinfo_size, int at3_bitrate,
    int at3_mode, tc_render_context_t *render_p)
{
	tc_result_t result;
	u_char service_id[4];
	u_char secinfo_buf[RENDER_SECINFO_MAX];
	u_char *ocm;
	size_t ocm_size;
	tc_drm_table_handle_t handle;
	int secinfo_buf_size;

	ocm = NULL;
	ocm_size = 0;
	if (service_count == 0) {
		if ((result = load_ocm(OCM_RENDERER, &ocm, &ocm_size)) != TC_OK) {
			write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
			return result;
		}
		if ((result = tc_error_map(rend_init(ocm, ocm_size), "rend_init")) != TC_OK) {
			free_ocm(ocm);
			write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
			return result;
		}
		free_ocm(ocm);
	}
	service_count++;
	render_p->iv_valid = TC_FALSE;

	memset(service_id, 0, sizeof(service_id));
	if (get_service_id((char *)ur_data, ur_size, (char *)service_id) != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_RIGHT_CORRUPT, __LINE__);
		return TC_ERR_RIGHT_CORRUPT;
	}
	if ((result = tc_error_map(drm_init(service_id, &render_p->drm_context), "drm_init")) != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}

	memcpy(render_p->session.domain_id, "RENDERER", sizeof(render_p->session.domain_id));
	render_p->ftable.flag = RENDER_FTABLE_FLAGS;
	memcpy(render_p->ftable.sp_id, service_id, sizeof(render_p->ftable.sp_id));
	render_p->ftable.uright_p = ur_data;
	render_p->ftable.mqt_sec_info_p = (u_char *)secinfo;
	render_p->ftable.uright_size = ur_size;
	render_p->ftable.mqt_sec_info_size = secinfo_size;
	if ((result = tc_init_drm_table_wrap(&render_p->ftable, &handle, 0)) != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}

	secinfo_buf_size = sizeof(secinfo_buf);
	if ((result = tc_convert_secinfo(render_p->ftable.mqt_sec_info_p, render_p->ftable.mqt_sec_info_size,
	         secinfo_buf, &secinfo_buf_size, render_p->ftable.uright_p, render_p->ftable.uright_size))
	    != TC_OK) {
		render_p->ftable.flag = 0;
		fin_drm_table(handle, &render_p->ftable);
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	render_p->ftable.mqt_sec_info_p = secinfo_buf;
	render_p->ftable.mqt_sec_info_size = secinfo_buf_size;
	if ((result = tc_error_map(render_p->drm_context.get_encck(0, &render_p->ftable, &render_p->session),
	         "get_encck"))
	    != TC_OK) {
		render_p->ftable.flag = 0;
		fin_drm_table(handle, &render_p->ftable);
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}

	render_p->ftable.mqt_sec_info_p = (u_char *)secinfo;
	render_p->ftable.mqt_sec_info_size = secinfo_size;
	if ((result =
	            tc_error_map(render_p->drm_context.complete(0, &render_p->ftable, &render_p->session), "complete"))
	    != TC_OK) {
		render_p->ftable.flag = 0;
		fin_drm_table(handle, &render_p->ftable);
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}

	if (fin_drm_table(handle, &render_p->ftable) != 0) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_SYSTEM_DATA, __LINE__);
		return TC_ERR_SYSTEM_DATA;
	}
	return TC_OK;
}

tc_result_t render_service_fin(tc_render_context_t *render_p)
{
	tc_result_t result;

	if (--service_count == 0) {
		if ((result = tc_error_map(rend_fin(), "rend_fin")) != TC_OK) {
			write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
			return result;
		}
	}
	if ((result = tc_error_map(drm_fin(&render_p->drm_context), "drm_fin")) != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	return TC_OK;
}

tc_result_t render_fringe_init(u_char *ur_data, int ur_size, char *secinfo, size_t secinfo_size,
    tc_render_context_t *render_p)
{
	tc_result_t result;
	u_char service_id[4];
	u_char secinfo_buf[RENDER_SECINFO_MAX];
	u_char *ocm;
	size_t ocm_size;
	tc_drm_table_handle_t handle;
	int secinfo_buf_size;

	ocm = NULL;
	ocm_size = 0;
	if (service_count == 0) {
		if ((result = load_ocm(OCM_RENDERER, &ocm, &ocm_size)) != TC_OK) {
			write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
			return result;
		}
		if ((result = tc_error_map(rend_init(ocm, ocm_size), "rend_init")) != TC_OK) {
			free_ocm(ocm);
			write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
			return result;
		}
		free_ocm(ocm);
	}
	service_count++;
	render_p->iv_valid = TC_FALSE;

	memset(service_id, 0, sizeof(service_id));
	if (get_service_id((char *)ur_data, ur_size, (char *)service_id) != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_RIGHT_CORRUPT, __LINE__);
		return TC_ERR_RIGHT_CORRUPT;
	}
	if ((result = tc_error_map(drm_init(service_id, &render_p->drm_context), "drm_init")) != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}

	memcpy(render_p->session.domain_id, "RENDERER", sizeof(render_p->session.domain_id));
	render_p->ftable.flag = RENDER_FTABLE_FLAGS;
	memcpy(render_p->ftable.sp_id, service_id, sizeof(render_p->ftable.sp_id));
	render_p->ftable.uright_p = ur_data;
	render_p->ftable.mqt_sec_info_p = (u_char *)secinfo;
	render_p->ftable.uright_size = ur_size;
	render_p->ftable.mqt_sec_info_size = secinfo_size;
	if ((result = tc_init_drm_table_wrap(&render_p->ftable, &handle, 0)) != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}

	secinfo_buf_size = sizeof(secinfo_buf);
	if ((result = tc_convert_secinfo(render_p->ftable.mqt_sec_info_p, render_p->ftable.mqt_sec_info_size,
	         secinfo_buf, &secinfo_buf_size, render_p->ftable.uright_p, render_p->ftable.uright_size))
	    != TC_OK) {
		render_p->ftable.flag = 0;
		fin_drm_table(handle, &render_p->ftable);
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	render_p->ftable.mqt_sec_info_p = secinfo_buf;
	render_p->ftable.mqt_sec_info_size = secinfo_buf_size;
	if ((result = tc_error_map(render_p->drm_context.get_encck(0, &render_p->ftable, &render_p->session),
	         "get_encck"))
	    != TC_OK) {
		render_p->ftable.flag = 0;
		fin_drm_table(handle, &render_p->ftable);
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}

	render_p->ftable.mqt_sec_info_p = (u_char *)secinfo;
	render_p->ftable.mqt_sec_info_size = secinfo_size;
	if ((result =
	            tc_error_map(render_p->drm_context.complete(0, &render_p->ftable, &render_p->session), "complete"))
	    != TC_OK) {
		render_p->ftable.flag = 0;
		fin_drm_table(handle, &render_p->ftable);
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}

	if (fin_drm_table(handle, &render_p->ftable) != 0) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_SYSTEM_DATA, __LINE__);
		return TC_ERR_SYSTEM_DATA;
	}
	return TC_OK;
}

tc_result_t render_fringe_convblk(u_char *out, unsigned int *out_size_p, u_char *in, unsigned int in_size, u_char *iv,
    tc_render_context_t *render_p)
{
	tc_result_t result;

	if ((result = tc_error_map(rend_fringe_conv_blk(out, out_size_p, in, in_size, iv, &render_p->session),
	         "rend_fringe_conv_blk"))
	    != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	return TC_OK;
}

tc_result_t render_fringe_fin(tc_render_context_t *render_p)
{
	tc_result_t result;

	if (--service_count == 0) {
		if ((result = tc_error_map(rend_fin(), "rend_fin")) != TC_OK) {
			write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
			return result;
		}
	}
	if ((result = tc_error_map(drm_fin(&render_p->drm_context), "drm_fin")) != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	return TC_OK;
}

tc_result_t render_service_convblk(u_char *out, unsigned int *out_size_p, u_char *in, unsigned int in_size,
    tc_render_context_t *render_p)
{
	tc_result_t result;

	if ((result = tc_error_map(rend_mqt2pcm_conv_blk(out, out_size_p, in, in_size, render_p->decoder, render_p->iv,
	                               &render_p->iv_valid, &render_p->session),
	         "rend_mqt2pcm_conv_blk"))
	    != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	return TC_OK;
}
