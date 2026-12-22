/*
 * Check-in of tracks from a Net MD recorder (netmd_ci.c): the session of the LCM with the recorder, every track
 * checked in on the recorder, then completed with the LCM and the DRM.
 */
#ifndef NETMD_CI_H
#define NETMD_CI_H

#include <sys/types.h>

#include "tc_types.h"
#include "tc_pd.h"
#include "tsalwrap.h"
#include "pdlcm.h"

tc_result_t netmd_ci(tc_pd_t *pd_p, int ntracks, void *tracks);

#endif /* NETMD_CI_H */
