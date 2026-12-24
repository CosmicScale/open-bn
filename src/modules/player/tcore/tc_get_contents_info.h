/*
 * The information on an open MQT file and its tracks (tc_get_contents_info.c).
 */
#ifndef TC_GET_CONTENTS_INFO_H
#define TC_GET_CONTENTS_INFO_H

#include <sys/types.h>

#include "tc_types.h"
#include "tc_mqt.h"

tc_result_t tc_get_mqt_info(tc_mqt_context_t mqt_context, tc_mqt_info_t *mqt_info_p);
tc_result_t tc_get_track_size(tc_mqt_context_t mqt_context, unsigned int track_no, size_t *track_size_p);
tc_result_t tc_get_track_info2(tc_mqt_context_t mqt_context, unsigned int track_no, tc_mqt_track_info2_t *track_info_p);
tc_result_t tc_get_audio_info2(tc_mqt_context_t mqt_context, unsigned int track_no, tc_audio_info_t *audio_info_p);
tc_result_t tc_get_track_info(tc_mqt_context_t mqt_context, unsigned int track_no, tc_mqt_track_info_t *track_info_p);
tc_result_t tc_get_audio_info(tc_mqt_context_t mqt_context, unsigned int track_no, tc_at3_info_t *at3_info_p);
tc_result_t tc_get_ntracks(tc_mqt_context_t mqt_context, unsigned int *ntracks_p);

#endif /* TC_GET_CONTENTS_INFO_H */
