/*
 * The parser of the usage rights of the right interpreter (ri): decoding of a usage right and of the IDs it carries.
 */
#ifndef RI_RIGHT_PARSER_H
#define RI_RIGHT_PARSER_H

#include "tc_types.h"
#include "asn_ur.h"
#include "asn_x509.h"

/* The memory a decoded usage right was allocated from, released with it. */
typedef void *tc_snacc_context_t;

/* ri_right_parser.c */
tc_result_t ri_parse_usage_right(const char *ur_buf, size_t ur_size, UsageRightWrapping *ur_p,
    tc_snacc_context_t *snacc_context_p);
void ri_free_usage_right(UsageRightWrapping *ur_p, tc_snacc_context_t snacc_context);
tc_bool_t ri_get_service_id(const UsageRightWrapping *ur_p, char *service_id_p);

#endif /* RI_RIGHT_PARSER_H */
