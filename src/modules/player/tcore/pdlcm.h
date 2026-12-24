/*
 * The LCM SAL of pdlcm.c: check-out and check-in of the portable devices (VMC, NetMD and MagicGate Memory
 * Stick), the conversions of their tracks and the EKB capability table, and the data they work on.
 */
#ifndef PDLCM_H
#define PDLCM_H

#include "pdlcm_types.h"

tsalwrap_ret_code_t lcm_init(u_char *ocm, size_t ocm_size);
tsalwrap_ret_code_t lcm_fin(void);
tsalwrap_ret_code_t lcm_vmc_generate_cid(DRMDataForLCM *drm_data, u_char *cid, int size);
tsalwrap_ret_code_t lcm_vmc_create_senddata_to_drm(DRMDataForLCM *drm_data);
tsalwrap_ret_code_t lcm_vmc_co_auth_step1(lcm_vmc_co_cont_t *cont, DRMDataForLCM *drm_data);
tsalwrap_ret_code_t lcm_vmc_co_auth_step2(u_char *mgid, lcm_vmc_co_cont_t *cont, DRMDataForLCM *drm_data);
tsalwrap_ret_code_t lcm_vmc_co_complete(u_char *mgid, DRMDataForLCM *drm_data);
tsalwrap_ret_code_t lcm_vmc_ci_auth_step1(lcm_vmc_ci_cont_t *cont, DRMDataForLCM *drm_data);
tsalwrap_ret_code_t lcm_vmc_ci_auth_step2(lcm_vmc_ci_cont_t *cont, DRMDataForLCM *drm_data);
tsalwrap_ret_code_t lcm_vmc_ci_complete(u_char *mgid, DRMDataForLCM *drm_data);
tsalwrap_ret_code_t lcm_vmc_get_updated_colist(DRMDataForLCM *drm_data);
tsalwrap_ret_code_t lcm_vmc_get_null_padding(u_char *iv, u_char *padding, DRMDataForLCM *drm_data);
tsalwrap_ret_code_t lcm_nwwm_get_iv(u_char *iv, DRMDataForLCM *drm_data);
tsalwrap_ret_code_t lcm_vmc_get_vmc_data(u_char *data, int size, u_char *iv, DRMDataForLCM *drm_data);
tsalwrap_ret_code_t lcm_vmc_get_time_restrict_mac(drm_session_t *session, u_char *mac, u_char *time_from,
    u_char *time_to);
tsalwrap_ret_code_t lcm_netmd_checkout_attempt1(drm_session_t *session, u_char *session_data, int *session_size_p,
    u_char *session_start, u_char *cid);
tsalwrap_ret_code_t lcm_netmd_checkout_attempt2(u_char *session_data, int *session_size_p, u_char *ekb, size_t ekb_size,
    u_char *contents_key, u_char *session_response);
tsalwrap_ret_code_t lcm_netmd_checkout_complete1(u_char *session_data, int *session_size_p, u_int *unknown,
    u_char *check_out, u_char *record_response, u_char *cid);
tsalwrap_ret_code_t lcm_netmd_checkout_complete2(u_char *session_data, int session_size, u_char *cid, u_int *unknown,
    u_char *cont, DRMDataForLCM *drm_data);
tsalwrap_ret_code_t lcm_netmd_checkout_complete3(u_char *check_out, DRMDataForLCM *drm_data);
tsalwrap_ret_code_t lcm_netmd_checkin_begin(u_char *session, int *session_size_p, u_char *unknown, int *unknown_size_p,
    u_char *ekb, size_t ekb_size, u_char *session_start);
tsalwrap_ret_code_t lcm_netmd_checkin_next(u_char *session, int *session_size_p, u_char *unknown, int *unknown_size_p,
    u_char *ekb, size_t ekb_size, u_char *response, u_int *hash);
tsalwrap_ret_code_t lcm_netmd_checkin_next2(u_char *session, int *session_size_p, u_char *response);
tsalwrap_ret_code_t lcm_netmd_checkin_complete1(u_char *session, int *session_size_p, u_char *ekb, size_t ekb_size,
    u_char **content_ids, u_char *session_response, u_char *check_in);
tsalwrap_ret_code_t lcm_netmd_checkin_complete2(u_char *cont, u_char *cid, u_int *hash, DRMDataForLCM *drm_data);
tsalwrap_ret_code_t lcm_conv_mqt_to_msa(u_char *seed, u_char *msa_icv, u_char *mqt_data, int size, u_char *mqt_icv,
    drm_session_t *session, u_char *msa_data);
tsalwrap_ret_code_t lcm_verify_ekb(unsigned char *ekb_data, int ekb_size);
tsalwrap_ret_code_t lcm_mgr_icv_initialize1(u_char *icv, int *icv_size_p, u_char *request, u_char *mgid);
tsalwrap_ret_code_t lcm_mgr_icv_initialize2(u_char *icv, int *icv_size_p, u_char *ekb, int ekb_size, u_char *report,
    u_char *ms_structure);
tsalwrap_ret_code_t lcm_mgr_icv_initialize_format_ms2(u_char *icv, int *icv_size_p, u_char *ekb, int ekb_size,
    u_char *report, u_int format_version);
tsalwrap_ret_code_t lcm_mgr_icv_update1(u_char *icv, int *icv_size_p, u_int ekb_version, u_char *ekb, int ekb_size,
    u_char *request, u_char *ms_structure);
tsalwrap_ret_code_t lcm_mgr_icv_update2(u_char *icv, int *icv_size_p, u_int ekb_version, u_char *ekb, int ekb_size,
    u_char *report);
tsalwrap_ret_code_t lcm_mgr_checkout1(drm_session_t *session, u_char *icv, int icv_size, u_char *session_data,
    int *session_size_p, u_int ekb_version, u_char *ekb, size_t ekb_size, void *trkinf, int attr, u_int *cid);
tsalwrap_ret_code_t lcm_mgr_checkout2(u_char *icv, int *icv_size_p, u_char *session_data, int session_size, u_int *cid,
    u_char *key);
tsalwrap_ret_code_t lcm_mgr_checkin1(PdInfo *pdinfo, u_char *icv, int *icv_size_p, u_char *mgid);
tsalwrap_ret_code_t lcm_mgr_checkin2(PdInfo *pdinfo, u_char *icv, int icv_size);
tsalwrap_ret_code_t lcm_mgr_delete_files(u_char *icv, int *icv_size_p, int *fnos, int count);
tsalwrap_ret_code_t lcm_mgr_checkout3(u_int *cid, u_char *mgid, u_char *key, int fno, DRMDataForLCM *drm_data);
tsalwrap_ret_code_t lcm_mgr_checkin3(u_char *mgid, u_char *mac, u_int fno, DRMDataForLCM *drm_data);
tsalwrap_ret_code_t lcm_init_cap_table(unsigned char *table, size_t *table_size, u_char *table_mac);
tsalwrap_ret_code_t lcm_regist_ekb(unsigned char *table, int *table_size, u_char *table_mac,
    const unsigned char *ekb_data, int ekb_size);
tsalwrap_ret_code_t lcm_get_newest_version(unsigned char *table, size_t table_size, u_char *table_mac, u_char cap1,
    u_char cap2, u_int *version_p);

#endif /* PDLCM_H */
