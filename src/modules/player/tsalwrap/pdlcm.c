/*
 * The LCM SAL: check-out and check-in of tracks to the portable devices (VMC, NetMD, MagicGate memory stick), the
 * conversion of their data and the EKB capability table, run through the LCM programs the OCM loaded.
 * The callers find these functions in pdlcm.h, which this file does not include: its types are in pdlcm_types.h.
 */
#include <setjmp.h>
#include <string.h>

#include "modules/player/sal/libspp3/spp_sup.h"
#include "modules/player/tcore/tsalwrap.h"
#include "modules/player/tsalwrap/tsalwrap_common.h"
#include "modules/player/tcore/pdlcm_types.h"

/* The OCM of the LCM programs. */
u_char *ocm_lcm_ptr = NULL;
size_t ocm_lcm_size = 0;

/*
 * The first error code of each group of LCM programs: salerrno is the base plus the status of the program. The bases
 * of the MagicGate memory stick programs, 130 to 150, are in enum tc_sal_error_code.
 */
#define NETMD_CO_ERR_BASE 110
#define NETMD_CI_ERR_BASE 120
#define MGRMS_PLAY_ERR_BASE 160

tsalwrap_ret_code_t lcm_mgr_get_kek_encrypted_content_key(drm_session_t *session, u_char *ekb, int ekb_size,
    u_char *key);

/* Keeps the OCM of the LCM programs. */
tsalwrap_ret_code_t lcm_init(u_char *ocm, size_t ocm_size)
{
	ocm_lcm_ptr = ocm;
	ocm_lcm_size = ocm_size;
	return TC_SUCCESS;
}

/* Nothing to release: the OCM belongs to the caller. */
tsalwrap_ret_code_t lcm_fin(void)
{
	return TC_SUCCESS;
}

/* Generates into cid the content ID of the track of drm_data, whose content list is updated; size is not used. */
tsalwrap_ret_code_t lcm_vmc_generate_cid(DRMDataForLCM *drm_data, u_char *cid, int size)
{
	u_char buf[64];
	ret_asn_t retv[4];
	int res_size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(drm_data->enccont, drm_data->enccont_size, buf);
	p = pack_pointer(drm_data->drm_session.seed_domain, 8, p);
	p = pack_pointer(drm_data->drm_session.seed_sp, 8, p);
	p = pack_pointer(drm_data->drm_session.enc_data, drm_data->drm_session.enc_size, p);
	p = pack_integer(1, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &res_size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	switch (status) {
	case SALLCM_SUCCESS:
		break;
	default:
		salerrno = status;
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 3);
	memcpy(drm_data->enccont, retv[1].data, retv[1].len);
	drm_data->enccont_size = retv[1].len;
	memcpy(cid, retv[2].data, retv[2].len);
	return TC_SUCCESS;
}

/*
 * Opens the DRM session of drm_data from its content list: domain ID, seeds and session data; the content list is
 * updated.
 */
tsalwrap_ret_code_t lcm_vmc_create_senddata_to_drm(DRMDataForLCM *drm_data)
{
	u_char buf[32];
	ret_asn_t retv[5];
	int size;
	u_char *p;
	u_char *res;
	int err;

	p = pack_pointer(drm_data->enccont, drm_data->enccont_size, buf);
	p = pack_integer(0, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 5);
	memcpy(drm_data->drm_session.domain_id, retv[0].data, retv[0].len);
	memcpy(drm_data->drm_session.seed_domain, retv[1].data, retv[1].len);
	memcpy(drm_data->drm_session.seed_sp, retv[2].data, retv[2].len);
	memcpy(drm_data->drm_session.enc_data, retv[3].data, retv[3].len);
	drm_data->drm_session.enc_size = retv[3].len;
	memcpy(drm_data->enccont, retv[4].data, retv[4].len);
	drm_data->enccont_size = retv[4].len;
	return TC_SUCCESS;
}

/*
 * First step of the authentication of a VMC check-out with the device cont->pd_id_p: the challenge goes to
 * cont->cont and cont->random, the generation of the device to cont->generation.
 */
tsalwrap_ret_code_t lcm_vmc_co_auth_step1(lcm_vmc_co_cont_t *cont, DRMDataForLCM *drm_data)
{
	u_char buf[64];
	ret_asn_t retv[4];
	u_char flag;
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	flag = 0;
	p = pack_pointer(&flag, 1, buf);
	p = pack_pointer(cont->pd_id_p, strlen(cont->pd_id_p), p);
	p = pack_pointer(drm_data->drm_session.seed_domain, 8, p);
	p = pack_pointer(drm_data->drm_session.seed_sp, 8, p);
	p = pack_pointer(drm_data->drm_session.enc_data, drm_data->drm_session.enc_size, p);
	p = pack_integer(3, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	switch (status) {
	case SALLCM_SUCCESS:
		break;
	default:
		salerrno = status;
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 4);
	memcpy(cont->cont, retv[1].data, retv[1].len);
	memcpy(cont->random, retv[2].data, retv[2].len);
	cont->generation = read_ret_integer(&retv[3]);
	return TC_SUCCESS;
}

/*
 * Second step: checks the response of the device of MagicGate ID mgid and gets the content ID and the content key
 * for it into cont->cid_ckey.
 */
tsalwrap_ret_code_t lcm_vmc_co_auth_step2(u_char *mgid, lcm_vmc_co_cont_t *cont, DRMDataForLCM *drm_data)
{
	u_char buf[112];
	ret_asn_t retv[2];
	u_char flag;
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	flag = 0;
	p = pack_pointer(drm_data->enccont, drm_data->enccont_size, buf);
	p = pack_pointer(cont->cont, 24, p);
	p = pack_pointer(cont->response, 8, p);
	p = pack_pointer(cont->seed, 16, p);
	p = pack_pointer(mgid, 16, p);
	p = pack_pointer(&flag, 1, p);
	p = pack_pointer(cont->pd_id_p, strlen(cont->pd_id_p), p);
	p = pack_pointer(drm_data->drm_session.seed_domain, 8, p);
	p = pack_pointer(drm_data->drm_session.seed_sp, 8, p);
	p = pack_pointer(drm_data->drm_session.enc_data, drm_data->drm_session.enc_size, p);
	p = pack_integer(4, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	switch (status) {
	case SALLCM_SUCCESS:
		break;
	default:
		salerrno = status;
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 2);
	memcpy(cont->cid_ckey, retv[1].data, retv[1].len);
	return TC_SUCCESS;
}

/* Completes the VMC check-out to the device mgid: the content list and the session data of drm_data are updated. */
tsalwrap_ret_code_t lcm_vmc_co_complete(u_char *mgid, DRMDataForLCM *drm_data)
{
	u_char buf[64];
	ret_asn_t retv[3];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(drm_data->enccont, drm_data->enccont_size, buf);
	p = pack_pointer(mgid, 16, p);
	p = pack_pointer(drm_data->drm_session.enc_data, drm_data->drm_session.enc_size, p);
	p = pack_pointer(drm_data->drm_session.seed_domain, 8, p);
	p = pack_pointer(drm_data->drm_session.seed_sp, 8, p);
	p = pack_integer(5, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	switch (status) {
	case SALLCM_SUCCESS:
		break;
	default:
		salerrno = status;
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 3);
	memcpy(drm_data->enccont, retv[1].data, retv[1].len);
	drm_data->enccont_size = retv[1].len;
	memcpy(drm_data->drm_session.enc_data, retv[2].data, retv[2].len);
	drm_data->drm_session.enc_size = retv[2].len;
	return TC_SUCCESS;
}

/*
 * First step of the authentication of a VMC check-in from the device cont->pd_id_p: the challenge goes to
 * cont->cont and cont->random, the generation of the device to cont->generation.
 */
tsalwrap_ret_code_t lcm_vmc_ci_auth_step1(lcm_vmc_ci_cont_t *cont, DRMDataForLCM *drm_data)
{
	u_char buf[80];
	ret_asn_t retv[5];
	u_char flag;
	int size;
	u_char *p;
	u_char *res;
	int err;

	flag = 0;
	p = pack_pointer(drm_data->enccont, drm_data->enccont_size, buf);
	p = pack_pointer(&flag, 1, p);
	p = pack_pointer(cont->pd_id_p, strlen(cont->pd_id_p), p);
	p = pack_pointer(drm_data->drm_session.seed_domain, 8, p);
	p = pack_pointer(drm_data->drm_session.seed_sp, 8, p);
	p = pack_pointer(drm_data->drm_session.enc_data, drm_data->drm_session.enc_size, p);
	p = pack_integer(6, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	if (*retv[0].data != SALLCM_SUCCESS) {
		salerrno = *retv[0].data;
		return TC_ERR_SAL;
	}
	read_ret_asn(res, retv, 5);
	memcpy(cont->cont, retv[1].data, retv[1].len);
	memcpy(cont->random, retv[2].data, retv[2].len);
	cont->generation = read_ret_integer(&retv[4]);
	return TC_SUCCESS;
}

/* Second step: checks the response of the device cont->vmc_id_p. */
tsalwrap_ret_code_t lcm_vmc_ci_auth_step2(lcm_vmc_ci_cont_t *cont, DRMDataForLCM *drm_data)
{
	u_char buf[80];
	ret_asn_t retv[1];
	u_char flag;
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	flag = 0;
	p = pack_pointer(drm_data->enccont, drm_data->enccont_size, buf);
	p = pack_pointer(cont->cont, 24, p);
	p = pack_pointer(cont->response, 8, p);
	p = pack_pointer(cont->vmc_id_p, 16, p);
	p = pack_pointer(&flag, 1, p);
	p = pack_pointer(cont->pd_id_p, strlen(cont->pd_id_p), p);
	p = pack_integer(7, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	switch (status) {
	case SALLCM_SUCCESS:
		break;
	default:
		salerrno = status;
		return TC_ERR_SAL;
		break;
	}
	return TC_SUCCESS;
}

/* Completes the VMC check-in from the device mgid: the content list and the session data of drm_data are updated. */
tsalwrap_ret_code_t lcm_vmc_ci_complete(u_char *mgid, DRMDataForLCM *drm_data)
{
	u_char buf[64];
	ret_asn_t retv[3];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(drm_data->enccont, drm_data->enccont_size, buf);
	p = pack_pointer(mgid, 16, p);
	p = pack_pointer(drm_data->drm_session.enc_data, drm_data->drm_session.enc_size, p);
	p = pack_pointer(drm_data->drm_session.seed_domain, 8, p);
	p = pack_pointer(drm_data->drm_session.seed_sp, 8, p);
	p = pack_integer(8, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	switch (status) {
	case SALLCM_SUCCESS:
		break;
	default:
		salerrno = status;
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 3);
	memcpy(drm_data->enccont, retv[1].data, retv[1].len);
	drm_data->enccont_size = retv[1].len;
	memcpy(drm_data->drm_session.enc_data, retv[2].data, retv[2].len);
	drm_data->drm_session.enc_size = retv[2].len;
	return TC_SUCCESS;
}

/* Computes into mac the MAC of the content list colist. Not used. */
tsalwrap_ret_code_t lcm_calc_colist_mac(u_char *colist, int colist_size, u_char *mac)
{
	u_char buf[32];
	ret_asn_t retv[1];
	int size;
	u_char *p;
	u_char *res;
	int err;

	p = pack_pointer(colist, colist_size, buf);
	p = pack_integer(13, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	memcpy(mac, retv[0].data, retv[0].len);
	return TC_SUCCESS;
}

/* Replaces the content list of drm_data with the one the LCM keeps. */
tsalwrap_ret_code_t lcm_vmc_get_updated_colist(DRMDataForLCM *drm_data)
{
	u_char buf[32];
	ret_asn_t retv[2];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(drm_data->enccont, drm_data->enccont_size, buf);
	p = pack_integer(2, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	switch (status) {
	case SALLCM_SUCCESS:
		break;
	default:
		salerrno = status;
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 2);
	memcpy(drm_data->enccont, retv[1].data, retv[1].len);
	drm_data->enccont_size = retv[1].len;
	return TC_SUCCESS;
}

/* Gets the IV and the encrypted padding block of the VMC data of the session of drm_data. */
tsalwrap_ret_code_t lcm_vmc_get_null_padding(u_char *iv, u_char *padding, DRMDataForLCM *drm_data)
{
	u_char buf[48];
	ret_asn_t retv[2];
	int size;
	u_char *p;
	u_char *res;
	int err;

	p = pack_pointer(drm_data->drm_session.seed_domain, 8, buf);
	p = pack_pointer(drm_data->drm_session.seed_sp, 8, p);
	p = pack_pointer(drm_data->drm_session.enc_data, drm_data->drm_session.enc_size, p);
	p = pack_integer(10, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 2);
	memcpy(iv, retv[0].data, retv[0].len);
	memcpy(padding, retv[1].data, retv[1].len);
	return TC_SUCCESS;
}

/* Gets the IV of the data for the NetMD walkman (nwwm) of the session of drm_data. */
tsalwrap_ret_code_t lcm_nwwm_get_iv(u_char *iv, DRMDataForLCM *drm_data)
{
	u_char buf[48];
	ret_asn_t retv[1];
	int size;
	u_char *p;
	u_char *res;
	int err;

	p = pack_pointer(drm_data->drm_session.seed_domain, 8, buf);
	p = pack_pointer(drm_data->drm_session.seed_sp, 8, p);
	p = pack_pointer(drm_data->drm_session.enc_data, drm_data->drm_session.enc_size, p);
	p = pack_integer(11, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	memcpy(iv, retv[0].data, retv[0].len);
	return TC_SUCCESS;
}

/* Encrypts in place the size bytes at data for the recorder, with the IV iv. */
tsalwrap_ret_code_t lcm_vmc_get_vmc_data(u_char *data, int size, u_char *iv, DRMDataForLCM *drm_data)
{
	u_char buf[80];
	int res_size;
	u_char *p;
	int err;

	p = pack_pointer(iv, 8, buf);
	p = pack_pointer(data, size, p);
	p = pack_pointer(data, size, p);
	p = pack_pointer(drm_data->drm_session.seed_domain, 8, p);
	p = pack_pointer(drm_data->drm_session.seed_sp, 8, p);
	p = pack_pointer(drm_data->drm_session.enc_data, drm_data->drm_session.enc_size, p);
	p = pack_integer(12, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &res_size);
	return TC_SUCCESS;
}

/* Gets the MAC and the validity period (time_from, time_to) of a time-restricted check-out of session. */
tsalwrap_ret_code_t lcm_vmc_get_time_restrict_mac(drm_session_t *session, u_char *mac, u_char *time_from,
    u_char *time_to)
{
	u_char buf[48];
	ret_asn_t retv[3];
	int size;
	u_char *p;
	u_char *res;
	int err;

	p = pack_pointer(session->seed_domain, 8, buf);
	p = pack_pointer(session->seed_sp, 8, p);
	p = pack_pointer(session->enc_data, session->enc_size, p);
	p = pack_integer(9, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 3);
	memcpy(mac, retv[0].data, retv[0].len);
	memcpy(time_from, retv[1].data, retv[1].len);
	memcpy(time_to, retv[2].data, retv[2].len);
	return TC_SUCCESS;
}

/*
 * First half of a NetMD check-out of the content cid: the session start command goes to session_start, the
 * session data to session_data (its size to *session_size_p).
 */
tsalwrap_ret_code_t lcm_netmd_checkout_attempt1(drm_session_t *session, u_char *session_data, int *session_size_p,
    u_char *session_start, u_char *cid)
{
	u_char buf[64];
	ret_asn_t retv[3];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(cid, 20, buf);
	p = pack_pointer(session->seed_domain, 8, p);
	p = pack_pointer(session->seed_sp, 8, p);
	p = pack_pointer(session->enc_data, session->enc_size, p);
	p = pack_integer(14, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	salerrno = NETMD_CO_ERR_BASE + status;
	switch (status) {
	case 0:
		salerrno = 0;
		break;
	case 3:
		tsal_message("OMGError::InvalidData, kek error\n");
		return TC_ERR_SAL;
		break;
	case CANNOT_CHECKOUT_BY_UR:
		salerrno = status;
		tsal_message("OMGError::InvalidData, UsageRights error\n");
		return TC_ERR_SAL;
		break;
	default:
		salerrno = NETMD_CO_ERR_BASE;
		tsal_message("OMGError::Fatal, NetMDCoAttempt1of2(): unknown error.\n");
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 3);
	memcpy(session_start, retv[1].data, retv[1].len);
	memcpy(session_data, retv[2].data, retv[2].len);
	*session_size_p = retv[2].len;
	return TC_SUCCESS;
}

/*
 * Second half: with the EKB ekb and the response of the device, the content key goes to contents_key; the session
 * data is updated.
 */
tsalwrap_ret_code_t lcm_netmd_checkout_attempt2(u_char *session_data, int *session_size_p, u_char *ekb, size_t ekb_size,
    u_char *contents_key, u_char *session_response)
{
	u_char buf[64];
	ret_asn_t retv[3];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(ekb, ekb_size, buf);
	p = pack_pointer(session_response, 8, p);
	p = pack_pointer(session_data, *session_size_p, p);
	p = pack_integer(15, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	salerrno = NETMD_CO_ERR_BASE + status;
	switch (status) {
	case 0:
		salerrno = 0;
		break;
	case 3:
		tsal_message("OMGError::InvalidData, kek error\n");
		return TC_ERR_SAL;
		break;
	default:
		salerrno = NETMD_CO_ERR_BASE;
		tsal_message("OMGError::Fatal, NetMDCoAttempt2of2(): unknown error.\n");
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 3);
	memcpy(contents_key, retv[1].data, retv[1].len);
	memcpy(session_data, retv[2].data, retv[2].len);
	*session_size_p = retv[2].len;
	return TC_SUCCESS;
}

/*
 * First step of the completion of a NetMD check-out of cid, with the record response of the device: unknown and
 * the session data are updated; check_out is not used.
 */
tsalwrap_ret_code_t lcm_netmd_checkout_complete1(u_char *session_data, int *session_size_p, u_int *unknown,
    u_char *check_out, u_char *record_response, u_char *cid)
{
	u_char buf[64];
	ret_asn_t retv[3];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(cid, 20, buf);
	p = pack_pointer(record_response, 32, p);
	p = pack_pointer(session_data, *session_size_p, p);
	p = pack_integer(16, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	salerrno = NETMD_CO_ERR_BASE + status;
	switch (status) {
	case 0:
		salerrno = 0;
		break;
	case 1:
		tsal_message("OMGError::Invalid CID\n");
		return TC_ERR_SAL;
		break;
	default:
		salerrno = NETMD_CO_ERR_BASE;
		tsal_message("OMGError::Fatal, NetMDCoComplete(): unknown error.\n");
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 3);
	memcpy(unknown, retv[1].data, retv[1].len);
	memcpy(session_data, retv[2].data, retv[2].len);
	*session_size_p = retv[2].len;
	return TC_SUCCESS;
}

/*
 * Second step: the content list and the session data of drm_data take the check-out of the content cont; cid is
 * not used.
 */
tsalwrap_ret_code_t lcm_netmd_checkout_complete2(u_char *session_data, int session_size, u_char *cid, u_int *unknown,
    u_char *cont, DRMDataForLCM *drm_data)
{
	u_char buf[96];
	ret_asn_t retv[3];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(drm_data->enccont, drm_data->enccont_size, buf);
	p = pack_pointer(cont, 16, p);
	p = pack_pointer(unknown, 8, p);
	p = pack_pointer(drm_data->drm_session.enc_data, drm_data->drm_session.enc_size, p);
	p = pack_pointer(drm_data->drm_session.seed_domain, 8, p);
	p = pack_pointer(drm_data->drm_session.seed_sp, 8, p);
	p = pack_pointer(session_data, session_size, p);
	p = pack_integer(17, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	switch (status) {
	case SALLCM_SUCCESS:
		break;
	default:
		salerrno = status;
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 3);
	memcpy(drm_data->enccont, retv[1].data, retv[1].len);
	drm_data->enccont_size = retv[1].len;
	memcpy(drm_data->drm_session.enc_data, retv[2].data, retv[2].len);
	drm_data->drm_session.enc_size = retv[2].len;
	return TC_SUCCESS;
}

/* Last step: the check-out command of the session of drm_data goes to check_out. */
tsalwrap_ret_code_t lcm_netmd_checkout_complete3(u_char *check_out, DRMDataForLCM *drm_data)
{
	u_char buf[64];
	ret_asn_t retv[3];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(drm_data->drm_session.seed_domain, 8, buf);
	p = pack_pointer(drm_data->drm_session.seed_sp, 8, p);
	p = pack_pointer(drm_data->drm_session.enc_data, drm_data->drm_session.enc_size, p);
	p = pack_integer(18, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	switch (status) {
	case 0:
		break;
	default:
		salerrno = status;
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 2);
	memcpy(check_out, retv[1].data, retv[1].len);
	return TC_SUCCESS;
}

/*
 * Begins a NetMD check-in with the EKB ekb: the session start command goes to session_start, the session data and
 * unknown are set with their sizes.
 */
tsalwrap_ret_code_t lcm_netmd_checkin_begin(u_char *session, int *session_size_p, u_char *unknown, int *unknown_size_p,
    u_char *ekb, size_t ekb_size, u_char *session_start)
{
	u_char buf[48];
	ret_asn_t retv[4];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(ekb, ekb_size, buf);
	p = pack_integer(19, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	salerrno = NETMD_CI_ERR_BASE + status;
	switch (status) {
	case 0:
		salerrno = 0;
		break;
	case 2:
		tsal_message("OMGError::InvalidData, kek error\n");
		return TC_ERR_SAL;
		break;
	default:
		salerrno = NETMD_CI_ERR_BASE;
		tsal_message("OMGError::Fatal, NetMDCiBegin(): unknown error.\n");
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 4);
	memcpy(session_start, retv[1].data, retv[1].len);
	memcpy(session, retv[2].data, retv[2].len);
	*session_size_p = retv[2].len;
	memcpy(unknown, retv[3].data, retv[3].len);
	*unknown_size_p = retv[3].len;
	return TC_SUCCESS;
}

/*
 * Next step of a NetMD check-in, with the response of the device and the hash of the track: the session data and
 * unknown are updated with their sizes.
 */
tsalwrap_ret_code_t lcm_netmd_checkin_next(u_char *session, int *session_size_p, u_char *unknown, int *unknown_size_p,
    u_char *ekb, size_t ekb_size, u_char *response, u_int *hash)
{
	u_char buf[80];
	ret_asn_t retv[3];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(hash, 8, buf);
	p = pack_pointer(response, 8, p);
	p = pack_pointer(ekb, ekb_size, p);
	p = pack_pointer(session, *session_size_p, p);
	p = pack_pointer(unknown, *unknown_size_p, p);
	p = pack_integer(20, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	salerrno = NETMD_CI_ERR_BASE + status;
	switch (status) {
	case 0:
		salerrno = 0;
		break;
	case 2:
		tsal_message("OMGError::InvalidData, kek error\n");
		return TC_ERR_SAL;
		break;
	case 5:
		tsal_message("OMGError::CannotCheckIn, invalid check-in source\n");
		return TC_ERR_SAL;
		break;
	default:
		salerrno = NETMD_CI_ERR_BASE;
		tsal_message("OMGError::Fatal, NetMDCiNext(): unknown error.\n");
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 3);
	memcpy(session, retv[1].data, retv[1].len);
	*session_size_p = retv[1].len;
	memcpy(unknown, retv[2].data, retv[2].len);
	*unknown_size_p = retv[2].len;
	return TC_SUCCESS;
}

/* Next step of a NetMD check-in after the response of the device: the session data is updated. */
tsalwrap_ret_code_t lcm_netmd_checkin_next2(u_char *session, int *session_size_p, u_char *response)
{
	u_char buf[48];
	ret_asn_t retv[1];
	int size;
	u_char *p;
	u_char *res;
	int err;

	p = pack_pointer(response, 8, buf);
	p = pack_pointer(session, *session_size_p, p);
	p = pack_integer(25, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	memcpy(session, retv[0].data, retv[0].len);
	*session_size_p = retv[0].len;
	return TC_SUCCESS;
}

/*
 * First step of the completion of a NetMD check-in: checks the response of the device against check_in, then
 * releases the content of each content ID of the session data; content_ids is not used.
 */
tsalwrap_ret_code_t lcm_netmd_checkin_complete1(u_char *session, int *session_size_p, u_char *ekb, size_t ekb_size,
    u_char **content_ids, u_char *session_response, u_char *check_in)
{
	u_char buf[64];
	ret_asn_t retv[3];
	int size;
	u_char *p;
	u_char *res;
	int n;
	int i;
	u_int status;
	int err;

	n = (u_int)*session_size_p / 8 - 2;
	p = pack_pointer(ekb, ekb_size, buf);
	p = pack_pointer(check_in, 8, p);
	p = pack_pointer(session_response, 8, p);
	p = pack_pointer(session, *session_size_p, p);
	p = pack_integer(21, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	salerrno = NETMD_CI_ERR_BASE + status;
	switch (status) {
	case 0:
		salerrno = 0;
		break;
	case 1:
		tsal_message("OMGError::InvalidResponse, check-in mac error.\n");
		return TC_ERR_SAL;
		break;
	case 2:
		tsal_message("OMGError::InvalidData, kek error\n");
		return TC_ERR_SAL;
		break;
	default:
		salerrno = NETMD_CI_ERR_BASE;
		tsal_message("OMGError::Fatal, NetMDCiComplete1(): unknown error.\n");
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 2);
	memcpy(session, retv[1].data, retv[1].len);
	*session_size_p = retv[1].len;
	for (i = 0; i < n; i++) {
		p = pack_integer(i * 8 + 8, buf);
		p = pack_pointer(session, *session_size_p, p);
		p = pack_integer(22, p);
		if ((err = setjmp(error_env)) != 0) {
			return err;
		}
		res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
		read_ret_asn(res, retv, 1);
		status = read_ret_integer(&retv[0]);
		salerrno = NETMD_CI_ERR_BASE + status;
		switch (status) {
		case 0:
			salerrno = 0;
			break;
		case 3:
			tsal_message("OMGError::Fatal, continuation error\n");
			return TC_ERR_SAL;
			break;
		default:
			salerrno = NETMD_CI_ERR_BASE;
			tsal_message("OMGError::Fatal, NetMDCiComplete2(): unknown error.\n");
			return TC_ERR_SAL;
			break;
		}
	}
	return TC_SUCCESS;
}

/*
 * Second step: the content list and the session data of drm_data drop the content cont of the track hash; cid is
 * not used.
 */
tsalwrap_ret_code_t lcm_netmd_checkin_complete2(u_char *cont, u_char *cid, u_int *hash, DRMDataForLCM *drm_data)
{
	u_char buf[80];
	ret_asn_t retv[3];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(drm_data->enccont, drm_data->enccont_size, buf);
	p = pack_pointer(cont, 16, p);
	p = pack_pointer(hash, 8, p);
	p = pack_pointer(drm_data->drm_session.enc_data, drm_data->drm_session.enc_size, p);
	p = pack_pointer(drm_data->drm_session.seed_domain, 8, p);
	p = pack_pointer(drm_data->drm_session.seed_sp, 8, p);
	p = pack_integer(23, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	switch (status) {
	case SALLCM_SUCCESS:
		break;
	default:
		salerrno = status;
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 3);
	memcpy(drm_data->enccont, retv[1].data, retv[1].len);
	drm_data->enccont_size = retv[1].len;
	memcpy(drm_data->drm_session.enc_data, retv[2].data, retv[2].len);
	drm_data->drm_session.enc_size = retv[2].len;
	return TC_SUCCESS;
}

/*
 * Converts the size bytes of MQT data at mqt_data into the MSA block msa_data: the ICV of the block msa_icv and the
 * one of the data mqt_icv, then the data. For the first block (msa_icv null) both ICVs come from seed and session.
 * The last 8 bytes of the data become the ICV of the next block.
 */
tsalwrap_ret_code_t lcm_conv_mqt_to_msa(u_char *seed, u_char *msa_icv, u_char *mqt_data, int size, u_char *mqt_icv,
    drm_session_t *session, u_char *msa_data)
{
	u_char buf[96];
	ret_asn_t retv[3];
	u_char null_icv[8];
	int res_size;
	u_char *p;
	u_char *res;
	int err;

	memset(null_icv, 0, sizeof(null_icv));
	if (memcmp(msa_icv, null_icv, 8) == 0) {
		p = pack_pointer(msa_data, size + 16, buf);
		p = pack_pointer(seed, 8, p);
		p = pack_pointer(msa_icv, 8, p);
		p = pack_pointer(mqt_data, size, p);
		p = pack_pointer(mqt_icv, 8, p);
		p = pack_pointer(session->seed_domain, 8, p);
		p = pack_pointer(session->seed_sp, 8, p);
		p = pack_pointer(session->enc_data, session->enc_size, p);
		p = pack_integer(24, p);
		if ((err = setjmp(error_env)) != 0) {
			return err;
		}
		res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &res_size);
		read_ret_asn(res, retv, 2);
		memcpy(mqt_icv, retv[0].data, retv[0].len);
		memcpy(msa_icv, retv[1].data, retv[1].len);
	}
	memcpy(msa_data, msa_icv, 8);
	memcpy(msa_data + 8, mqt_icv, 8);
	memcpy(msa_data + 16, mqt_data, size);
	memcpy(mqt_icv, &mqt_data[size - 8], 8);
	return TC_SUCCESS;
}

/* Converts MQT data into the encrypted PCM of a NetMD check-out. Not used. */
tsalwrap_ret_code_t lcm_conv_mqt_to_pcm(u_char *seed, u_char *mqt_data, int mqt_size, u_char *mqt_icv, u_char *pcm_data,
    int pcm_size, drm_session_t *session, u_char *msa_data, int msa_size)
{
	u_char buf[96];
	ret_asn_t retv[2];
	int size;
	u_char *p;
	u_char *res;
	int err;

	p = pack_pointer(msa_data, msa_size, buf);
	p = pack_pointer(seed, 8, p);
	p = pack_pointer(mqt_data, mqt_size, p);
	p = pack_pointer(mqt_icv, 8, p);
	p = pack_pointer(session->seed_domain, 8, p);
	p = pack_pointer(session->seed_sp, 8, p);
	p = pack_pointer(session->enc_data, session->enc_size, p);
	p = pack_pointer(pcm_data, pcm_size, p);
	p = pack_integer(26, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 2);
	memcpy(seed, retv[0].data, retv[0].len);
	memcpy(mqt_icv, retv[1].data, retv[1].len);
	return TC_SUCCESS;
}

/* Begins the encrypted PCM of a NetMD check-out of a track of track_size bytes. Not used. */
tsalwrap_ret_code_t lcm_netmd_checkout_epcm_begin(drm_session_t *session, u_char *data, int *size_p, int track_size,
    int quality)
{
	u_char buf[64];
	ret_asn_t retv[1];
	int size;
	u_char *p;
	u_char *res;
	int err;

	p = pack_integer(track_size, buf);
	p = pack_integer(quality, p);
	p = pack_pointer(session->seed_domain, 8, p);
	p = pack_pointer(session->seed_sp, 8, p);
	p = pack_pointer(session->enc_data, session->enc_size, p);
	p = pack_integer(27, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	memcpy(data, retv[0].data, retv[0].len);
	*size_p = retv[0].len;
	return TC_SUCCESS;
}

/* Ends the encrypted PCM of a NetMD check-out. Not used. */
tsalwrap_ret_code_t lcm_netmd_checkout_epcm_end(u_char *data, int data_size)
{
	u_char buf[48];
	ret_asn_t retv[1];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(data, data_size, buf);
	p = pack_integer(28, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	switch (status) {
	case SALLCM_SUCCESS:
		break;
	default:
		salerrno = status;
		return TC_ERR_SAL;
		break;
	}
	return TC_SUCCESS;
}

/* Verifies the signature of the EKB ekb_data. */
tsalwrap_ret_code_t lcm_verify_ekb(unsigned char *ekb_data, int ekb_size)
{
	u_char buf[48];
	ret_asn_t retv[1];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(ekb_data, ekb_size, buf);
	p = pack_integer(29, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	switch (status) {
	case 0:
		break;
	default:
		salerrno = status;
		return TC_ERR_SAL;
		break;
	}
	return TC_SUCCESS;
}

/*
 * First half of the initialization of the ICV of the memory stick mgid: the request to send goes to request, the
 * ICV to icv (its size to *icv_size_p).
 */
tsalwrap_ret_code_t lcm_mgr_icv_initialize1(u_char *icv, int *icv_size_p, u_char *request, u_char *mgid)
{
	u_char buf[48];
	ret_asn_t retv[2];
	int size;
	u_char *p;
	u_char *res;
	int err;

	p = pack_pointer(mgid, 16, buf);
	p = pack_integer(30, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 2);
	memcpy(request, retv[0].data, retv[0].len);
	memcpy(icv, retv[1].data, retv[1].len);
	*icv_size_p = retv[1].len;
	return TC_SUCCESS;
}

/* Second half, with the report of the memory stick, its structure ms_structure and the EKB ekb: the ICV is updated. */
tsalwrap_ret_code_t lcm_mgr_icv_initialize2(u_char *icv, int *icv_size_p, u_char *ekb, int ekb_size, u_char *report,
    u_char *ms_structure)
{
	u_char buf[64];
	ret_asn_t retv[2];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(report, 72, buf);
	p = pack_pointer(ms_structure, 4096, p);
	p = pack_pointer(ekb, ekb_size, p);
	p = pack_pointer(icv, *icv_size_p, p);
	p = pack_integer(31, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	salerrno = MGRMS_ERR_BASE + status;
	switch (status) {
	case 0:
		salerrno = 0;
		break;
	case 1:
		tsal_message("OMGError::InvalidStatus, icv continuation status error\n");
		return TC_ERR_SAL;
		break;
	case 2:
		tsal_message("OMGError::InvalidResponse, invalid mgid\n");
		return TC_ERR_SAL;
		break;
	case 3:
		tsal_message("OMGError::InvalidResponse, invalid icv entry mac\n");
		return TC_ERR_SAL;
		break;
	case 4:
		tsal_message("OMGError::CorruptMemoryStick, invalid icv\n");
		return TC_ERR_SAL;
		break;
	case 5:
		tsal_message("OMGError::InvalidData, invalid kek version of empty icv entry\n");
		return TC_ERR_SAL;
		break;
	case 6:
		tsal_message("OMGError::InvalidData, kek version error\n");
		return TC_ERR_SAL;
		break;
	case 7:
		tsal_message("OMGError::InvalidData, kek error\n");
		return TC_ERR_SAL;
		break;
	default:
		salerrno = MGRMS_ERR_BASE;
		tsal_message("OMGError::Fatal, ICV_Initialize2of2(): unknown error.\n");
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 2);
	memcpy(icv, retv[1].data, retv[1].len);
	*icv_size_p = retv[1].len;
	return TC_SUCCESS;
}

/* Second half of the initialization of the ICV of a memory stick being formatted for format_version. */
tsalwrap_ret_code_t lcm_mgr_icv_initialize_format_ms2(u_char *icv, int *icv_size_p, u_char *ekb, int ekb_size,
    u_char *report, u_int format_version)
{
	u_char buf[64];
	ret_asn_t retv[2];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(report, 72, buf);
	p = pack_integer(format_version, p);
	p = pack_pointer(ekb, ekb_size, p);
	p = pack_pointer(icv, *icv_size_p, p);
	p = pack_integer(32, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	salerrno = MGRMS_ERR_BASE + status;
	switch (status) {
	case 0:
		salerrno = 0;
		break;
	case 1:
		tsal_message("OMGError::InvalidStatus, icv continuation status error\n");
		return TC_ERR_SAL;
		break;
	case 2:
		tsal_message("OMGError::InvalidResponse, invalid mgid\n");
		return TC_ERR_SAL;
		break;
	case 3:
		tsal_message("OMGError::InvalidResponse, invalid icv entry mac\n");
		return TC_ERR_SAL;
		break;
	case 4:
		tsal_message("OMGError::CorruptMemoryStick, invalid icv\n");
		return TC_ERR_SAL;
		break;
	case 5:
		tsal_message("OMGError::InvalidData, invalid kek version of empty icv entry\n");
		return TC_ERR_SAL;
		break;
	case 6:
		tsal_message("OMGError::InvalidData, kek version error\n");
		return TC_ERR_SAL;
		break;
	case 7:
		tsal_message("OMGError::InvalidData, kek error\n");
		return TC_ERR_SAL;
		break;
	default:
		salerrno = MGRMS_ERR_BASE;
		tsal_message("OMGError::Fatal, ICV_InitializeFormatMS2of2(): unknown error.\n");
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 2);
	memcpy(icv, retv[1].data, retv[1].len);
	*icv_size_p = retv[1].len;
	return TC_SUCCESS;
}

/*
 * First half of the update of the ICV to the EKB ekb of ekb_version: the request goes to request, the structure of
 * the memory stick to ms_structure, the ICV is updated.
 */
tsalwrap_ret_code_t lcm_mgr_icv_update1(u_char *icv, int *icv_size_p, u_int ekb_version, u_char *ekb, int ekb_size,
    u_char *request, u_char *ms_structure)
{
	u_char buf[48];
	ret_asn_t retv[4];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_integer(ekb_version, buf);
	p = pack_pointer(ekb, ekb_size, p);
	p = pack_pointer(icv, *icv_size_p, p);
	p = pack_integer(33, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	salerrno = MGRMS_ERR_BASE + status;
	switch (status) {
	case 0:
		salerrno = 0;
		break;
	case 1:
		tsal_message("OMGError::InvalidStatus, icv continuation status error\n");
		return TC_ERR_SAL;
		break;
	case 2:
		tsal_message("OMGError::InvalidResponse, invalid mgid\n");
		return TC_ERR_SAL;
		break;
	case 3:
		tsal_message("OMGError::InvalidResponse, invalid icv entry mac\n");
		return TC_ERR_SAL;
		break;
	case 4:
		tsal_message("OMGError::CorruptMemoryStick, invalid icv\n");
		return TC_ERR_SAL;
		break;
	case 5:
		tsal_message("OMGError::InvalidData, invalid kek version of empty icv entry\n");
		return TC_ERR_SAL;
		break;
	case 6:
		tsal_message("OMGError::InvalidData, kek version error\n");
		return TC_ERR_SAL;
		break;
	case 7:
		tsal_message("OMGError::InvalidData, kek error\n");
		return TC_ERR_SAL;
		break;
	default:
		salerrno = MGRMS_ERR_BASE;
		tsal_message("OMGError::Fatal, ICV_Update1of2(): unknown error.\n");
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 4);
	memcpy(request, retv[1].data, retv[1].len);
	memcpy(ms_structure, retv[2].data, retv[2].len);
	memcpy(icv, retv[3].data, retv[3].len);
	*icv_size_p = retv[3].len;
	return TC_SUCCESS;
}

/* Second half, with the report of the memory stick: the ICV is updated. */
tsalwrap_ret_code_t lcm_mgr_icv_update2(u_char *icv, int *icv_size_p, u_int ekb_version, u_char *ekb, int ekb_size,
    u_char *report)
{
	u_char buf[64];
	ret_asn_t retv[2];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(report, 72, buf);
	p = pack_integer(ekb_version, p);
	p = pack_pointer(ekb, ekb_size, p);
	p = pack_pointer(icv, *icv_size_p, p);
	p = pack_integer(34, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	salerrno = MGRMS_ERR_BASE + status;
	switch (status) {
	case 0:
		salerrno = 0;
		break;
	case 1:
		tsal_message("OMGError::InvalidStatus, icv continuation status error\n");
		return TC_ERR_SAL;
		break;
	case 2:
		tsal_message("OMGError::InvalidResponse, invalid mgid\n");
		return TC_ERR_SAL;
		break;
	case 3:
		tsal_message("OMGError::InvalidResponse, invalid icv entry mac\n");
		return TC_ERR_SAL;
		break;
	case 4:
		tsal_message("OMGError::CorruptMemoryStick, invalid icv\n");
		return TC_ERR_SAL;
		break;
	case 5:
		tsal_message("OMGError::InvalidData, invalid kek version of empty icv entry\n");
		return TC_ERR_SAL;
		break;
	case 6:
		tsal_message("OMGError::InvalidData, kek version error\n");
		return TC_ERR_SAL;
		break;
	case 7:
		tsal_message("OMGError::InvalidData, kek error\n");
		return TC_ERR_SAL;
		break;
	default:
		salerrno = MGRMS_ERR_BASE;
		tsal_message("OMGError::Fatal, ICV_Update2of2(): unknown error.\n");
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 2);
	memcpy(icv, retv[1].data, retv[1].len);
	*icv_size_p = retv[1].len;
	return TC_SUCCESS;
}

/*
 * First half of a check-out of the content of session to a memory stick of ICV icv, with the usage attributes attr
 * and the content ID cid: the track information goes to trkinf, the session data to session_data (its size to
 * *session_size_p).
 */
tsalwrap_ret_code_t lcm_mgr_checkout1(drm_session_t *session, u_char *icv, int icv_size, u_char *session_data,
    int *session_size_p, u_int ekb_version, u_char *ekb, size_t ekb_size, void *trkinf, int attr, u_int *cid)
{
	u_char buf[112];
	ret_asn_t retv[3];
	u_char key[16];
	int size;
	u_char *p;
	u_char *res;
	tsalwrap_ret_code_t ret;
	u_int status;
	int err;

	if ((ret = lcm_mgr_get_kek_encrypted_content_key(session, ekb, ekb_size, key)) != TC_SUCCESS) {
		return ret;
	}
	p = pack_pointer(key, 16, buf);
	p = pack_integer(ekb_version, p);
	p = pack_pointer(ekb, ekb_size, p);
	p = pack_integer(attr, p);
	p = pack_pointer(cid, 20, p);
	p = pack_pointer(icv, icv_size, p);
	p = pack_pointer(session->seed_domain, 8, p);
	p = pack_pointer(session->seed_sp, 8, p);
	p = pack_pointer(session->enc_data, session->enc_size, p);
	p = pack_integer(35, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	salerrno = MGRMS_CO_ERR_BASE + status;
	switch (status) {
	case 0:
		salerrno = 0;
		break;
	case 2:
		tsal_message("OMGError::MemoryStickHiddenAreaFull, hidden area full.\n");
		return TC_ERR_SAL;
		break;
	case 3:
		tsal_message("OMGError::InvalidData, kek error\n");
		return TC_ERR_SAL;
		break;
	case CANNOT_CHECKOUT_BY_UR:
		salerrno = status;
		tsal_message("OMGError::InvalidData, UsageRights error\n");
		return TC_ERR_SAL;
		break;
	default:
		salerrno = MGRMS_CO_ERR_BASE;
		tsal_message("OMGError::Fatal, CheckOut1of2(): unknown error.\n");
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 3);
	memcpy(trkinf, retv[1].data, retv[1].len);
	memcpy(session_data, retv[2].data, retv[2].len);
	*session_size_p = retv[2].len;
	return TC_SUCCESS;
}

/*
 * Second half, with the session data of the memory stick: the key of the track goes to key, the ICV is updated;
 * cid is not used.
 */
tsalwrap_ret_code_t lcm_mgr_checkout2(u_char *icv, int *icv_size_p, u_char *session_data, int session_size, u_int *cid,
    u_char *key)
{
	u_char buf[48];
	ret_asn_t retv[3];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(icv, *icv_size_p, buf);
	p = pack_pointer(session_data, session_size, p);
	p = pack_integer(36, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	salerrno = MGRMS_CO_ERR_BASE + status;
	switch (status) {
	case 0:
		salerrno = 0;
		break;
	default:
		salerrno = MGRMS_CO_ERR_BASE;
		tsal_message("OMGError::Fatal, CheckOut2of2(): unknown error.\n");
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 3);
	memcpy(key, retv[1].data, retv[1].len);
	memcpy(icv, retv[2].data, retv[2].len);
	*icv_size_p = retv[2].len;
	return TC_SUCCESS;
}

/* First half of a check-in of the track pdinfo from the memory stick mgid: the ICV is updated. */
tsalwrap_ret_code_t lcm_mgr_checkin1(PdInfo *pdinfo, u_char *icv, int *icv_size_p, u_char *mgid)
{
	u_char buf[48];
	ret_asn_t retv[2];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	if (memcmp(pdinfo->mgid, mgid, 16) != 0) {
		tsal_message("OMGError::CannotCheckIn, invalid check-in source\n");
		return TC_NG;
	}
	p = pack_pointer(pdinfo->mac, 8, buf);
	p = pack_integer(pdinfo->fno, p);
	p = pack_pointer(icv, *icv_size_p, p);
	p = pack_integer(38, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	salerrno = MGRMS_CI_ERR_BASE + status;
	switch (status) {
	case 0:
		salerrno = 0;
		break;
	default:
		salerrno = MGRMS_CI_ERR_BASE;
		tsal_message("OMGError::Fatal, CheckIn1of2(): unknown error.\n");
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 2);
	memcpy(icv, retv[1].data, retv[1].len);
	*icv_size_p = retv[1].len;
	return TC_SUCCESS;
}

/* Second half, with the ICV the memory stick returned. */
tsalwrap_ret_code_t lcm_mgr_checkin2(PdInfo *pdinfo, u_char *icv, int icv_size)
{
	u_char buf[64];
	ret_asn_t retv[1];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(pdinfo->mgid, 16, buf);
	p = pack_pointer(pdinfo->mac, 8, p);
	p = pack_integer(pdinfo->fno, p);
	p = pack_pointer(icv, icv_size, p);
	p = pack_integer(39, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	salerrno = MGRMS_CI_ERR_BASE + status;
	switch (status) {
	case 0:
		salerrno = 0;
		break;
	case 2:
		tsal_message("OMGError::Fatal, MGRMS::CheckIn2of2() : continuation error.\n");
		return TC_ERR_SAL;
		break;
	case 3:
		tsal_message("OMGError::Fatal, MGRMS::CheckIn2of2() : continuation error.\n");
		return TC_ERR_SAL;
		break;
	case 4:
		tsal_message("OMGError::CannotCheckIn, invalid check-in source\n");
		return TC_ERR_SAL;
		break;
	default:
		salerrno = MGRMS_CI_ERR_BASE;
		tsal_message("OMGError::Fatal, CheckIn2Of2(): unknown error.\n");
		return TC_ERR_SAL;
		break;
	}
	return TC_SUCCESS;
}

/* Gets the key of a track of the memory stick from its track information trkinf. Not used. */
tsalwrap_ret_code_t lcm_mgr_play(u_char *icv, int icv_size, u_char *ekb, int ekb_size, u_char *key, int *key_size_p,
    u_char *trkinf)
{
	u_char buf[64];
	ret_asn_t retv[2];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(trkinf, 80, buf);
	p = pack_pointer(ekb, ekb_size, p);
	p = pack_pointer(icv, icv_size, p);
	p = pack_integer(41, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	salerrno = MGRMS_PLAY_ERR_BASE + status;
	switch (status) {
	case 0:
		salerrno = 0;
		break;
	case 1:
		tsal_message("OMGError::InvalidFormat, msa trkinf - bad track information.\n");
		return TC_ERR_SAL;
		break;
	case 2:
		tsal_message("OMGError::CorruptTrack, msa trkinf - mac error.\n");
		return TC_ERR_SAL;
		break;
	case 3:
		tsal_message("OMGError::ContentsExpired, msa trkinf - out of date.\n");
		return TC_ERR_SAL;
		break;
	case 4:
		tsal_message("OMGError::WatermarkPhase2Required, msa trkinf - watermark phase 2.\n");
		return TC_ERR_SAL;
		break;
	case 5:
		tsal_message("OMGError::InvalidData, kek error\n");
		return TC_ERR_SAL;
		break;
	default:
		salerrno = MGRMS_PLAY_ERR_BASE;
		tsal_message("OMGError::Fatal, Play(): unknown error.\n");
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 2);
	memcpy(key, retv[1].data, retv[1].len);
	*key_size_p = retv[1].len;
	return TC_SUCCESS;
}

/* Removes the count files numbered fnos from the ICV. */
tsalwrap_ret_code_t lcm_mgr_delete_files(u_char *icv, int *icv_size_p, int *fnos, int count)
{
	u_char buf[48];
	ret_asn_t retv[2];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(icv, *icv_size_p, buf);
	p = pack_pointer(fnos, count * sizeof(int), p);
	p = pack_integer(count, p);
	p = pack_integer(42, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	salerrno = status;
	if (status != 0) {
		/* NOTE: bug: the error is only reported, the ICV is still replaced and TC_SUCCESS returned */
		tsal_message("OMGError::Fatal, DeleteFiles(): unknown error.\n");
	}
	read_ret_asn(res, retv, 2);
	memcpy(icv, retv[1].data, retv[1].len);
	*icv_size_p = retv[1].len;
	return TC_SUCCESS;
}

/* Gets into key the content key of session encrypted with the KEK of ekb. */
tsalwrap_ret_code_t lcm_mgr_get_kek_encrypted_content_key(drm_session_t *session, u_char *ekb, int ekb_size,
    u_char *key)
{
	u_char buf[64];
	ret_asn_t retv[2];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(ekb, ekb_size, buf);
	p = pack_pointer(session->seed_domain, 8, p);
	p = pack_pointer(session->seed_sp, 8, p);
	p = pack_pointer(session->enc_data, session->enc_size, p);
	p = pack_integer(43, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	salerrno = MGRMS_CO_ERR_BASE + status;
	switch (status) {
	case 0:
		salerrno = 0;
		break;
	case 3:
		tsal_message("OMGError::InvalidData, kek error\n");
		return TC_ERR_SAL;
		break;
	default:
		salerrno = MGRMS_CO_ERR_BASE;
		tsal_message("OMGError::Fatal, getKekEncContentKey(): unknown error.\n");
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 2);
	memcpy(key, retv[1].data, retv[1].len);
	return TC_SUCCESS;
}

/*
 * Last step of a check-out to the memory stick mgid: the content list and the session data of drm_data take the
 * check-out of the track fno; cid is not used.
 */
tsalwrap_ret_code_t lcm_mgr_checkout3(u_int *cid, u_char *mgid, u_char *key, int fno, DRMDataForLCM *drm_data)
{
	u_char buf[96];
	ret_asn_t retv[3];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(drm_data->enccont, drm_data->enccont_size, buf);
	p = pack_pointer(mgid, 16, p);
	p = pack_pointer(key, 8, p);
	p = pack_integer(fno, p);
	p = pack_pointer(drm_data->drm_session.enc_data, drm_data->drm_session.enc_size, p);
	p = pack_pointer(drm_data->drm_session.seed_domain, 8, p);
	p = pack_pointer(drm_data->drm_session.seed_sp, 8, p);
	p = pack_integer(37, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	switch (status) {
	case SALLCM_SUCCESS:
		break;
	default:
		salerrno = status;
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 3);
	memcpy(drm_data->enccont, retv[1].data, retv[1].len);
	drm_data->enccont_size = retv[1].len;
	memcpy(drm_data->drm_session.enc_data, retv[2].data, retv[2].len);
	drm_data->drm_session.enc_size = retv[2].len;
	return TC_SUCCESS;
}

/*
 * Last step of a check-in from the memory stick mgid: the content list and the session data of drm_data drop the
 * track fno of MAC mac.
 */
tsalwrap_ret_code_t lcm_mgr_checkin3(u_char *mgid, u_char *mac, u_int fno, DRMDataForLCM *drm_data)
{
	u_char buf[96];
	ret_asn_t retv[3];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(drm_data->enccont, drm_data->enccont_size, buf);
	p = pack_pointer(mgid, 16, p);
	p = pack_pointer(mac, 8, p);
	p = pack_integer(fno, p);
	p = pack_pointer(drm_data->drm_session.enc_data, drm_data->drm_session.enc_size, p);
	p = pack_pointer(drm_data->drm_session.seed_domain, 8, p);
	p = pack_pointer(drm_data->drm_session.seed_sp, 8, p);
	p = pack_integer(40, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	switch (status) {
	case SALLCM_SUCCESS:
		break;
	default:
		salerrno = status;
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 3);
	memcpy(drm_data->enccont, retv[1].data, retv[1].len);
	drm_data->enccont_size = retv[1].len;
	memcpy(drm_data->drm_session.enc_data, retv[2].data, retv[2].len);
	drm_data->drm_session.enc_size = retv[2].len;
	return TC_SUCCESS;
}

/* Gets a new EKB capability table into table and its MAC into table_mac. */
tsalwrap_ret_code_t lcm_init_cap_table(unsigned char *table, size_t *table_size, u_char *table_mac)
{
	u_char buf[32];
	ret_asn_t retv[2];
	int size;
	u_char *p;
	u_char *res;
	int err;

	p = pack_integer(44, buf);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 2);
	memcpy(table, retv[0].data, retv[0].len);
	*table_size = retv[0].len;
	memcpy(table_mac, retv[1].data, retv[1].len);
	return TC_SUCCESS;
}

/* Registers the EKB ekb_data in the capability table. */
tsalwrap_ret_code_t lcm_regist_ekb(unsigned char *table, int *table_size, u_char *table_mac,
    const unsigned char *ekb_data, int ekb_size)
{
	u_char buf[64];
	ret_asn_t retv[3];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(table, *table_size, buf);
	p = pack_pointer(table_mac, 8, p);
	p = pack_pointer((void *)ekb_data, ekb_size, p);
	p = pack_integer(45, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	switch (status) {
	case SALLCM_SUCCESS:
		break;
	default:
		salerrno = status;
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 3);
	memcpy(table, retv[1].data, retv[1].len);
	*table_size = retv[1].len;
	memcpy(table_mac, retv[2].data, retv[2].len);
	return TC_SUCCESS;
}

/* Gets into *version_p the newest EKB version of the capability table for the capabilities cap1 and cap2. */
tsalwrap_ret_code_t lcm_get_newest_version(unsigned char *table, size_t table_size, u_char *table_mac, u_char cap1,
    u_char cap2, u_int *version_p)
{
	u_char buf[64];
	ret_asn_t retv[2];
	int size;
	u_char *p;
	u_char *res;
	u_int status;
	int err;

	p = pack_pointer(table, table_size, buf);
	p = pack_pointer(table_mac, 8, p);
	p = pack_integer(cap1, p);
	p = pack_integer(cap2, p);
	p = pack_integer(46, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_lcm_ptr, ocm_lcm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	status = read_ret_integer(&retv[0]);
	switch (status) {
	case SALLCM_SUCCESS:
		break;
	default:
		salerrno = status;
		return TC_ERR_SAL;
		break;
	}
	read_ret_asn(res, retv, 2);
	*version_p = read_ret_integer(&retv[1]);
	return TC_SUCCESS;
}

/*
 * Checks the CRC-32 of the OCM ocm against the one stored in its bytes 6 to 9, which count as zeros in the
 * computation.
 */
tsalwrap_ret_code_t lcm_is_license_ocm(u_char *ocm, int size)
{
	u_int crc_table[256];
	u_int crc_stored;
	u_int *stored_p;
	u_int crc;
	u_int c;
	u_char *p;
	int i, k;

	p = ocm;
	stored_p = &crc_stored;
	memcpy(stored_p, ocm + 6, 4);
	for (i = 0; i < 256; i++) {
		c = i;
		for (k = 0; k < 8; k++) {
			if (c & 1) {
				c = (c >> 1) ^ 0xEDB88320;
			} else {
				c >>= 1;
			}
		}
		crc_table[i] = c;
	}
	crc = 0xFFFFFFFF;
	i = 0;
	while (i++ < size) {
		if (i >= 7 && i <= 10) {
			crc = (crc >> 8) ^ crc_table[crc & 0xFF];
			p++;
		} else {
			crc = (crc >> 8) ^ crc_table[(*p++ ^ crc) & 0xFF];
		}
	}
	if (~crc != *stored_p) {
		return TC_ERR_SAL_INVALID_DNKOCM;
	}
	return TC_SUCCESS;
}
