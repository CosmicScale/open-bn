/*
 * Status of the usage right of an MQT track, and whether a usage right belongs to a track.
 */
#ifndef TC_RIGHT_STATUS_H
#define TC_RIGHT_STATUS_H

#include "tc_types.h"

tc_result_t tc_get_right_status_by_context(tc_mqt_context_t mqt_context, unsigned int track_no, const char *ur_path,
    tc_right_status_t *right_status_p);
tc_result_t tc_get_right_status_by_path(const char *mqt_path, unsigned int track_no, const char *ur_path,
    tc_right_status_t *right_status_p);
tc_result_t tc_right_match_by_context(tc_mqt_context_t mqt_context, unsigned int track_no, const char *ur_path,
    tc_bool_t *match_flag_p);
tc_result_t tc_right_match_by_path(const char *mqt_path, unsigned int track_no, const char *ur_path,
    tc_bool_t *match_flag_p);

#endif /* TC_RIGHT_STATUS_H */
