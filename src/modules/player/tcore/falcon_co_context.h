/*
 * The context of a check-out to a Falcon device (falcon_co_context.c).
 */
#ifndef FALCON_CO_CONTEXT_H
#define FALCON_CO_CONTEXT_H

#include "tc_types.h"
#include "tc_mqt.h"
#include "tc_pd.h"

tc_result_t falcon_checkout_init_context(tc_mqt_context_t mqt_context, unsigned int track_no, char *ur_path,
    tc_pd_t *pd_p, void *track_name_p, tc_checkout_context_t *checkout_context_p, unsigned int *total_p);
tc_result_t falcon_checkout_get_checkout_info(tc_checkout_context_t checkout_context, void *checkout_info_p);
tc_result_t falcon_checkout_fin_context(tc_checkout_context_t checkout_context, void *checkout_info_p, void *id_p);

#endif /* FALCON_CO_CONTEXT_H */
