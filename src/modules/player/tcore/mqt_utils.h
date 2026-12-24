/*
 * The security information of an MQT file (its blocks, the EKB among them) and the check of a track for the
 * portable devices.
 */
#ifndef MQT_UTILS_H
#define MQT_UTILS_H

#include <sys/types.h>

#include "tc_types.h"
#include "tc_mqt.h"

tc_result_t tc_convert_secinfo(u_char *in_secinfo, int in_secinfo_size, u_char *out_secinfo, int *out_secinfo_size,
    u_char *ur_data, int ur_size);
void tc_get_mqt_ekb(u_char *secinfo, int secinfo_size, u_char *ekb, int *ekb_size);
tc_result_t check_mqt(tc_mqt_context_t mqt_context, unsigned int track_no);

#endif /* MQT_UTILS_H */
