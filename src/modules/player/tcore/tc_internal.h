/*
 * Internal functions of the OpenMG core used across its files.
 */
#ifndef TC_INTERNAL_H
#define TC_INTERNAL_H

#include <sys/types.h>

#include "tsalwrap.h"
#include "tc_error.h"
#include "tc_ekb_utils.h"
#include "tc_ekbman_utils.h"
#include "tc_error_map.h"
#include "tc_error_map_mqt.h"

/* ri_right_parser.c: the IDs a usage right carries. */
tc_result_t get_service_id(const char *right_p, size_t size, char *service_id_p);
tc_result_t get_leaf_id(const char *right_p, size_t size, char *leaf_id_p);
tc_result_t get_ur_id(const char *right_p, size_t size, char *ur_id_p);

#endif /* TC_INTERNAL_H */
