/*
 * The MagicGate CRL file of a memory stick: a 1024-byte file with an empty list, written when the stick has none.
 */
#include <sys/types.h>
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_mgekb_utils.h"
#include "mgcrl.h"

/* The header of the CRL file: "CRLF" and the version of the format. */
const u_char csMGCRLHeader[16] = { 'C', 'R', 'L', 'F', 0x00, 0x00, 0x00, 0x15 };
const u_int cnOffsetCK = 0x10;
const u_int cnOffsetMAC = 0x20;
const u_int cnOffsetSignature = 0x30;
static const char csDirName[] = "/HIFI";
const char csFileName[] = "/HIFI/MGCRL.MSF";

/* Opens the CRL file of the memory stick in the drive unit. */
void MGCRL_create(MGCRL *mgcrl, int unit)
{
	mgcrl->unit = unit;
}

/* Returns TC_TRUE if the memory stick has a CRL file. */
tc_bool_t MGCRL_IsExist(MGCRL *mgcrl)
{
	int attr;

	return tc_ms_getattr(mgcrl->unit, csFileName, &attr) != 4;
}

/*
 * Writes an empty CRL file to the memory stick, over an existing one only if overwrite. Returns TC_TRUE if the
 * whole file was written.
 */
tc_bool_t MGCRL_Write(MGCRL *mgcrl, tc_bool_t overwrite)
{
	u_char buf[1024];
	tc_ms_file_t *file;
	int size;
	int ret;

	ret = tc_ms_mkdir(mgcrl->unit, csDirName);
	if (ret != 0 && ret != 3) {
		write_log(TC_LOG_ERR, "%s() failed. Can't make dir", __FUNCTION__);
		return TC_FALSE;
	}
	if (tc_ms_open_file(mgcrl->unit, csFileName, TC_MS_O_RDWR | TC_MS_O_CREAT, &file) != 0 && overwrite) {
		tc_ms_setattr(mgcrl->unit, csFileName, 0);
		if (tc_ms_open_file(mgcrl->unit, csFileName, TC_MS_O_RDWR | TC_MS_O_CREAT | TC_MS_O_TRUNC, &file)
		    != 0) {
			write_log(TC_LOG_ERR, "%s() failed. Can't open MGCRL file", __FUNCTION__);
			return TC_FALSE;
		}
	}

	memset(buf, 0, sizeof(buf));
	memcpy(buf, csMGCRLHeader, sizeof(csMGCRLHeader));
	memset(buf + cnOffsetCK, 0xff, 8);
	memset(buf + cnOffsetMAC, 0xff, 8);
	memset(buf + cnOffsetSignature, 0xff, 48);
	buf[0x61] = 0x18;
	buf[0x70] = 0xff;
	size = sizeof(buf);
	if (tc_ms_write_file(file, buf, &size) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. Can't write MGCRL file", __FUNCTION__);
		if (tc_ms_close_file(file) != 0) {
			write_log(TC_LOG_ERR, "%s() failed. Can't close MGCRL file", __FUNCTION__);
		}
		return TC_FALSE;
	}
	if (tc_ms_close_file(file) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. Can't close MGCRL file", __FUNCTION__);
		return TC_FALSE;
	}
	if (tc_ms_setattr(mgcrl->unit, csFileName, TC_MS_ATTR_HIDDEN | TC_MS_ATTR_READONLY) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. Can't set MGCRL file attribute", __FUNCTION__);
		return TC_FALSE;
	}
	return size == sizeof(buf);
}
