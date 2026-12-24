/*
 * Opening and closing of an MQT file: the MQT context of the core (tc_init_context.c). tc_init_mqt_context() and
 * tc_fin_mqt_context() are declared with the context in tc_mqt.h.
 */
#ifndef TC_INIT_CONTEXT_H
#define TC_INIT_CONTEXT_H

#include <sys/types.h>

#include "tc_types.h"
#include "tc_mqt.h"
#include "mf_api.h"
#include "mf_wrap.h"

tc_result_t init_mqt_context(tc_mqt_context_t mqt_context);

#endif /* TC_INIT_CONTEXT_H */
