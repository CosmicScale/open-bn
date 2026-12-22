/*
 * The EKB files of a MagicGate memory stick (an EKB behind a 32-byte header with a link count and the ICV link flag)
 * and the device SAL of the core, the newest one any device has brought.
 */
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_ekbman.h"
#include "tc_ekbman_utils.h"
#include "tc_mgekb_file.h"

/* The header of an EKB file of a memory stick: "EKB ", the version of the format, then the flags and the count. */
const u_char csMGEKBHeader[32] = { 'E', 'K', 'B', ' ', 0x00, 0x00, 0x00, 0x15 };
const u_int cnMinEKBFileSize = 0x50;
const u_int cnMaxEKBFileSize = 0x4000;
const u_int cnMinSALFileSize = 0x800;
const u_int cnEKBHeaderSize = 0x20;
const u_int cnOffsetLKF = 0x0b;       /* the byte of the flags */
const u_int cnOffsetLinkCount = 0x0c; /* the link count, a big endian word */
const u_int cnMaskICVLink = 0x40;     /* the flag of an EKB the ICV links to */

/* The newest device SAL, as its file holds it. */
u_char sal_data[0x4000];

/* The device SAL in sal_data: its version, its algorithm, the raw version of its header and its size. */
static u_int g_newestDevSalVersion = 0;
static u_int g_newestDevSalAlgorithm = 0;
static u_int g_newestDevSalRawVersion = 0;
static size_t g_newestDevSalSize = 0;

/*
 * Reads the version and the algorithm of the device SAL sal (size bytes) and, if check_crc, verifies the CRC-32 of
 * the file, computed with its own CRC field (bytes 6 to 9) taken as zero. Returns TC_TRUE if it verifies.
 */
tc_bool_t verify_device_sal(u_char *sal, int size, tc_bool_t check_crc, u_int *version, u_int *algorithm)
{
	u_char *p = sal;
	u_int crc_table[256];
	u_int raw_version;
	u_int raw_crc;
	u_int file_crc;
	u_int crc;
	u_int c;
	int i;
	int j;

	memcpy(&raw_version, p + 2, 4);
	memcpy(&raw_crc, p + 6, 4);
	if (raw_version == 0x01000000 && raw_crc == 0x01000000) {
		*version = 1;
		*algorithm = 1;
	} else {
		*version = (sal[4] << 8) | sal[5];
		*algorithm = (sal[2] << 8) | sal[3];
		if (check_crc) {
			memcpy(&file_crc, p + 6, 4);
			for (i = 0; i < 256; i++) {
				c = i;
				for (j = 0; j < 8; j++) {
					if (c & 1) {
						c = (c >> 1) ^ 0xedb88320;
					} else {
						c >>= 1;
					}
				}
				crc_table[i] = c;
			}
			crc = 0xffffffff;
			i = 0;
			while (i++ < size) {
				if (i >= 7 && i <= 10) {
					crc = (crc >> 8) ^ crc_table[crc & 0xff];
					p++;
				} else {
					crc = (crc >> 8) ^ crc_table[(*p++ ^ crc) & 0xff];
				}
			}
			crc = ~crc;
			if (crc != file_crc) {
				return TC_FALSE;
			}
		}
	}
	return TC_TRUE;
}

/* Loads the saved device SAL into sal_data, once. */
static tc_result_t initDeviceSal(void)
{
	size_t size;
	tc_result_t result;
	int line;

	if (g_newestDevSalSize == 0) {
		if ((result = load_device_sal_file(sal_data, &size)) != TC_OK) {
			line = __LINE__;
			goto error;
		}
		g_newestDevSalSize = size;
		if (verify_device_sal(sal_data, size, TC_TRUE, &g_newestDevSalVersion, &g_newestDevSalAlgorithm)
		    == TC_FALSE) {
			line = __LINE__;
			result = TC_ERR_SYSTEM_DATA;
			goto error;
		}
		g_newestDevSalRawVersion = BE_Read4(sal_data + 2);
	}
	return TC_OK;

error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

static void getDeviceSalVersion(u_int *version, u_int *algorithm, u_int *raw_version)
{
	if (version != NULL) {
		*version = g_newestDevSalVersion;
	}
	if (algorithm != NULL) {
		*algorithm = g_newestDevSalAlgorithm;
	}
	if (raw_version != NULL) {
		*raw_version = g_newestDevSalRawVersion;
	}
}

/*
 * Takes the device SAL sal (size bytes) if it verifies and is newer than the one of the core, and saves it.
 * Returns TC_ERR_DEVICE_SAL_VERIFY if it does not verify, TC_ERR_TCORE_VERSION if it was taken but needs another
 * algorithm.
 */
static tc_result_t setDeviceSal(u_char *sal, size_t size)
{
	u_int version;
	u_int algorithm;
	u_int old_algorithm;
	tc_bool_t algorithm_changed;
	tc_result_t result;
	int line;

	if (verify_device_sal(sal, size, TC_TRUE, &version, &algorithm) == TC_FALSE) {
		line = __LINE__;
		result = TC_ERR_DEVICE_SAL_VERIFY;
		goto error;
	}
	if (g_newestDevSalVersion >= version) {
		return TC_OK;
	}
	g_newestDevSalVersion = version;
	old_algorithm = g_newestDevSalAlgorithm;
	g_newestDevSalAlgorithm = algorithm;
	algorithm_changed = (algorithm != old_algorithm);
	memcpy(sal_data, sal, size);
	g_newestDevSalSize = size;
	g_newestDevSalRawVersion = BE_Read4(sal_data + 2);
	if ((result = save_device_sal_file(sal, size)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	if (!algorithm_changed) {
		return TC_OK;
	}
	line = __LINE__;
	result = TC_ERR_TCORE_VERSION;

error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/* Copies the device SAL of the core into sal and sets *size to its size. */
tc_result_t getDeviceSal(u_char *sal, int *size)
{
	tc_result_t result;

	if ((result = initDeviceSal()) != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	*size = g_newestDevSalSize;
	memcpy(sal, sal_data, g_newestDevSalSize);
	return TC_OK;
}

/* Sets *raw_version to the version in the header of the device SAL of the core. */
tc_result_t getDeviceSalRawVersion(u_int *raw_version)
{
	tc_result_t result;

	if ((result = initDeviceSal()) != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	getDeviceSalVersion(NULL, NULL, raw_version);
	return TC_OK;
}

void tc_mgms_ekb_create(tc_mgms_ekb_t *ekb, int unit, int reserved)
{
	ekb->reserved = reserved;
	ekb->unit = unit;
}

/* Saves the EKB of the EKB file ekb (size bytes) of a memory stick as the EKB of version ekb_version, if new. */
tc_result_t tc_mgms_registEKB(u_int ekb_version, u_char *ekb, size_t size)
{
	tc_result_t result;

	if (tc_ekb_isExist(ekb_version)) {
		return TC_OK;
	}
	write_log(TC_LOG_NOTICE, "MGMS_EKB::Read() Version 0x%X\n", ekb_version);
	if (size < cnMinEKBFileSize) {
		result = TC_ERR_SYSTEM_DATA;
		goto error;
	}
	if (size > cnMaxEKBFileSize) {
		result = TC_ERR_SYSTEM_DATA;
		goto error;
	}
	if (memcmp(ekb, csMGEKBHeader, 3) != 0) {
		result = TC_ERR_SYSTEM_DATA;
		goto error;
	}
	if ((result = tc_ekb_setImageWithVersion(ekb_version, ekb + 32, size - 32)) != TC_OK) {
		goto error;
	}
	return TC_OK;

error:
	write_log(TC_LOG_ERR, "%30s() tc_result_t = [%d]", __FUNCTION__, result);
	return result;
}

/* Adds one to the link count of the EKB file ekb. */
tc_bool_t tc_mgms_ekb_increment(u_char *ekb, size_t size)
{
	memcpy(ekb, csMGEKBHeader, 8);
	BE_Write4(ekb + 12, BE_Read4(ekb + 12) + 1);
	return TC_TRUE;
}

/*
 * Takes one from the link count of the EKB file ekb, if it is not zero. The file stays in use while other files or
 * the flags (the ICV link) still refer to it.
 */
tc_bool_t tc_mgms_ekb_decrement(u_char *ekb, size_t size)
{
	u_char *p = ekb;
	u_char *link_count = p + 12;
	u_int count;

	count = BE_Read4(link_count);
	if (count != 0) {
		count--;
		memcpy(p, csMGEKBHeader, 8);
		BE_Write4(link_count, count);
	}
	if (count != 0 || p[11] != 0) {
		return TC_TRUE;
	}
	return TC_TRUE;
}

/*
 * Moves the ICV link from the EKB file old_ekb of version old_version to the EKB file new_ekb of version
 * new_version (version 0: no EKB).
 */
tc_bool_t tc_mgms_ekb_changeICVVersion(u_int new_version, u_char *new_ekb, size_t new_size, u_int old_version,
    u_char *old_ekb, size_t old_size)
{
	if (new_version == 0) {
		return tc_mgms_ekb_resetICVLink(old_ekb, old_size);
	}
	if (old_version == 0 || new_version == old_version) {
		return tc_mgms_ekb_setICVLink(new_ekb, new_size);
	}
	return tc_mgms_ekb_setICVLink(new_ekb, new_size) && tc_mgms_ekb_resetICVLink(old_ekb, old_size);
}

/*
 * Makes the EKB file of the EKB of version ekb_version in *ekb (malloc'ed; *size: its size): linked to the ICV if
 * icv_link, otherwise with a link count of one.
 */
tc_result_t tc_mgms_getInitialEKB(u_int ekb_version, tc_bool_t icv_link, u_char **ekb, int *size)
{
	u_char image[0x4000];
	size_t image_size = 0;
	int file_size;
	u_char *file;
	tc_result_t result;

	if (!tc_ekb_isExist(ekb_version)) {
		result = TC_ERR_SYSTEM_DATA;
		goto error;
	}
	if ((result = tc_ekb_getImage(ekb_version, image, &image_size)) != TC_OK) {
		goto error;
	}
	file_size = image_size + 32;
	if ((file = malloc(file_size)) == NULL) {
		result = TC_ERR_OUT_OF_MEM;
		goto error;
	}
	memcpy(file, csMGEKBHeader, sizeof(csMGEKBHeader));
	if (icv_link) {
		file[11] |= 0x40;
	} else {
		BE_Write4(file + 12, 1);
	}
	memcpy(file + 32, image, image_size);
	*ekb = file;
	*size = file_size;
	return TC_OK;

error:
	write_log(TC_LOG_ERR, "%30s() tc_result_t = [%d]", __FUNCTION__, result);
	return result;
}

/* Sets the ICV link flag of the EKB file ekb. */
tc_bool_t tc_mgms_ekb_setICVLink(u_char *ekb, size_t size)
{
	if (ekb[11] & 0x40) {
		return TC_TRUE;
	}
	memcpy(ekb, csMGEKBHeader, 8);
	ekb[11] |= 0x40;
	return TC_TRUE;
}

/* Clears the ICV link flag of the EKB file ekb. */
tc_bool_t tc_mgms_ekb_resetICVLink(u_char *ekb, size_t size)
{
	memcpy(ekb, csMGEKBHeader, 8);
	if (ekb[11] & 0x40) {
		ekb[11] &= ~0x40;
		return TC_TRUE;
	}
	return TC_TRUE;
}

/* Takes the device SAL sal (size bytes) a device has brought, if it is newer than the one of the core. */
tc_result_t tc_mgms_registDeviceSAL(u_char *sal, int size)
{
	u_int raw_version;
	tc_result_t result;
	int line;

	if (size < 6) {
		return TC_ERR_DEVICE_SAL_VERIFY;
	}
	if ((result = initDeviceSal()) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	if ((result = getDeviceSalRawVersion(&raw_version)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	if (raw_version < BE_Read4(sal + 2)) {
		if ((result = setDeviceSal(sal, size)) != TC_OK) {
			line = __LINE__;
			goto error;
		}
	}
	return TC_OK;

error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}
