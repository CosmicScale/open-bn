/*
 * Check-out of a track to a Net MD recorder (netmd_co.c): the session of the LCM with the recorder, the track sent
 * block by block, and the end of the check-out with its title.
 */
#ifndef NETMD_CO_H
#define NETMD_CO_H

#include <sys/types.h>

#include "tc_types.h"
#include "tc_icvman.h"
#include "tc_pd.h"
#include "tsalwrap.h"
#include "pdlcm.h"
#include "netmd_co_context.h"
#include "../nwwm/nwwmee/AVC.h"

tc_result_t netmd_co_init(netmd_co_data_t *data);
tc_result_t netmd_checkout_progress(tc_checkout_context_t checkout_context, unsigned int *progress_p);
tc_result_t netmd_complete_checkout(netmd_co_data_t *data, tc_icv_handle_t colist_handle);
tc_result_t netmd_co_fin(netmd_checkout_context_t *context, void *checkout_info_p, u_int *id_p);

#endif /* NETMD_CO_H */
