/*
 * The DRM of the ripping service (SP ID 0, the default of drm_init()): the first initialization of the usage status
 * of a ripped track and its content key for the ripper; the rest is the common DRM of drm.c.
 */
#include <setjmp.h>
#include <string.h>
#include <time.h>

#include "modules/player/sal/libspp3/spp_sup.h"
#include "modules/player/tcore/tsalwrap.h"
#include "modules/player/tsalwrap/tsalwrap_common.h"
#include "modules/player/tcore/tsalwrap_drm.h"

/* The files of the DRM file table each program needs. */
#define RIP_FIRST_INIT_FLAGS \
	(DRM_FTABLE_USTAT | DRM_FTABLE_SMD | DRM_FTABLE_ICV | DRM_FTABLE_DNK | DRM_FTABLE_CERT_ECDSA | DRM_FTABLE_EKB)
#define RIP_ENCCK_FLAGS (DRM_FTABLE_URIGHT | RIP_FIRST_INIT_FLAGS)

/* Creates the usage status, SMD and ICV of a ripped track in ftable. */
tsalwrap_ret_code_t drm_rip_first_init(drm_file_table_t *ftable)
{
	u_char buf[96];
	ret_asn_t retv[3];
	int size;
	u_char *p;
	u_char *res;
	tsalwrap_ret_code_t ret;
	int err;

	if ((ftable->flag & RIP_FIRST_INIT_FLAGS) != RIP_FIRST_INIT_FLAGS) {
		return TC_ERR_PARAM_FLAG;
	}
	if ((ret = drm_dnk_check(ftable)) != TC_SUCCESS) {
		return ret;
	}
	p = pack_integer(time(NULL), buf);
	p = pack_pointer(((ftable->flag & DRM_FTABLE_SEED_NEW_ICV) != 0) & (ftable->seed_new_icv_size != 0)
	        ? ftable->seed_new_icv_p
	        : NULL,
	    (ftable->flag & DRM_FTABLE_SEED_NEW_ICV) ? ftable->seed_new_icv_size : 0, p);
	p = pack_pointer(ftable->cert_ecdsa_p, ftable->cert_ecdsa_size, p);
	p = pack_pointer(ftable->ekb_p, ftable->ekb_size, p);
	p = pack_pointer(ftable->smd_size ? ftable->smd_p : NULL, ftable->smd_size, p);
	p = pack_pointer(ftable->icv_size ? ftable->icv_p : NULL, ftable->icv_size, p);
	p = pack_pointer(((ftable->flag & DRM_FTABLE_SEED_ICV) != 0) & (ftable->seed_icv_size != 0) ? ftable->seed_icv_p
	                                                                                            : NULL,
	    (ftable->flag & DRM_FTABLE_SEED_ICV) ? ftable->seed_icv_size : 0, p);
	p = pack_pointer("PS2-RIP!", 8, p);
	p = pack_integer(dnk_procnum, p);
	p = pack_integer(2, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_drm_ptr, ocm_drm_size, buf, p - buf, &size);
	ret = read_ret_asn_ex(res, retv, 3, &salerrno);
	if (ret != TC_SUCCESS) {
		return ret;
	}
	memcpy(ftable->ustat_p, retv[0].data, retv[0].len);
	memcpy(ftable->smd_p, retv[1].data, retv[1].len);
	memcpy(ftable->icv_p, retv[2].data, retv[2].len);
	ftable->ustat_size = retv[0].len;
	ftable->smd_size = retv[1].len;
	ftable->icv_size = retv[2].len;
	return TC_SUCCESS;
}

/* Gets the content key of the track for the ripper into session, with the EKB and the certificate of ftable. */
tsalwrap_ret_code_t drm_rip_get_encck_for_ripper(drm_file_table_t *ftable, drm_session_t *session)
{
	u_char buf[96];
	ret_asn_t retv[5];
	int size;
	u_char *p;
	u_char *res;
	tsalwrap_ret_code_t ret;
	int err;

	memcpy(session->domain_id, "\x01\x0f\x57\x00\x00\x00\x78\x33", 8);
	if ((ftable->flag & RIP_ENCCK_FLAGS) != RIP_ENCCK_FLAGS) {
		return TC_ERR_PARAM_FLAG;
	}
	p = pack_pointer(ftable->uright_p, ftable->uright_size, buf);
	p = pack_pointer(ftable->cert_ecdsa_p, ftable->cert_ecdsa_size, p);
	p = pack_pointer(ftable->ekb_p, ftable->ekb_size, p);
	p = pack_pointer(ftable->ustat_p, ftable->ustat_size, p);
	p = pack_pointer(ftable->smd_p, ftable->smd_size, p);
	p = pack_pointer(ftable->icv_p, ftable->icv_size, p);
	p = pack_pointer(((ftable->flag & DRM_FTABLE_SEED_ICV) != 0) & (ftable->seed_icv_size != 0) ? ftable->seed_icv_p
	                                                                                            : NULL,
	    (ftable->flag & DRM_FTABLE_SEED_ICV) ? ftable->seed_icv_size : 0, p);
	p = pack_pointer(session->domain_id, 8, p);
	p = pack_integer(dnk_procnum, p);
	p = pack_integer(7, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_drm_ptr, ocm_drm_size, buf, p - buf, &size);
	ret = read_ret_asn_ex(res, retv, 5, &salerrno);
	if (ret != TC_SUCCESS) {
		if (salerrno == TUSAGE_MISMATCH_COND && err4cc_data != NULL && err4cc_size == 0) {
			memcpy(err4cc_data, retv[0].data, retv[0].len);
			err4cc_size = retv[0].len;
		}
		return ret;
	}
	memcpy(session->enc_data, retv[0].data, retv[0].len);
	memcpy(session->seed_domain, retv[3].data, retv[3].len);
	memcpy(session->seed_sp, retv[4].data, retv[4].len);
	memcpy(ftable->ekb_p, retv[1].data, retv[1].len);
	memcpy(ftable->cert_ecdsa_p, retv[2].data, retv[2].len);
	session->enc_size = retv[0].len;
	ftable->ekb_size = retv[1].len;
	ftable->cert_ecdsa_size = retv[2].len;
	return TC_SUCCESS;
}

/* Gets the content key of the track for the domain domain_id (0 renderer, 1 ripper, 2 to 5 the LCMs) into
 * session. */
tsalwrap_ret_code_t drm_rip_get_encck(int domain_id, drm_file_table_t *ftable, drm_session_t *session)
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
	case 1:
		return drm_rip_get_encck_for_ripper(ftable, session);
	case 2:
	case 3:
	case 4:
	case 5:
		return drm_get_encck_for_lcm(domain_id, ftable, session);
	default:
		return TC_ERR_UNSUPPORTED;
	}
}

/* Completes the use of the content key of session by the domain domain_id. */
tsalwrap_ret_code_t drm_rip_complete(int domain_id, drm_file_table_t *ftable, drm_session_t *session)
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
	case 1:
		return drm_complete_common(ftable, session, 8);
	case 2:
	case 3:
	case 4:
	case 5:
		return drm_complete_for_lcm(domain_id, ftable, session);
	default:
		return TC_ERR_UNSUPPORTED;
	}
}

tsalwrap_ret_code_t drm_rip_get_ustat(u_char *uid, u_char *buf, int *size_p, drm_file_table_t *ftable)
{
	return drm_get_ustat(uid, buf, size_p, ftable);
}

tsalwrap_ret_code_t drm_rip_cleanup_ustat(drm_file_table_t *ftable)
{
	return drm_cleanup_ustat(ftable);
}

tsalwrap_ret_code_t drm_rip_icv_verify_test(u_char *contentid, u_char *data, int size, drm_file_table_t *ftable)
{
	return drm_icv_verify_test(contentid, data, size, ftable);
}

/* Fills drm_context with the functions of the ripping DRM. */
tsalwrap_ret_code_t drm_rip_init(drm_context_t *drm_context)
{
	if (drm_context != NULL) {
		drm_context->get_encck = drm_rip_get_encck;
		drm_context->complete = drm_rip_complete;
		drm_context->get_ustat = drm_rip_get_ustat;
		drm_context->cleanup_ustat = drm_rip_cleanup_ustat;
		drm_context->icv_verify_test = drm_rip_icv_verify_test;
		drm_context->first_init = drm_rip_first_init;
	}
	return TC_SUCCESS;
}

tsalwrap_ret_code_t drm_rip_fin(drm_context_t *drm_context)
{
	return TC_SUCCESS;
}
