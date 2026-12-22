/*
 * Initialization and shutdown of the OpenMG core (tc_init.c): the SAL, the DRM, the ICV and the LCM, each from its
 * OCM.
 */
#ifndef TC_INIT_H
#define TC_INIT_H

#include <sys/types.h>

#include "tsalwrap.h"
#include "pdlcm.h"
#include "tsalwrap_drm.h"
#include "tc_types.h"

tc_result_t tc_init(void);
tc_result_t tc_fin(void);

#endif /* TC_INIT_H */
