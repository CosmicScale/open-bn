/*
 * The DRM SAL: content keys for the renderer and the LCMs, completion of their usage, the usage status and the ICV
 * test, run through the DRM programs the OCM loaded. drm_init() picks the DRM of a service by its SP ID.
 */
#include <setjmp.h>
#include <string.h>

#include "modules/player/sal/libspp3/spp_sup.h"
#include "modules/player/tcore/tsalwrap.h"
#include "modules/player/tsalwrap/tsalwrap_common.h"
#include "modules/player/tcore/tsalwrap_drm.h"

/* The files of the DRM file table each program needs. */
#define DRM_ENCCK_FLAGS \
	(DRM_FTABLE_URIGHT | DRM_FTABLE_MQT_SEC_INFO | DRM_FTABLE_USTAT | DRM_FTABLE_SMD | DRM_FTABLE_ICV | DRM_FTABLE_DNK)
#define DRM_COMPLETE_FLAGS (DRM_FTABLE_USTAT | DRM_FTABLE_SMD | DRM_FTABLE_ICV | DRM_FTABLE_DNK)
#define DRM_USTAT_FLAGS (DRM_FTABLE_URIGHT | DRM_FTABLE_USTAT | DRM_FTABLE_SMD | DRM_FTABLE_ICV | DRM_FTABLE_DNK)

/* The DRM of the services whose SP ID starts with sp_id[0]; the last one is the default. */
struct drm_entry {
	/* 0x00 */ u_char sp_id[4];
	/* 0x04 */ tsalwrap_ret_code_t (*init)(drm_context_t *drm_context);
	/* 0x08 */ tsalwrap_ret_code_t (*fin)(drm_context_t *drm_context);
} /* size = 0xC */;

static struct drm_entry drm_table[] = {
	{ { 0x7F }, drm_labelgate_init, drm_labelgate_fin },
	{ { 0x20 }, drm_labelgate_init, drm_labelgate_fin },
	{ { 0x00 }, drm_rip_init, drm_rip_fin },
};

#define DRM_TABLE_SIZE (sizeof(drm_table) / sizeof(drm_table[0]))

u_char *ocm_drm_ptr = NULL;
size_t ocm_drm_size = 0;

/* Closes the DRM of the service of drm_context. */
tsalwrap_ret_code_t drm_fin(drm_context_t *drm_context)
{
	int i;

	for (i = 0; i < DRM_TABLE_SIZE; i++) {
		if (strncmp((char *)drm_table[i].sp_id, (char *)drm_context->sp_id, 1) == 0) {
			return drm_table[i].fin(drm_context);
		}
	}
	return drm_table[DRM_TABLE_SIZE - 1].fin(drm_context);
}

/* Gets the content key of the track for the renderer into session, encrypted for the renderer domain. */
tsalwrap_ret_code_t drm_get_encck_for_renderer(drm_file_table_t *ftable, drm_session_t *session)
{
	u_char buf[96];
	ret_asn_t retv[3];
	int size;
	u_char *p;
	u_char *res;
	tsalwrap_ret_code_t ret;
	int err;

	memcpy(session->domain_id, "RENDERER", 8);
	if ((ftable->flag & DRM_ENCCK_FLAGS) != DRM_ENCCK_FLAGS) {
		return TC_ERR_PARAM_FLAG;
	}
	p = pack_pointer(ftable->mqt_sec_info_p, ftable->mqt_sec_info_size, buf);
	p = pack_pointer(ftable->uright_p, ftable->uright_size, p);
	p = pack_pointer(ftable->ustat_p, ftable->ustat_size, p);
	p = pack_pointer(ftable->smd_p, ftable->smd_size, p);
	p = pack_pointer(ftable->icv_p, ftable->icv_size, p);
	p = pack_pointer(((ftable->flag & DRM_FTABLE_SEED_ICV) != 0) & (ftable->seed_icv_size != 0) ? ftable->seed_icv_p
	                                                                                            : NULL,
	    (ftable->flag & DRM_FTABLE_SEED_ICV) ? ftable->seed_icv_size : 0, p);
	p = pack_pointer(session->domain_id, 8, p);
	p = pack_integer(dnk_procnum, p);
	p = pack_integer(5, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_drm_ptr, ocm_drm_size, buf, p - buf, &size);
	ret = read_ret_asn_ex(res, retv, 3, &salerrno);
	if (ret != TC_SUCCESS) {
		if (salerrno == TUSAGE_MISMATCH_COND && err4cc_data != NULL && err4cc_size == 0) {
			memcpy(err4cc_data, retv[0].data, retv[0].len);
			err4cc_size = retv[0].len;
		}
		return ret;
	}
	memcpy(session->enc_data, retv[0].data, retv[0].len);
	memcpy(session->seed_sp, retv[1].data, retv[1].len);
	memcpy(session->seed_domain, retv[2].data, retv[2].len);
	session->enc_size = retv[0].len;
	return TC_SUCCESS;
}

/* Gets the content key of the track for the LCM type into session, from the content key for the renderer. */
tsalwrap_ret_code_t drm_get_encck_for_lcm(int type, drm_file_table_t *ftable, drm_session_t *session)
{
	u_char buf[128];
	ret_asn_t retv[1];
	int size;
	u_char *p;
	u_char *res;
	tsalwrap_ret_code_t ret;
	int err;
	int func;

	if ((ftable->flag & DRM_ENCCK_FLAGS) != DRM_ENCCK_FLAGS) {
		return TC_ERR_PARAM_FLAG;
	}
	switch (type) {
	case 5:
		func = 21;
		break;
	case 4:
		func = 20;
		break;
	case 3:
		func = 19;
		break;
	case 2:
		func = 18;
		break;
	default:
		return TC_ERR_UNSUPPORTED;
	}
	p = pack_pointer(ftable->uright_p, ftable->uright_size, buf);
	p = pack_pointer(ftable->mqt_sec_info_p, ftable->mqt_sec_info_size, p);
	p = pack_pointer(session->enc_data, session->enc_size, p);
	p = pack_pointer(ftable->ustat_p, ftable->ustat_size, p);
	p = pack_pointer(ftable->smd_p, ftable->smd_size, p);
	p = pack_pointer(ftable->icv_p, ftable->icv_size, p);
	p = pack_pointer(((ftable->flag & DRM_FTABLE_SEED_ICV) != 0) & (ftable->seed_icv_size != 0) ? ftable->seed_icv_p
	                                                                                            : NULL,
	    (ftable->flag & DRM_FTABLE_SEED_ICV) ? ftable->seed_icv_size : 0, p);
	p = pack_pointer(session->domain_id, 8, p);
	p = pack_pointer(session->seed_domain, 8, p);
	p = pack_pointer(session->seed_sp, 8, p);
	p = pack_integer(dnk_procnum, p);
	p = pack_integer(func, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_drm_ptr, ocm_drm_size, buf, p - buf, &size);
	ret = read_ret_asn_ex(res, retv, 1, &salerrno);
	if (ret != TC_SUCCESS) {
		if (salerrno == TUSAGE_MISMATCH_COND && err4cc_data != NULL && err4cc_size == 0) {
			memcpy(err4cc_data, retv[0].data, retv[0].len);
			err4cc_size = retv[0].len;
		}
		return ret;
	}
	memcpy(session->enc_data, retv[0].data, retv[0].len);
	session->enc_size = retv[0].len;
	return TC_SUCCESS;
}

/* Completes the use of the content key of session with the program func: updates the usage status, the SMD, the
 * ICV and the content key. */
tsalwrap_ret_code_t drm_complete_common(drm_file_table_t *ftable, drm_session_t *session, int func)
{
	u_char buf[112];
	ret_asn_t retv[4];
	int size;
	u_char *p;
	u_char *res;
	tsalwrap_ret_code_t ret;
	int err;

	if ((ftable->flag & DRM_COMPLETE_FLAGS) != DRM_COMPLETE_FLAGS) {
		return TC_ERR_PARAM_FLAG;
	}
	p = pack_pointer(session->enc_data, session->enc_size, buf);
	p = pack_pointer(((ftable->flag & DRM_FTABLE_SEED_NEW_ICV) != 0) & (ftable->seed_new_icv_size != 0)
	        ? ftable->seed_new_icv_p
	        : NULL,
	    (ftable->flag & DRM_FTABLE_SEED_NEW_ICV) ? ftable->seed_new_icv_size : 0, p);
	p = pack_pointer(ftable->ustat_p, ftable->ustat_size, p);
	p = pack_pointer(ftable->smd_p, ftable->smd_size, p);
	p = pack_pointer(ftable->icv_p, ftable->icv_size, p);
	p = pack_pointer(((ftable->flag & DRM_FTABLE_SEED_ICV) != 0) & (ftable->seed_icv_size != 0) ? ftable->seed_icv_p
	                                                                                            : NULL,
	    (ftable->flag & DRM_FTABLE_SEED_ICV) ? ftable->seed_icv_size : 0, p);
	p = pack_pointer(session->domain_id, 8, p);
	p = pack_pointer(session->seed_domain, 8, p);
	p = pack_pointer(session->seed_sp, 8, p);
	p = pack_integer(dnk_procnum, p);
	p = pack_integer(func, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_drm_ptr, ocm_drm_size, buf, p - buf, &size);
	ret = read_ret_asn_ex(res, retv, 4, &salerrno);
	if (ret != TC_SUCCESS) {
		if (salerrno == TUSAGE_MISMATCH_COND && err4cc_data != NULL && err4cc_size == 0) {
			memcpy(err4cc_data, retv[0].data, retv[0].len);
			err4cc_size = retv[0].len;
		}
		return ret;
	}
	memcpy(ftable->ustat_p, retv[0].data, retv[0].len);
	memcpy(ftable->smd_p, retv[1].data, retv[1].len);
	memcpy(ftable->icv_p, retv[2].data, retv[2].len);
	memcpy(session->enc_data, retv[3].data, retv[3].len);
	ftable->ustat_size = retv[0].len;
	ftable->smd_size = retv[1].len;
	ftable->icv_size = retv[2].len;
	session->enc_size = retv[3].len;
	return TC_SUCCESS;
}

/* Completes the use of the content key of session by the LCM type. */
tsalwrap_ret_code_t drm_complete_for_lcm(int type, drm_file_table_t *ftable, drm_session_t *session)
{
	u_char buf[112];
	ret_asn_t retv[3];
	ret_asn_t seq[3];
	int size;
	u_char *p;
	u_char *res;
	tsalwrap_ret_code_t ret;
	int err;
	int func;

	if ((ftable->flag & DRM_COMPLETE_FLAGS) != DRM_COMPLETE_FLAGS) {
		return TC_ERR_PARAM_FLAG;
	}
	switch (type) {
	case 2:
		func = 22;
		break;
	case 4:
		func = 23;
		break;
	case 3:
	case 5:
		func = 24;
		break;
	default:
		tsal_message("Invalid type(%d) in drm_complete_for_lcm.\n", type);
		return TC_ERR_UNSUPPORTED;
	}
	p = pack_pointer(session->enc_data, session->enc_size, buf);
	p = pack_pointer(((ftable->flag & DRM_FTABLE_SEED_NEW_ICV) != 0) & (ftable->seed_new_icv_size != 0)
	        ? ftable->seed_new_icv_p
	        : NULL,
	    (ftable->flag & DRM_FTABLE_SEED_NEW_ICV) ? ftable->seed_new_icv_size : 0, p);
	p = pack_pointer(ftable->ustat_p, ftable->ustat_size, p);
	p = pack_pointer(ftable->smd_p, ftable->smd_size, p);
	p = pack_pointer(ftable->icv_p, ftable->icv_size, p);
	p = pack_pointer(((ftable->flag & DRM_FTABLE_SEED_ICV) != 0) & (ftable->seed_icv_size != 0) ? ftable->seed_icv_p
	                                                                                            : NULL,
	    (ftable->flag & DRM_FTABLE_SEED_ICV) ? ftable->seed_icv_size : 0, p);
	p = pack_pointer(session->domain_id, 8, p);
	p = pack_pointer(session->seed_domain, 8, p);
	p = pack_pointer(session->seed_sp, 8, p);
	p = pack_integer(dnk_procnum, p);
	p = pack_integer(func, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_drm_ptr, ocm_drm_size, buf, p - buf, &size);
	ret = read_ret_asn_ex(res, retv, 2, &salerrno);
	if (ret != TC_SUCCESS) {
		memset(session->enc_data, 0xCC, session->enc_size);
		if (salerrno == TUSAGE_MISMATCH_COND && err4cc_data != NULL && err4cc_size == 0) {
			memcpy(err4cc_data, retv[0].data, retv[0].len);
			err4cc_size = retv[0].len;
		}
		return ret;
	}
	memcpy(session->enc_data, retv[1].data, retv[1].len);
	session->enc_size = retv[1].len;
	read_asn_sequence(retv[0].data, seq, 3);
	memcpy(ftable->ustat_p, seq[0].data, seq[0].len);
	memcpy(ftable->smd_p, seq[1].data, seq[1].len);
	memcpy(ftable->icv_p, seq[2].data, seq[2].len);
	ftable->ustat_size = seq[0].len;
	ftable->smd_size = seq[1].len;
	ftable->icv_size = seq[2].len;
	return TC_SUCCESS;
}

/* Gets the usage status of the track into buf, its size into *size_p. */
tsalwrap_ret_code_t drm_get_ustat_by_uid(u_char *buf, int *size_p, drm_file_table_t *ftable)
{
	u_char pbuf[80];
	ret_asn_t retv[1];
	int size;
	u_char *p;
	u_char *res;
	tsalwrap_ret_code_t ret;
	int err;

	if ((ftable->flag & DRM_USTAT_FLAGS) != DRM_USTAT_FLAGS) {
		return TC_ERR_PARAM_FLAG;
	}
	p = pack_pointer(ftable->uright_p, ftable->uright_size, pbuf);
	p = pack_pointer(ftable->ustat_p, ftable->ustat_size, p);
	p = pack_pointer(ftable->smd_p, ftable->smd_size, p);
	p = pack_pointer(ftable->icv_p, ftable->icv_size, p);
	p = pack_pointer(((ftable->flag & DRM_FTABLE_SEED_ICV) != 0) & (ftable->seed_icv_size != 0) ? ftable->seed_icv_p
	                                                                                            : NULL,
	    (ftable->flag & DRM_FTABLE_SEED_ICV) ? ftable->seed_icv_size : 0, p);
	p = pack_integer(dnk_procnum, p);
	p = pack_integer(3, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_drm_ptr, ocm_drm_size, pbuf, p - pbuf, &size);
	ret = read_ret_asn_ex(res, retv, 1, &salerrno);
	if (ret != TC_SUCCESS) {
		return ret;
	}
	memcpy(buf, retv[0].data, retv[0].len);
	*size_p = retv[0].len;
	return TC_SUCCESS;
}

/* Removes the stale records from the usage status of ftable. */
tsalwrap_ret_code_t drm_cleanup_ustat(drm_file_table_t *ftable)
{
	u_char buf[64];
	ret_asn_t retv[1];
	int size;
	u_char *p;
	u_char *res;
	tsalwrap_ret_code_t ret;
	int err;

	if ((ftable->flag & DRM_COMPLETE_FLAGS) != DRM_COMPLETE_FLAGS) {
		return TC_ERR_PARAM_FLAG;
	}
	if ((ret = drm_dnk_check(ftable)) != TC_SUCCESS) {
		return ret;
	}
	p = pack_pointer(ftable->ustat_p, ftable->ustat_size, buf);
	p = pack_pointer(ftable->smd_p, ftable->smd_size, p);
	p = pack_pointer(ftable->icv_p, ftable->icv_size, p);
	p = pack_pointer(((ftable->flag & DRM_FTABLE_SEED_ICV) != 0) & (ftable->seed_icv_size != 0) ? ftable->seed_icv_p
	                                                                                            : NULL,
	    (ftable->flag & DRM_FTABLE_SEED_ICV) ? ftable->seed_icv_size : 0, p);
	p = pack_integer(dnk_procnum, p);
	p = pack_integer(4, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_drm_ptr, ocm_drm_size, buf, p - buf, &size);
	ret = read_ret_asn_ex(res, retv, 1, &salerrno);
	if (ret != TC_SUCCESS) {
		return ret;
	}
	memcpy(ftable->ustat_p, retv[0].data, retv[0].len);
	ftable->ustat_size = retv[0].len;
	return TC_SUCCESS;
}

/* Verifies the ICV of ftable against data, of the content contentid. */
tsalwrap_ret_code_t drm_icv_verify_test(u_char *contentid, u_char *data, int size, drm_file_table_t *ftable)
{
	u_char buf[80];
	int res_size;
	u_char *p;
	u_char *res;
	tsalwrap_ret_code_t ret;
	int err;
	int status;

	if ((ftable->flag & DRM_COMPLETE_FLAGS) != DRM_COMPLETE_FLAGS) {
		return TC_ERR_PARAM_FLAG;
	}
	if ((ret = drm_dnk_check(ftable)) != TC_SUCCESS) {
		return ret;
	}
	p = pack_pointer(size ? data : NULL, size, buf);
	p = pack_pointer(contentid, contentid ? 8 : 0, p);
	p = pack_pointer(ftable->ustat_p, ftable->ustat_size, p);
	p = pack_pointer(ftable->smd_p, ftable->smd_size, p);
	p = pack_pointer(ftable->icv_p, ftable->icv_size, p);
	p = pack_pointer(((ftable->flag & DRM_FTABLE_SEED_ICV) != 0) & (ftable->seed_icv_size != 0) ? ftable->seed_icv_p
	                                                                                            : NULL,
	    (ftable->flag & DRM_FTABLE_SEED_ICV) ? ftable->seed_icv_size : 0, p);
	p = pack_integer(dnk_procnum, p);
	p = pack_integer(9, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_drm_ptr, ocm_drm_size, buf, p - buf, &res_size);
	status = sal_decode_int(res, res_size);
	if (status != 1) {
		salerrno = status;
		return TC_ERR_SAL;
	}
	return TC_SUCCESS;
}

/* Keeps the OCM of the DRM programs. */
tsalwrap_ret_code_t drm_base_init(u_char *ocm, size_t ocm_size)
{
	ocm_drm_ptr = ocm;
	ocm_drm_size = ocm_size;
	return TC_SUCCESS;
}

tsalwrap_ret_code_t drm_base_fin(void)
{
	return TC_SUCCESS;
}

/* Opens in drm_context the DRM of the service sp_id. */
tsalwrap_ret_code_t drm_init(u_char *sp_id, drm_context_t *drm_context)
{
	int i;

	if (sp_id == NULL) {
		return TC_SUCCESS;
	}
	memcpy(drm_context->sp_id, sp_id, 4);
	for (i = 0; i < DRM_TABLE_SIZE; i++) {
		if (memcmp(drm_table[i].sp_id, sp_id, 1) == 0) {
			return drm_table[i].init(drm_context);
		}
	}
	return drm_table[DRM_TABLE_SIZE - 1].init(drm_context);
}

/* Completes the use of the content key of session by the renderer. */
tsalwrap_ret_code_t drm_complete_for_renderer(drm_file_table_t *ftable, drm_session_t *session)
{
	return drm_complete_common(ftable, session, 6);
}

/* Gets the usage status of the track into buf, its size into *size_p; only uid NULL, the track of ftable, is
 * supported. */
tsalwrap_ret_code_t drm_get_ustat(u_char *uid, u_char *buf, int *size_p, drm_file_table_t *ftable)
{
	tsalwrap_ret_code_t ret;

	if (!(ftable->flag & DRM_FTABLE_DNK)) {
		return TC_ERR_PARAM_FLAG;
	}
	if ((ret = drm_dnk_check(ftable)) != TC_SUCCESS) {
		return ret;
	}
	if (uid == NULL) {
		return drm_get_ustat_by_uid(buf, size_p, ftable);
	}
	return TC_NG;
}
