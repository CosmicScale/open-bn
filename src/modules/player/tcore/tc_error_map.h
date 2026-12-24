/*
 * The results of the SAL library mapped to the results of the core (tc_error_map.c).
 */
#ifndef TC_ERROR_MAP_H
#define TC_ERROR_MAP_H

#include "tsalwrap.h"
#include "tc_error.h"

tc_result_t tc_error_map(tsalwrap_ret_code_t sal_result, char *func_name);

#endif /* TC_ERROR_MAP_H */
