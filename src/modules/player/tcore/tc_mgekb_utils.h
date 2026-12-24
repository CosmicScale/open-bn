/*
 * The EKB files and the device SAL file of a MagicGate memory stick (tc_mgekb_utils.c).
 */
#ifndef TC_MGEKB_UTILS_H
#define TC_MGEKB_UTILS_H

#include <sys/types.h>

#include "tc_types.h"
#include "tc_mgekb_file.h"
#include "tc_ms_directory.h"
#include "tc_ms_file.h"
#include "tc_ms_file_io.h"

tc_result_t tc_mgms_ekb_getImage(tc_mgms_ekb_t *mgms, u_int ekb_version, u_char *ekb, int *size);
tc_result_t tc_mgms_ekb_setImage(tc_mgms_ekb_t *mgms, u_int ekb_version, u_char *ekb, int *size);
tc_result_t tc_mgms_ekb_delete(tc_mgms_ekb_t *mgms, u_int ekb_version);
tc_result_t tc_mgms_ekb_setfile(tc_mgms_ekb_t *mgms, u_int ekb_version, u_char *ekb, int *size);
tc_result_t tc_mgms_ekb_resetfile(tc_mgms_ekb_t *mgms, u_int ekb_version, u_char *ekb, int *size);
tc_result_t tc_mgms_ekb_read_salfile(tc_mgms_ekb_t *mgms);
tc_result_t tc_mgms_ekb_write_salfile(tc_mgms_ekb_t *mgms);

#endif /* TC_MGEKB_UTILS_H */
