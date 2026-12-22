/*
 * The integrity check values of the security files, made and verified by the SAL, with its results mapped to the
 * results of the ICV manager.
 */
#include <sys/types.h>

#include "tsalwrap.h"
#include "tc_log.h"
#include "tc_icvman.h"
#include "tc_drmicv.h"

static tc_icvman_result_t icvman_salretcd_map(tsalwrap_ret_code_t ret, char *func_name);
static tc_icvman_result_t icvman_salerrno_map(int sal_errno);

/* Makes the ICV of data (data_size bytes, of the kind type) into icv and sets *icv_size to its size. */
tc_icvman_result_t tc_drm_icv_make(u_char *data, int data_size, int type, u_char *icv, int *icv_size)
{
	tsalwrap_ret_code_t ret;

	ret = drm_icv_make(data, data_size, type, icv, icv_size);
	if (icvman_salretcd_map(ret, "drm_icv_make") != TC_ICVMAN_OK) {
		write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, TC_ICVMAN_ERR_ICV, __LINE__);
		return TC_ICVMAN_ERR_ICV;
	}
	return TC_ICVMAN_OK;
}

/*
 * Verifies the ICV of data (data_size bytes, of the kind type); the SAL returns the data the ICV covers into icv and
 * its size into *icv_size.
 */
tc_icvman_result_t tc_drm_icv_verify(u_char *data, int data_size, int type, u_char *icv, int *icv_size)
{
	tsalwrap_ret_code_t ret;

	ret = drm_icv_verify(data, data_size, type, icv, icv_size);
	if (icvman_salretcd_map(ret, "drm_icv_verify") != TC_ICVMAN_OK) {
		write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, TC_ICVMAN_ERR_ICV, __LINE__);
		return TC_ICVMAN_ERR_ICV;
	}
	return TC_ICVMAN_OK;
}

/*
 * Maps the result ret of the SAL call func_name (and, for TC_ERR_SAL, the error number of the SAL) to a result of
 * the ICV manager; a failure is logged.
 */
static tc_icvman_result_t icvman_salretcd_map(tsalwrap_ret_code_t ret, char *func_name)
{
	tc_icvman_result_t result;
	int sal_errno = -1;

	switch (ret) {
	case TC_SUCCESS:
		result = TC_ICVMAN_OK;
		break;
	case TC_ERR_SAL:
		sal_errno = salerrno;
		result = icvman_salerrno_map(sal_errno);
		break;
	case TC_ERR_SAL_NOMEM:
	case TC_ERR_SAL_DATASTACK:
	case TC_ERR_AT3_MALLOC_FAILED:
		result = TC_ICVMAN_ERR_OUT_OF_MEM;
		break;
	case TC_ERR_SAL_MALFORMED_INPUT:
	case TC_ERR_SAL_MODFORMAT:
	case TC_ERR_SAL_STRING:
	case TC_ERR_SAL_VECTOR:
	case TC_ERR_SAL_TYPE:
	case TC_ERR_SAL_CERT:
	case TC_ERR_SAL_INVALID_DNKOCM:
		result = TC_ICVMAN_ERR_ICV;
		break;
	default:
		result = TC_ICVMAN_ERR_SAL_MISC;
		break;
	}
	if (result != TC_ICVMAN_OK) {
		if (ret == TC_ERR_SAL) {
			write_log(TC_LOG_ERR, "%s mapped by %s [%d,%d]->[%d]", func_name, __FUNCTION__, ret, sal_errno,
			    result);
		} else {
			write_log(TC_LOG_ERR, "%s mapped by %s [%d]->[%d]", func_name, __FUNCTION__, ret, result);
		}
	}
	return result;
}

/* Maps an error number of the SAL to a result of the ICV manager. */
static tc_icvman_result_t icvman_salerrno_map(int sal_errno)
{
	switch (sal_errno) {
	case SALLCM_SUCCESS:
		return TC_ICVMAN_OK;
	case TUSAGE_NO_DOMAIN_SPACE:
		return TC_ICVMAN_ERR_OUT_OF_MEM;
	case EKB_TAG_DATA_ERROR:
	case EKB_KEY_DATA_ERROR:
	case EKB_BUFFER_OVER_FLOW:
	case EKB_INVALID_NUM_OF_KEY:
	case EKB_NOT_EXISTED_DEVKEY:
	case EKB_INVALID_EKB_VERSION:
	case EKB_NO_SIGNATURE:
	case EKB_NOT_SUPPORTED_SIGN:
	case EKB_VERIFY_FAILED:
	case EKB_VERSION_ERROR:
	case MGRCERT_VERIFY_FAILED:
	case TUSAGE_NO_USAGE_STATUS:
	case TUSAGE_NO_MARK:
	case TUSAGE_NO_DOMAIN_MAC:
	case TUSAGE_ALREADY_EXIST:
	case TUSAGE_INVALID_DOMAIN_MAC:
	case TUSAGE_INCORRECT_ICV:
	case TUSAGE_INCORRECT_STAT:
	case TUSAGE_SMD_NO_SERV_ID_DATA:
		return TC_ICVMAN_ERR_ICV;
	default:
		return TC_ICVMAN_ERR_SAL_MISC;
	}
}
