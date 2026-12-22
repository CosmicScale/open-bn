/*
 * The check-out list of a service (colist_man.c): the security file of the contents checked out to the portable
 * devices, held in DRMDataForLCM.enccont while a check-out or a check-in runs.
 */
#ifndef COLIST_MAN_H
#define COLIST_MAN_H

#include "tsalwrap.h"
#include "tc_types.h"
#include "tc_icvman.h"
#include "pdlcm.h"

tc_result_t get_co_list(DRMDataForLCM *drm_data, tc_icv_handle_t *handle_p);
tc_result_t set_co_list(DRMDataForLCM *drm_data, tc_icv_handle_t handle);
tc_result_t fin_co_list(DRMDataForLCM *drm_data, tc_icv_handle_t handle);

#endif /* COLIST_MAN_H */
