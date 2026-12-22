/*
 * The files of the EKBs in the security directory (tc_ekbman_utils.c): the EKB of each version, the capability
 * table, its MAC and the device SAL.
 */
#ifndef TC_EKBMAN_UTILS_H
#define TC_EKBMAN_UTILS_H

#include <sys/types.h>

#include "tc_error.h"
#include "tc_icvman.h"

tc_result_t get_capability_table(unsigned char *table, size_t *table_size, u_char *table_mac);
tc_result_t load_ekb_file(u_int ekb_version, unsigned char *ekb, size_t *ekb_size);
tc_result_t load_device_sal_file(unsigned char *device_sal, size_t *device_sal_size);
tc_result_t save_ekb_captbl_file(unsigned char *table, size_t table_size);
tc_result_t save_ekb_captbl_mac_file(u_char *table_mac, size_t table_mac_size);
tc_result_t save_device_sal_file(const unsigned char *device_sal, size_t device_sal_size);
tc_result_t save_ekb_file_first(u_int ekb_version, const unsigned char *ekb, size_t ekb_size);
tc_result_t save_ekb_captbl_file_first(unsigned char *table, size_t table_size);
tc_result_t save_ekb_captbl_mac_file_first(u_char *table_mac, size_t table_mac_size);
tc_result_t save_device_sal_file_first(const unsigned char *device_sal, size_t device_sal_size);

#endif /* TC_EKBMAN_UTILS_H */
