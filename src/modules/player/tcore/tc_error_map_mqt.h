/*
 * The results of the MQT library mapped to the results of the core (tc_error_map_mqt.c).
 */
#ifndef TC_ERROR_MAP_MQT_H
#define TC_ERROR_MAP_MQT_H

#include "tc_error.h"
#include "qt/mqt_types.h"

tc_result_t tc_error_map_mqt(mqt_ret_t mqt_ret, char *func_name);

#endif /* TC_ERROR_MAP_MQT_H */
