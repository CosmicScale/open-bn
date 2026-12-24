/*
 * The EKB files of a MagicGate memory stick and the device SAL of the core (tc_mgekb_file.c).
 */
#ifndef TC_MGEKB_FILE_H
#define TC_MGEKB_FILE_H

#include <sys/types.h>

#include "tc_misc.h"
#include "tc_types.h"

/* The EKB files of one memory stick. */
typedef struct {
	/* 0x00 */ int reserved;
	/* 0x04 */ int unit; /* the unit of the memory stick for the tc_ms_*() calls */
} tc_mgms_ekb_t;

extern const u_int cnMaxEKBFileSize;

tc_bool_t verify_device_sal(u_char *sal, int size, tc_bool_t check_crc, u_int *version, u_int *algorithm);
tc_result_t getDeviceSal(u_char *sal, int *size);
tc_result_t getDeviceSalRawVersion(u_int *raw_version);
void tc_mgms_ekb_create(tc_mgms_ekb_t *ekb, int unit, int reserved);
tc_result_t tc_mgms_registEKB(u_int ekb_version, u_char *ekb, size_t size);
tc_bool_t tc_mgms_ekb_increment(u_char *ekb, size_t size);
tc_bool_t tc_mgms_ekb_decrement(u_char *ekb, size_t size);
tc_bool_t tc_mgms_ekb_changeICVVersion(u_int new_version, u_char *new_ekb, size_t new_size, u_int old_version,
    u_char *old_ekb, size_t old_size);
tc_result_t tc_mgms_getInitialEKB(u_int ekb_version, tc_bool_t icv_link, u_char **ekb, int *size);
tc_bool_t tc_mgms_ekb_setICVLink(u_char *ekb, size_t size);
tc_bool_t tc_mgms_ekb_resetICVLink(u_char *ekb, size_t size);
tc_result_t tc_mgms_registDeviceSAL(u_char *sal, int size);

#endif /* TC_MGEKB_FILE_H */
