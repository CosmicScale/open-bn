/*
 * The DRM side of a check-out or a check-in to a portable device (pd_drm.c): the usage right, the DRM context of
 * its service and the check-out list in DRMDataForLCM, the content key for the device and the completion.
 */
#ifndef PD_DRM_H
#define PD_DRM_H

#include <sys/types.h>

#include "tsalwrap.h"
#include "tc_types.h"
#include "tc_icvman.h"
#include "pdlcm.h"

tc_result_t pd_drm_init(char *ur_path, u_char *cid, DRMDataForLCM *drm_data, tc_icv_handle_t *colist_handle_p);
tc_result_t pd_drm_complete(int domain_id, DRMDataForLCM *drm_data, tc_icv_handle_t colist_handle);
tc_result_t pd_drm_fin(DRMDataForLCM *drm_data, tc_icv_handle_t colist_handle);
tc_result_t pd_get_encck(int domain_id, DRMDataForLCM *drm_data);

#endif /* PD_DRM_H */
