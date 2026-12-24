/*
 * The progress of a check-out to a Falcon device: it is done by the implementation of the memory card (vmc_co.c).
 */
#include "tc_types.h"
#include "tc_mqt.h"
#include "tc_pd.h"
#include "vmc_co.h"
#include "falcon_co.h"

tc_result_t falcon_checkout_progress(tc_checkout_context_t checkout_context, unsigned int *progress_p)
{
	return vmc_checkout_progress(checkout_context, progress_p);
}
