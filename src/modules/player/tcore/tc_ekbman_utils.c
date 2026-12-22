/*
 * The files of the EKBs in the security directory: the EKB of each version, the capability table, its MAC and the
 * device SAL, loaded and saved through the ICV manager.
 */
#include <sys/types.h>

#include "tsalwrap.h"
#include "tc_types.h"
#include "tc_log.h"
#include "tc_icvman.h"
#include "tc_ekbman_utils.h"

/* The files io_ekb_file_common() opens. */
#define EKB_FILE_EKB 0        /* the EKB of one version */
#define EKB_FILE_CAPTBL 1     /* the capability table */
#define EKB_FILE_CAPTBL_MAC 2 /* the MAC of the capability table */
#define EKB_FILE_DEVSAL 3     /* the device SAL */

/* What io_ekb_file_common() does with the file. */
#define EKB_FILE_SAVE 0
#define EKB_FILE_LOAD 1

/*
 * Loads the open EKB file handle into data (*size bytes, updated to the size of the file); if must_exist, an empty
 * file is an error. Returns TC_OK, TC_ERR_OUT_OF_MEM or TC_ERR_SYSTEM_DATA, logged with the line.
 */
static tc_result_t load_ekb_file_common(tc_icv_handle_t handle, unsigned char *data, size_t *size, tc_bool_t must_exist)
{
	size_t file_size;
	tc_icvman_result_t ret;
	tc_result_t result;
	int line;

	if (get_ekb_size(handle, &file_size) != TC_ICVMAN_OK) {
		result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto error;
	}
	if (must_exist == TC_TRUE && file_size == 0) {
		result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto error;
	}
	if ((ret = load_ekb(handle, (char *)data, size)) != TC_ICVMAN_OK) {
		if (ret == TC_ICVMAN_ERR_OUT_OF_MEM) {
			result = TC_ERR_OUT_OF_MEM;
		} else {
			result = TC_ERR_SYSTEM_DATA;
		}
		line = __LINE__;
		goto error;
	}
	return TC_OK;

error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/*
 * Saves data (size bytes) to the open EKB file handle; unless must_exist, a file that is not empty is kept and is
 * an error. Returns TC_OK, TC_ERR_OUT_OF_MEM or TC_ERR_SYSTEM_DATA, logged with the line.
 */
static tc_result_t save_ekb_file_common(tc_icv_handle_t handle, unsigned char *data, size_t size, tc_bool_t must_exist)
{
	size_t file_size;
	tc_icvman_result_t ret;
	tc_result_t result;
	int line;

	if (get_ekb_size(handle, &file_size) != TC_ICVMAN_OK) {
		result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto error;
	}
	if (must_exist == TC_FALSE && file_size != 0) {
		result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto error;
	}
	if ((ret = save_ekb(handle, (char *)data, size)) != TC_ICVMAN_OK) {
		if (ret == TC_ICVMAN_ERR_OUT_OF_MEM) {
			result = TC_ERR_OUT_OF_MEM;
		} else {
			result = TC_ERR_SYSTEM_DATA;
		}
		line = __LINE__;
		goto error;
	}
	return TC_OK;

error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/*
 * Opens the EKB file of the kind type (for an EKB, the one of version ekb_version), saves data to it or loads it
 * into data as mode says (size: the size of data, or where the size of the file goes) and closes it. Returns
 * TC_OK, TC_ERR_OUT_OF_MEM or TC_ERR_SYSTEM_DATA, logged with the line.
 */
static tc_result_t io_ekb_file_common(u_int ekb_version, unsigned char *data, size_t *size, int type, int mode,
    tc_bool_t must_exist)
{
	tc_icv_handle_t handle;
	tc_icvman_result_t ret;
	tc_result_t result;
	int line;

	if (type == EKB_FILE_EKB) {
		ret = open_ekb(ekb_version, &handle);
	} else if (type == EKB_FILE_CAPTBL) {
		ret = open_ekb_captbl(&handle);
	} else if (type == EKB_FILE_CAPTBL_MAC) {
		ret = open_ekb_captbl_mac(&handle);
	} else if (type == EKB_FILE_DEVSAL) {
		ret = open_ekb_devsal(&handle);
	} else {
		ret = TC_ICVMAN_ERR_ICV;
	}
	if (ret != TC_ICVMAN_OK) {
		if (ret == TC_ICVMAN_ERR_OUT_OF_MEM) {
			result = TC_ERR_OUT_OF_MEM;
			line = __LINE__;
		} else if (ret == TC_ICVMAN_ERR_OPEN_BUSY) {
			result = TC_ERR_SYSTEM_DATA;
			line = __LINE__;
		} else {
			result = TC_ERR_SYSTEM_DATA;
			line = __LINE__;
		}
		goto error;
	}

	if (mode == EKB_FILE_SAVE) {
		if ((result = save_ekb_file_common(handle, data, *size, must_exist)) != TC_OK) {
			line = __LINE__;
			goto close;
		}
	} else if (mode == EKB_FILE_LOAD) {
		if ((result = load_ekb_file_common(handle, data, size, must_exist)) != TC_OK) {
			line = __LINE__;
			goto close;
		}
	}
	if (close_ekb(handle) != TC_ICVMAN_OK) {
		result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto close;
	}
	return TC_OK;

close:
	close_ekb(handle);
error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/*
 * Loads the capability table (*table_size bytes, updated to its size) and its MAC. Returns TC_OK or the result of
 * the step that failed, logged with the line.
 */
tc_result_t get_capability_table(unsigned char *table, size_t *table_size, u_char *table_mac)
{
	size_t table_mac_size;
	tc_result_t result;
	int line;

	if ((result = io_ekb_file_common(0, table, table_size, EKB_FILE_CAPTBL, EKB_FILE_LOAD, TC_TRUE)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	if ((result = io_ekb_file_common(0, table_mac, &table_mac_size, EKB_FILE_CAPTBL_MAC, EKB_FILE_LOAD, TC_TRUE))
	    != TC_OK) {
		line = __LINE__;
		goto error;
	}
	return TC_OK;

error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/* Loads the EKB of version ekb_version (*ekb_size bytes, updated to its size). */
tc_result_t load_ekb_file(u_int ekb_version, unsigned char *ekb, size_t *ekb_size)
{
	tc_result_t result;

	if ((result = io_ekb_file_common(ekb_version, ekb, ekb_size, EKB_FILE_EKB, EKB_FILE_LOAD, TC_TRUE)) != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	return TC_OK;
}

/* Loads the device SAL (*device_sal_size bytes, updated to its size). */
tc_result_t load_device_sal_file(unsigned char *device_sal, size_t *device_sal_size)
{
	tc_result_t result;

	if ((result = io_ekb_file_common(0, device_sal, device_sal_size, EKB_FILE_DEVSAL, EKB_FILE_LOAD, TC_TRUE))
	    != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	return TC_OK;
}

/* Saves the capability table (table_size bytes) over the one saved before. */
tc_result_t save_ekb_captbl_file(unsigned char *table, size_t table_size)
{
	tc_result_t result;

	if ((result = io_ekb_file_common(0, table, &table_size, EKB_FILE_CAPTBL, EKB_FILE_SAVE, TC_TRUE)) != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	return TC_OK;
}

/* Saves the MAC of the capability table (table_mac_size bytes) over the one saved before. */
tc_result_t save_ekb_captbl_mac_file(u_char *table_mac, size_t table_mac_size)
{
	tc_result_t result;

	if ((result = io_ekb_file_common(0, table_mac, &table_mac_size, EKB_FILE_CAPTBL_MAC, EKB_FILE_SAVE, TC_TRUE))
	    != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	return TC_OK;
}

/* Saves the device SAL (device_sal_size bytes) over the one saved before. */
tc_result_t save_device_sal_file(const unsigned char *device_sal, size_t device_sal_size)
{
	tc_result_t result;

	if ((result = io_ekb_file_common(0, (unsigned char *)device_sal, &device_sal_size, EKB_FILE_DEVSAL,
	         EKB_FILE_SAVE, TC_TRUE))
	    != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	return TC_OK;
}

/* Saves the EKB of version ekb_version (ekb_size bytes), unless it is saved already. */
tc_result_t save_ekb_file_first(u_int ekb_version, const unsigned char *ekb, size_t ekb_size)
{
	tc_result_t result;

	if ((result = io_ekb_file_common(ekb_version, (unsigned char *)ekb, &ekb_size, EKB_FILE_EKB, EKB_FILE_SAVE,
	         TC_FALSE))
	    != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	return TC_OK;
}

/* Saves the capability table (table_size bytes), unless it is saved already. */
tc_result_t save_ekb_captbl_file_first(unsigned char *table, size_t table_size)
{
	tc_result_t result;

	if ((result = io_ekb_file_common(0, table, &table_size, EKB_FILE_CAPTBL, EKB_FILE_SAVE, TC_FALSE)) != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	return TC_OK;
}

/* Saves the MAC of the capability table (table_mac_size bytes), unless it is saved already. */
tc_result_t save_ekb_captbl_mac_file_first(u_char *table_mac, size_t table_mac_size)
{
	tc_result_t result;

	if ((result = io_ekb_file_common(0, table_mac, &table_mac_size, EKB_FILE_CAPTBL_MAC, EKB_FILE_SAVE, TC_FALSE))
	    != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	return TC_OK;
}

/* Saves the device SAL (device_sal_size bytes), unless it is saved already. */
tc_result_t save_device_sal_file_first(const unsigned char *device_sal, size_t device_sal_size)
{
	tc_result_t result;

	if ((result = io_ekb_file_common(0, (unsigned char *)device_sal, &device_sal_size, EKB_FILE_DEVSAL,
	         EKB_FILE_SAVE, TC_FALSE))
	    != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	return TC_OK;
}
