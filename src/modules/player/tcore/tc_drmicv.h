/*
 * The integrity check values made and verified by the SAL for the ICV manager (tc_drmicv.c).
 */
#ifndef TC_DRMICV_H
#define TC_DRMICV_H

#include <sys/types.h>

#include "tsalwrap.h"
#include "tc_icvman.h"

tc_icvman_result_t tc_drm_icv_make(u_char *data, int data_size, int type, u_char *icv, int *icv_size);
tc_icvman_result_t tc_drm_icv_verify(u_char *data, int data_size, int type, u_char *icv, int *icv_size);

#endif /* TC_DRMICV_H */
