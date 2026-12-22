/*
 * Loading of the DRM file table of a service with the results of the core (tc_init_drm_table_wrapper.c).
 */
#ifndef TC_INIT_DRM_TABLE_WRAPPER_H
#define TC_INIT_DRM_TABLE_WRAPPER_H

#include "tsalwrap.h"
#include "tc_types.h"
#include "tc_icvman.h"

tc_result_t tc_init_drm_table_wrap(drm_file_table_t *ftable, tc_drm_table_handle_t *handle, int flag);

#endif /* TC_INIT_DRM_TABLE_WRAPPER_H */
