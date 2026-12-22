/*
 * Check-out of a track to a Memory Stick Walkman (mswm_co.c): the MSA file written to the memory stick, block by
 * block, and the end of the check-out with the LCM and the DRM.
 */
#ifndef MSWM_CO_H
#define MSWM_CO_H

#include <sys/types.h>

#include "tc_types.h"
#include "tc_pd.h"
#include "tsalwrap.h"
#include "pdlcm.h"
#include "mgrms.h"
#include "mswm_co_context.h"

/* The track information is at this offset of the header of an MSA file (mswm_trkinf_t). */
#define MSWM_MSA_TRKINF_OFFSET 800

/* The EKB handed to the LCM with the check-out of a track. */
extern u_char lcm_ekb[4096];

tc_result_t mswm_co_init(mswm_co_data_t *data, void *track_name_p);
tc_result_t mswm_checkout_progress(tc_checkout_context_t checkout_context, unsigned int *progress_p);
tc_result_t mswm_co_fin(mswm_checkout_context_t *context, void *checkout_info_p, u_int *id_p);

#endif /* MSWM_CO_H */
