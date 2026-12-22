/*
 * The DRM of the label gate services (SP IDs starting with 0x7F or 0x20): the common DRM of drm.c, without the
 * ripper domain and without a first initialization.
 */
#include <string.h>

#include "modules/player/tcore/tsalwrap.h"
#include "modules/player/tcore/tsalwrap_drm.h"

static tsalwrap_ret_code_t drm_labelgate_test_init(drm_file_table_t *ftable);

/* Gets the content key of the track for the domain domain_id (0 renderer, 2 to 5 the LCMs) into session. */
tsalwrap_ret_code_t drm_labelgate_get_encck(int domain_id, drm_file_table_t *ftable, drm_session_t *session)
{
	tsalwrap_ret_code_t ret;

	if (!(ftable->flag & DRM_FTABLE_DNK)) {
		return TC_ERR_PARAM_FLAG;
	}
	if ((ret = drm_dnk_check(ftable)) != TC_SUCCESS) {
		return ret;
	}
	memcpy(session->sp_id, ftable->sp_id, 3);
	switch (domain_id) {
	case 0:
		return drm_get_encck_for_renderer(ftable, session);
	case 2:
	case 3:
	case 4:
	case 5:
		return drm_get_encck_for_lcm(domain_id, ftable, session);
	case 1:
	default:
		return TC_ERR_UNSUPPORTED;
	}
}

/* Completes the use of the content key of session by the domain domain_id. */
tsalwrap_ret_code_t drm_labelgate_complete(int domain_id, drm_file_table_t *ftable, drm_session_t *session)
{
	tsalwrap_ret_code_t ret;

	if (!(ftable->flag & DRM_FTABLE_DNK)) {
		return TC_ERR_PARAM_FLAG;
	}
	if ((ret = drm_dnk_check(ftable)) != TC_SUCCESS) {
		return ret;
	}
	switch (domain_id) {
	case 0:
		return drm_complete_for_renderer(ftable, session);
	case 2:
	case 3:
	case 4:
	case 5:
		return drm_complete_for_lcm(domain_id, ftable, session);
	case 1:
	default:
		return TC_ERR_UNSUPPORTED;
	}
}

tsalwrap_ret_code_t drm_labelgate_get_ustat(u_char *uid, u_char *buf, int *size_p, drm_file_table_t *ftable)
{
	return drm_get_ustat(uid, buf, size_p, ftable);
}

tsalwrap_ret_code_t drm_labelgate_cleanup_ustat(drm_file_table_t *ftable)
{
	return drm_cleanup_ustat(ftable);
}

tsalwrap_ret_code_t drm_labelgate_icv_verify_test(u_char *contentid, u_char *data, int size, drm_file_table_t *ftable)
{
	return drm_icv_verify_test(contentid, data, size, ftable);
}

/* Fills drm_context with the functions of the label gate DRM. */
tsalwrap_ret_code_t drm_labelgate_init(drm_context_t *drm_context)
{
	if (drm_context != NULL) {
		drm_context->get_encck = drm_labelgate_get_encck;
		drm_context->complete = drm_labelgate_complete;
		drm_context->get_ustat = drm_labelgate_get_ustat;
		drm_context->cleanup_ustat = drm_labelgate_cleanup_ustat;
		drm_context->icv_verify_test = drm_labelgate_icv_verify_test;
		drm_context->first_init = drm_labelgate_test_init;
	}
	return TC_SUCCESS;
}

tsalwrap_ret_code_t drm_labelgate_fin(drm_context_t *drm_context)
{
	return TC_SUCCESS;
}

/* The tracks of a label gate service are not created here. */
static tsalwrap_ret_code_t drm_labelgate_test_init(drm_file_table_t *ftable)
{
	return TC_NG;
}
