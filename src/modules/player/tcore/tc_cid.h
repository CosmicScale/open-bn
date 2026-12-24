/*
 * The content ID of an MQT track.
 */
#ifndef TC_CID_H
#define TC_CID_H

#include "tc_types.h"

typedef char tc_cid_t[8];

/* track_context.c */
tc_result_t get_track_cid(tc_mqt_context_t mqt_context, unsigned int track_no, tc_cid_t cid);

#endif /* TC_CID_H */
