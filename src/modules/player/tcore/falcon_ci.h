/*
 * The check-in from a Falcon device (falcon_ci.c).
 */
#ifndef FALCON_CI_H
#define FALCON_CI_H

#include "tc_types.h"
#include "tc_mqt.h"
#include "tc_pd.h"

tc_result_t falcon_ci(tc_pd_t *pd_p, int ntracks, void *tracks);

#endif /* FALCON_CI_H */
