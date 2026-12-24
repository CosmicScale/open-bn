/*
 * The integrity check values (ICV) of the security files and the DRM file table, as the core
 * manages them.
 */
#ifndef TC_ICVMAN_H
#define TC_ICVMAN_H

#include <sys/types.h>

#include "drm_file_table.h"

typedef enum {
	TC_ICVMAN_OK = 0,
	TC_ICVMAN_ERR_ICV = -100,
	TC_ICVMAN_ERR_FILE_IO = -99,
	TC_ICVMAN_ERR_OPEN_BUSY = -98,
	TC_ICVMAN_ERR_OUT_OF_MEM = -97,
	TC_ICVMAN_ERR_SAL_MISC = -96
} tc_icvman_result_t;

typedef struct tc_drm_table_handle *tc_drm_table_handle_t;
typedef struct tc_icv_handle *tc_icv_handle_t;

/* The system directory and the hidden core directory the security files are kept in. */
#define ICV_SYSTEM_DIR "/opt1/MusicCh/openmg/etc/t/"
#define ICV_CORE_DIR "/opt1/MusicCh/openmg/lib/.core/"

/* The copies of one security file (main, backup, core) and the size of the buffer of each path. */
#define ICV_PATH_COUNT 3
#define ICV_PATH_MAX 1024

/* tc_icvman.c */
tc_icvman_result_t init_drm_table_for_reg(drm_file_table_t *ftable, tc_drm_table_handle_t *handle);
tc_icvman_result_t init_drm_table(drm_file_table_t *ftable, tc_drm_table_handle_t *handle, int readonly);
tc_icvman_result_t fin_drm_table(tc_drm_table_handle_t handle, drm_file_table_t *ftable);
tc_icvman_result_t open_icv(char *sp_id, int type, tc_icv_handle_t *handle_p);
tc_icvman_result_t get_icv_size(tc_icv_handle_t handle, int *size_p);
tc_icvman_result_t load_icv(tc_icv_handle_t handle, u_char *data, int *size_p);
tc_icvman_result_t save_icv(tc_icv_handle_t handle, u_char *data, int size);
tc_icvman_result_t close_icv(tc_icv_handle_t handle);
tc_icvman_result_t open_colist(u_char *sp_id, tc_icv_handle_t *handle_p);
tc_icvman_result_t get_colist_size(tc_icv_handle_t handle, int *size_p);
tc_icvman_result_t load_colist(tc_icv_handle_t handle, u_char *data, int *size_p);
tc_icvman_result_t save_colist(tc_icv_handle_t handle, u_char *data, int size);
tc_icvman_result_t close_colist(tc_icv_handle_t handle);
tc_icvman_result_t open_ekb(u_int ekb_version, tc_icv_handle_t *handle);
tc_icvman_result_t open_ekb_captbl(tc_icv_handle_t *handle);
tc_icvman_result_t open_ekb_captbl_mac(tc_icv_handle_t *handle);
tc_icvman_result_t open_ekb_devsal(tc_icv_handle_t *handle);
tc_icvman_result_t get_ekb_size(tc_icv_handle_t handle, size_t *size);
tc_icvman_result_t load_ekb(tc_icv_handle_t handle, char *data, size_t *size);
tc_icvman_result_t save_ekb(tc_icv_handle_t handle, char *data, size_t size);
tc_icvman_result_t close_ekb(tc_icv_handle_t handle);
tc_icvman_result_t tc_icv_mkdir(void);

/* tc_icvman_sub.c */
void make_paths_smd(u_char id, char paths[ICV_PATH_COUNT][ICV_PATH_MAX]);
void make_paths_icv(u_char id, char paths[ICV_PATH_COUNT][ICV_PATH_MAX]);
void make_paths_colist(u_char id, char paths[ICV_PATH_COUNT][ICV_PATH_MAX]);
void make_paths_ustat(u_char *id, char paths[ICV_PATH_COUNT][ICV_PATH_MAX]);
void make_paths_dnk(u_char *id, char paths[ICV_PATH_COUNT][ICV_PATH_MAX]);
void make_paths_cert_node(u_char *id, char paths[ICV_PATH_COUNT][ICV_PATH_MAX]);
void make_paths_cert_sp(u_char *id, char paths[ICV_PATH_COUNT][ICV_PATH_MAX]);
void make_paths_ekb(u_char *id, char paths[ICV_PATH_COUNT][ICV_PATH_MAX]);

/* The format the ICV manager logs a failing result and its line with. */
#define TC_ICVMAN_RESULT_LOG_FORMAT "%s tc_icvman_result_t = [%d] line = [%d]"

#endif /* TC_ICVMAN_H */
