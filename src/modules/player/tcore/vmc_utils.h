/*
 * Steps of the check-out to a Memory Card (VMC) and of the check-in from it (vmc_utils.c): the device information,
 * the authentication, the writing of a track and its cancellation.
 */
#ifndef VMC_UTILS_H
#define VMC_UTILS_H

#include <sys/types.h>

#include "tc_types.h"
#include "tc_pd.h"
#include "pdlcm.h"
#include "../vmc/vmcee/vmcee.h"

struct vmc_checkout_context;
struct vmc_track_name;
struct falcon_track;

/* The header the device keeps in front of the audio data of a track. */
#define VMC_HEADER_SIZE 0x200U

tc_result_t vmc_co_init(struct vmc_checkout_context *context);
tc_result_t vmc_co_auth(struct vmc_checkout_context *context);
tc_result_t vmc_co_send_data_prepare(struct vmc_checkout_context *context, struct vmc_track_name *name,
    VMCFileInfo *vmch);
tc_result_t vmc_co_send_data(struct vmc_checkout_context *context, u_char *data, int *size_p);
tc_result_t vmc_ci_init(tc_pd_t *pd_p, struct falcon_track *track);
tc_result_t vmc_ci_auth(tc_pd_t *pd_p, struct falcon_track *track);
tc_result_t vmc_cancel_vmc_progress(tc_pd_t *pd);

#endif /* VMC_UTILS_H */
