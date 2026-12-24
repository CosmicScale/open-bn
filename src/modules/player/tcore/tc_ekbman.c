/*
 * The EKBs of the core: their versions, the saved EKB of each version and the capability table the licence
 * compliance module builds from them, and the local EKB of a leaf.
 */
#include <sys/types.h>

#include "tsalwrap.h"
#include "tc_types.h"
#include "tc_log.h"
#include "tc_internal.h"
#include "tc_icvman.h"
#include "pdlcm.h"
#include "tc_ekb_utils.h"
#include "tc_ekbman_utils.h"
#include "tc_ekbman.h"

/* The largest EKB the local EKB of a leaf is built from. */
#define EKB_IMAGE_SIZE 4096

/* Returns the version of the EKB a local EKB was built from. */
u_int tc_ekb_get_local_ekb_version(u_char *lekb)
{
	return BE_Read4(lekb + 8);
}

/* Returns the version of an EKB as an MSA file carries it. */
u_int tc_ekb_get_msa_ekb_version(u_char *ekb)
{
	return BE_Read4(ekb);
}

/*
 * Tells whether the EKB of version ekb_version is saved and not empty. The file is closed again on every failure,
 * a failed close included.
 */
tc_bool_t tc_ekb_isExist(u_int ekb_version)
{
	tc_icv_handle_t handle;
	size_t size;

	if (open_ekb(ekb_version, &handle) != TC_ICVMAN_OK) {
		return TC_FALSE;
	}
	if (get_ekb_size(handle, &size) != TC_ICVMAN_OK || size == 0 || close_ekb(handle) != TC_ICVMAN_OK) {
		goto error;
	}
	return TC_TRUE;

error:
	close_ekb(handle);
	return TC_FALSE;
}

/*
 * Asks the licence compliance module, from the capability table, for the newest EKB version that has the
 * capabilities cap1 and cap2 (*version_p). Returns TC_OK or the result of the step that failed, logged with the
 * line.
 */
tc_result_t tc_ekb_getNewestVersion(u_char cap1, u_char cap2, u_int *version_p)
{
	unsigned char table[512];
	u_char table_mac[8];
	size_t table_size = sizeof(table);
	tc_result_t result;
	int line;

	if ((result = get_capability_table(table, &table_size, table_mac)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	if ((result = tc_error_map(lcm_get_newest_version(table, table_size, table_mac, cap1, cap2, version_p), 0))
	    != TC_OK) {
		line = __LINE__;
		goto error;
	}
	return TC_OK;

error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/*
 * Registers an EKB (ekb_size bytes) with the licence compliance module, which adds it to the capability table,
 * and saves the table and its MAC again. Returns TC_OK or the result of the step that failed, logged with the
 * line.
 */
static tc_result_t registEkb(unsigned char *ekb, int ekb_size)
{
	unsigned char table[512];
	u_char table_mac[8];
	size_t table_size = sizeof(table);
	tc_result_t result;
	int line;

	if ((result = get_capability_table(table, &table_size, table_mac)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	if ((result = tc_error_map(lcm_regist_ekb(table, (int *)&table_size, table_mac, ekb, ekb_size), 0)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	if ((result = save_ekb_captbl_file(table, table_size)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	if ((result = save_ekb_captbl_mac_file(table_mac, sizeof(table_mac))) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	return TC_OK;

error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/*
 * Loads the saved EKB of version ekb_version into ekb (*size bytes, updated to the size of the EKB). Returns
 * TC_OK or TC_ERR_EKB, logged with the line.
 */
tc_result_t tc_ekb_getImage(u_int ekb_version, unsigned char *ekb, size_t *size)
{
	int line;

	if (!tc_ekb_isExist(ekb_version)) {
		line = __LINE__;
		goto error;
	}
	if (load_ekb_file(ekb_version, ekb, size) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	return TC_OK;

error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_EKB, line);
	return TC_ERR_EKB;
}

/*
 * Builds in lekb (*lekb_size bytes, updated to the size used) the local EKB of the leaf leaf_id from the saved EKB
 * of version ekb_version. Returns TC_OK or the result of the step that failed, logged with the line.
 */
tc_result_t tc_ekb_getLocalImage(u_int ekb_version, char *leaf_id, u_char *lekb, int *lekb_size)
{
	unsigned char ekb[EKB_IMAGE_SIZE];
	size_t ekb_size = sizeof(ekb);
	tc_result_t result;
	int line;

	if ((result = tc_ekb_getImage(ekb_version, ekb, &ekb_size)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	if ((result = tc_get_local_ekb(lekb, lekb_size, ekb, ekb_size, leaf_id, 0)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	return TC_OK;

error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/* Saves and registers an EKB (ekb_size bytes) under the version it carries. */
tc_result_t tc_ekb_setImage(unsigned char *ekb, int ekb_size)
{
	return tc_ekb_setImageWithVersion(tc_ekb_get_msa_ekb_version(ekb), ekb, ekb_size);
}

/*
 * Saves an EKB (ekb_size bytes) under the version ekb_version, once the licence compliance module has verified
 * it, and registers it in the capability table; an EKB already saved is kept. Returns TC_OK or the result of the
 * step that failed, logged with the line.
 */
tc_result_t tc_ekb_setImageWithVersion(u_int ekb_version, unsigned char *ekb, int ekb_size)
{
	tc_result_t result;
	int line;

	if (tc_ekb_isExist(ekb_version) == TC_TRUE) {
		return TC_OK;
	}
	if ((result = tc_error_map(lcm_verify_ekb(ekb, ekb_size), 0)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	if ((result = save_ekb_file_first(ekb_version, ekb, ekb_size)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	if ((result = registEkb(ekb, ekb_size)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	return TC_OK;

error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}
