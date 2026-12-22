/*
 * The right interpreter (ri) of the OpenMG core: evaluation of the rules of the usage rights and extraction of the
 * parameters the SAL works with. The parser of the usage rights is in ri_right_parser.h.
 */
#ifndef RI_H
#define RI_H

#include "tc_types.h"
#include "asn_ur.h"
#include "tsalwrap.h"
#include "tsalwrap_drm.h"

/* ri_mqt_params.c */
tc_bool_t get_mqt_secinfo(tc_mqt_context_t mqt_context, unsigned int track_no, char *secinfo_p, size_t *size_p);
tc_result_t ri_extract_content_params(int cfd, off_t track_offset, rule_params_set_t *param_buf, off_t *param_offset);

/* ri_right_params.c */
tc_result_t ri_extract_right_params(AssocList *invariables, rule_params_set_t *param_set_p, off_t *offset_p);
tc_bool_t ri_extract_right_info(UsageRightWrapping *ur_p, tc_right_status_t *right_status_p);

/* ri_right_rule.c */
tc_bool_t ri_evaluate_rule(u_char *p_cond, size_t cond_siz, rule_params_set_t *p_rps);

/* ri_status_params.c */
tc_result_t ri_query_status(char *service_id, char *ur_data, size_t ur_size, status_output_t **status_p,
    size_t *status_size_p);
tc_bool_t ri_extract_status_info(const status_output_t *status_p, const void *content_id,
    tc_right_status_t *right_status);

/* ri_utils.c */
tc_bool_t ri_decode_time(const GeneralizedTime *generalized_time_p, time_t *time_p);

#endif /* RI_H */
