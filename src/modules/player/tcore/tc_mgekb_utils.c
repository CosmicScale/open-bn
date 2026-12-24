/*
 * The EKB files of a MagicGate memory stick in its /HIFI directory and the device SAL in /CONTROL/PACKAGES: read,
 * written and deleted through the memory stick file system of the core.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_ekbman.h"
#include "tc_mgekb_file.h"
#include "tc_mgekb_utils.h"

const char csEKBDirName[] = "/HIFI";
const char csEKBFileName[] = "/HIFI/%.8X.MSF";
const char csSALDirName1[] = "/CONTROL";
const char csSALDirName2[] = "/CONTROL/PACKAGES";
const char csSALFileName[] = "/CONTROL/PACKAGES/DEVICE.SAL";

static void create_mgms_ekb_filename(char *filename, u_int ekb_version)
{
	sprintf(filename, csEKBFileName, ekb_version);
}

/* Reads the EKB file of version ekb_version of the memory stick into ekb (*size: its size, updated). */
tc_result_t tc_mgms_ekb_getImage(tc_mgms_ekb_t *mgms, u_int ekb_version, u_char *ekb, int *size)
{
	char filename[1024];
	tc_ms_file_t *file;
	tc_result_t result = TC_OK;

	create_mgms_ekb_filename(filename, ekb_version);
	if (tc_ms_open_file(mgms->unit, filename, TC_MS_O_RDONLY, &file) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. open EKB file", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	if (tc_ms_read_file(file, ekb, size) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. read EKB file(%s)", __FUNCTION__, filename);
		result = TC_ERR_DEVICE_IO;
	}
	if (tc_ms_close_file(file) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. close EKB file", __FUNCTION__);
		result = TC_ERR_DEVICE_IO;
	}
	return result;
}

/* Writes ekb (*size bytes) as the EKB file of version ekb_version of the memory stick. */
tc_result_t tc_mgms_ekb_setImage(tc_mgms_ekb_t *mgms, u_int ekb_version, u_char *ekb, int *size)
{
	char filename[1024];
	tc_ms_file_t *file;
	tc_result_t result = TC_OK;

	create_mgms_ekb_filename(filename, ekb_version);
	if (tc_ms_open_file(mgms->unit, filename, TC_MS_O_RDWR | TC_MS_O_CREAT | TC_MS_O_TRUNC, &file) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. Can't open EKB file", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	if (tc_ms_write_file(file, ekb, size) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. Can't write EKB file", __FUNCTION__);
		result = TC_ERR_DEVICE_IO;
	}
	if (tc_ms_close_file(file) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. Can't close EKB file", __FUNCTION__);
		result = TC_ERR_DEVICE_IO;
	}
	return result;
}

/* Deletes the EKB file of version ekb_version of the memory stick. */
tc_result_t tc_mgms_ekb_delete(tc_mgms_ekb_t *mgms, u_int ekb_version)
{
	char filename[1024];
	tc_result_t result = TC_OK;

	create_mgms_ekb_filename(filename, ekb_version);
	if (tc_ms_rmfile(mgms->unit, filename) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. Can't delete EKB file", __FUNCTION__);
		result = TC_ERR_DEVICE_IO;
	}
	return result;
}

/*
 * Makes the EKB file of version ekb_version of the memory stick the one in ekb (*size bytes); if the memory stick
 * has none, ekb and *size are replaced by an initial EKB file of that version linked to the ICV. Version 0: no EKB.
 */
tc_result_t tc_mgms_ekb_setfile(tc_mgms_ekb_t *mgms, u_int ekb_version, u_char *ekb, int *size)
{
	char filename[1024];
	tc_ms_file_t *file;
	u_char *initial_ekb = NULL;
	int initial_size;
	int ret;
	tc_result_t result = TC_OK;

	if (ekb_version == 0) {
		return TC_OK;
	}
	create_mgms_ekb_filename(filename, ekb_version);
	ret = tc_ms_open_file(mgms->unit, filename, TC_MS_O_RDWR | TC_MS_O_TRUNC, &file);
	if (ret != 0) {
		if (ret != 4) {
			write_log(TC_LOG_ERR, "%s() failed. Can't open EKB file", __FUNCTION__);
			return TC_ERR_DEVICE_IO;
		}
		if ((result = tc_mgms_getInitialEKB(ekb_version, TC_TRUE, &initial_ekb, &initial_size)) != TC_OK) {
			write_log(TC_LOG_ERR, "%s() failed. Can't get initial EKB", __FUNCTION__);
			goto end;
		}
		if (initial_size > *size) {
			result = TC_ERR_SYSTEM_DATA;
			goto end;
		}
		memcpy(ekb, initial_ekb, initial_size);
		*size = initial_size;
		if (tc_ms_open_file(mgms->unit, filename, TC_MS_O_RDWR | TC_MS_O_CREAT, &file) != 0) {
			write_log(TC_LOG_ERR, "%s() failed. Can't open EKB file", __FUNCTION__);
			result = TC_ERR_DEVICE_IO;
			goto end;
		}
	}
	if (tc_ms_write_file(file, ekb, size) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. Can't write EKB file", __FUNCTION__);
		result = TC_ERR_DEVICE_IO;
	}
	if (tc_ms_close_file(file) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. Can't close EKB file", __FUNCTION__);
		result = TC_ERR_DEVICE_IO;
	}
	if (tc_ms_setattr(mgms->unit, filename, TC_MS_ATTR_HIDDEN) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. Can't set EKB file attribute", __FUNCTION__);
		result = TC_ERR_DEVICE_IO;
	}

end:
	if (initial_ekb != NULL) {
		free(initial_ekb);
	}
	return result;
}

/* Writes ekb (*size bytes) over the EKB file of version ekb_version of the memory stick. Version 0: no EKB. */
tc_result_t tc_mgms_ekb_resetfile(tc_mgms_ekb_t *mgms, u_int ekb_version, u_char *ekb, int *size)
{
	char filename[1024];
	tc_ms_file_t *file;
	tc_result_t result = TC_OK;

	if (ekb_version == 0) {
		return TC_OK;
	}
	create_mgms_ekb_filename(filename, ekb_version);
	if (tc_ms_open_file(mgms->unit, filename, TC_MS_O_RDWR, &file) != 0) {
		return TC_ERR_DEVICE_IO;
	}
	if (tc_ms_write_file(file, ekb, size) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. Can't write EKB file", __FUNCTION__);
		result = TC_ERR_DEVICE_IO;
	}
	if (tc_ms_close_file(file) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. Can't close EKB file", __FUNCTION__);
		result = TC_ERR_DEVICE_IO;
	}
	return result;
}

/* Takes the device SAL of the memory stick, if it is newer than the one of the core. */
tc_result_t tc_mgms_ekb_read_salfile(tc_mgms_ekb_t *mgms)
{
	u_char sal[0x4000];
	tc_ms_file_t *file;
	int size = sizeof(sal);
	tc_result_t result;

	if (tc_ms_open_file(mgms->unit, csSALFileName, TC_MS_O_RDONLY, &file) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. Can't open SAL file", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	memset(sal, 0, sizeof(sal));
	if (tc_ms_read_file(file, sal, &size) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. Can't read SAL file", __FUNCTION__);
		result = TC_ERR_DEVICE_IO;
	} else if ((result = tc_mgms_registDeviceSAL(sal, size)) != TC_OK) {
		/* a SAL that does not verify is reported as a failed authentication of the device */
		result = (result == TC_ERR_DEVICE_SAL_VERIFY) ? TC_ERR_DEVICE_AUTH : result;
		write_log(TC_LOG_ERR, "%s() failed. tc_mgms_registDefviceSAL error", __FUNCTION__);
	}
	if (tc_ms_close_file(file) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. Can't close SAL file", __FUNCTION__);
		result = TC_ERR_DEVICE_IO;
	}
	return result;
}

/* Writes the device SAL of the core to the memory stick, unless the one there is as new. */
tc_result_t tc_mgms_ekb_write_salfile(tc_mgms_ekb_t *mgms)
{
	u_char header[6];
	tc_ms_file_t *file;
	int header_size;
	u_int raw_version;
	int sal_size;
	u_char sal[cnMaxEKBFileSize];
	int ret;
	tc_result_t result;

	if (tc_ms_open_file(mgms->unit, csSALFileName, TC_MS_O_RDONLY, &file) == 0) {
		header_size = sizeof(header);
		if (tc_ms_read_file(file, header, &header_size) == 0) {
			if ((result = getDeviceSalRawVersion(&raw_version)) != TC_OK) {
				tc_ms_close_file(file);
				write_log(TC_LOG_ERR, "%s() failed. Can't get version of device.sal at HOST",
				    __FUNCTION__);
				return result;
			}
			if (header_size == sizeof(header) && BE_Read4(header + 2) >= raw_version) {
				if (tc_ms_close_file(file) != 0) {
					write_log(TC_LOG_ERR, "%s() failed. Can't close SAL file", __FUNCTION__);
					return TC_ERR_DEVICE_IO;
				}
				return TC_OK;
			}
		}
		if (tc_ms_close_file(file) != 0) {
			write_log(TC_LOG_ERR, "%s() failed. Can't close SAL file", __FUNCTION__);
			return TC_ERR_DEVICE_IO;
		}
		if (tc_ms_rmfile(mgms->unit, csSALFileName) != 0) {
			write_log(TC_LOG_ERR, "%s() failed. Can't delete SAL file", __FUNCTION__);
		}
	}

	if ((result = getDeviceSal(sal, &sal_size)) != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. getDeviceSal error", __FUNCTION__);
		return result;
	}
	ret = tc_ms_mkdir(mgms->unit, csSALDirName1);
	if (ret != 0 && ret != 3) {
		write_log(TC_LOG_ERR, "%s() failed. Can't make SAL directory", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	ret = tc_ms_mkdir(mgms->unit, csSALDirName2);
	if (ret != 0 && ret != 3) {
		write_log(TC_LOG_ERR, "%s() failed. Can't make SAL directory", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	if (tc_ms_open_file(mgms->unit, csSALFileName, 50, &file) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. Can't open SAL file", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	if (tc_ms_write_file(file, sal, &sal_size) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. Can't write SAL file", __FUNCTION__);
		result = TC_ERR_DEVICE_IO;
	}
	if (tc_ms_close_file(file) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. Can't close SAL file", __FUNCTION__);
		result = TC_ERR_DEVICE_IO;
	}
	if (tc_ms_setattr(mgms->unit, csSALFileName, 1) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. Can't set SAL file attribute", __FUNCTION__);
		result = TC_ERR_DEVICE_IO;
	}
	return result;
}
