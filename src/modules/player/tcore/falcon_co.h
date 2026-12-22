/*
 * The progress of a check-out to a Falcon device (falcon_co.c).
 */
#ifndef FALCON_CO_H
#define FALCON_CO_H

#include "tc_types.h"
#include "tc_mqt.h"
#include "tc_pd.h"

tc_result_t falcon_checkout_progress(tc_checkout_context_t checkout_context, unsigned int *progress_p);

#endif /* FALCON_CO_H */
