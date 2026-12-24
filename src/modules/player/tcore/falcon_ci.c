/*
 * The check-in from a Falcon device: it is done by the implementation of the memory card (vmc_ci.c).
 */
#include "tc_types.h"
#include "tc_mqt.h"
#include "tc_pd.h"
#include "vmc_ci.h"
#include "falcon_ci.h"

tc_result_t falcon_ci(tc_pd_t *pd_p, int ntracks, void *tracks)
{
	return vmc_ci(pd_p, ntracks, tracks);
}
