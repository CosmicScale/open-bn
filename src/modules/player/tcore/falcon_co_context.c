/*
 * The context of a check-out to a Falcon device: it is the context of the memory card (vmc_co_context.c).
 */
#include "tc_types.h"
#include "tc_mqt.h"
#include "tc_pd.h"
#include "vmc_co_context.h"
#include "falcon_co_context.h"

tc_result_t falcon_checkout_init_context(tc_mqt_context_t mqt_context, unsigned int track_no, char *ur_path,
    tc_pd_t *pd_p, void *track_name_p, tc_checkout_context_t *checkout_context_p, unsigned int *total_p)
{
	return vmc_checkout_init_context(mqt_context, track_no, ur_path, pd_p, track_name_p, checkout_context_p,
	    total_p);
}

tc_result_t falcon_checkout_get_checkout_info(tc_checkout_context_t checkout_context, void *checkout_info_p)
{
	return vmc_checkout_get_checkout_info(checkout_context, checkout_info_p);
}

tc_result_t falcon_checkout_fin_context(tc_checkout_context_t checkout_context, void *checkout_info_p, void *id_p)
{
	return vmc_checkout_fin_context(checkout_context, checkout_info_p, id_p);
}
