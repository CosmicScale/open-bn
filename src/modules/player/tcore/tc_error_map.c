/*
 * The results of the SAL library mapped to the results of the core: a SAL error (TC_ERR_SAL) by the error number the
 * SAL left in salerrno, the others by their code. A failure is logged, with the name of the SAL function if given.
 */
#include <stddef.h>

#include "tsalwrap.h"
#include "tc_types.h"
#include "tc_log.h"
#include "tc_error_map.h"

static tc_result_t salerrno_map(int err);

/* Maps the result sal_result of the SAL function func_name (NULL: logged without a name) to a result of the core. */
tc_result_t tc_error_map(tsalwrap_ret_code_t sal_result, char *func_name)
{
	tc_result_t result;
	int sal_errno = -1;

	switch (sal_result) {
	case TC_SUCCESS:
		result = TC_OK;
		break;
	case TC_ERR_SAL:
		sal_errno = salerrno;
		result = salerrno_map(sal_errno);
		break;
	case TC_ERR_SAL_MALFORMED_INPUT:
		result = TC_ERR_SYSTEM_DATA;
		break;
	case TC_ERR_SAL_NOMEM:
		result = TC_ERR_INTERNAL_OUT_OF_MEM;
		break;
	case TC_ERR_SAL_NOPROC:
		result = TC_ERR_FATAL;
		break;
	case TC_ERR_SAL_UNSUPPORTED:
		result = TC_ERR_FATAL;
		break;
	case TC_ERR_SAL_MODFORMAT:
		result = TC_ERR_SYSTEM_DATA;
		break;
	case TC_ERR_SAL_STRING:
		result = TC_ERR_SYSTEM_DATA;
		break;
	case TC_ERR_SAL_VECTOR:
		result = TC_ERR_SYSTEM_DATA;
		break;
	case TC_ERR_SAL_TYPE:
		result = TC_ERR_SYSTEM_DATA;
		break;
	case TC_ERR_SAL_DATASTACK:
		result = TC_ERR_INTERNAL_OUT_OF_MEM;
		break;
	case TC_ERR_SAL_RSTACK:
		result = TC_ERR_FATAL;
		break;
	case TC_ERR_SAL_STACK:
		result = TC_ERR_FATAL;
		break;
	case TC_ERR_SAL_VERSION:
		result = TC_ERR_TCORE_VERSION;
		break;
	case TC_ERR_SAL_NOAPP:
		result = TC_ERR_FATAL;
		break;
	case TC_ERR_SAL_CERT:
		result = TC_ERR_SYSTEM_DATA;
		break;
	case TC_ERR_SAL_EXTRINSICS:
		result = TC_ERR_FATAL;
		break;
	case TC_ERR_SAL_DETECT_DEBUGGER:
		result = TC_ERR_FATAL;
		break;
	case TC_ERR_AT3_ENC_INIT_INVALID_PARAM:
		result = TC_ERR_FATAL;
		break;
	case TC_ERR_AT3_ENC_INIT_ENCODING:
		result = TC_ERR_FATAL;
		break;
	case TC_ERR_AT3_DEC_INIT_INVALID_PARAM:
		result = TC_ERR_FATAL;
		break;
	case TC_ERR_AT3_DEC_INIT_DECODING:
		result = TC_ERR_FATAL;
		break;
	case TC_ERR_AT3_ENCODE:
		result = TC_ERR_FATAL;
		break;
	case TC_ERR_AT3_DECODE:
		result = TC_ERR_FATAL;
		break;
	case TC_ERR_AT3_MALLOC_FAILED:
		result = TC_ERR_INTERNAL_OUT_OF_MEM;
		break;
	case TC_ERR_AT3_NO_MORE_HANDLE:
		result = TC_ERR_FATAL;
		break;
	case TC_ERR_AT3_INVALID_HANDLE:
		result = TC_ERR_FATAL;
		break;
	case TC_ERR_AT3_INVALID_DEFAULT_HANDLE:
		result = TC_ERR_FATAL;
		break;
	case TC_ERR_SAL_INVALID_RETURN:
		result = TC_ERR_FATAL;
		break;
	case TC_ERR_SAL_INVALID_DNKOCM:
		result = TC_ERR_SYSTEM_DATA;
		break;
	case TC_ERR_PARAM_FLAG:
		result = TC_ERR_FATAL;
		break;
	case TC_ERR_UNSUPPORTED:
		result = TC_ERR_SERVICE_UNKNOWN;
		break;
	case TC_NG:
		result = TC_ERR_FATAL;
		break;
	default:
		result = TC_ERR_FATAL;
		break;
	}
	if (result != TC_OK) {
		if (func_name != NULL) {
			if (sal_result == TC_ERR_SAL)
				write_log(TC_LOG_ERR, "%s: Error occurred [%d,%d]->[%d]", func_name, sal_result,
				    sal_errno, result);
			else
				write_log(TC_LOG_ERR, "%s: Error occurred [%d]->[%d]", func_name, sal_result, result);
		} else {
			if (sal_result == TC_ERR_SAL)
				write_log(TC_LOG_ERR, "Error occurred [%d,%d]->[%d]", sal_result, sal_errno, result);
			else
				write_log(TC_LOG_ERR, "Error occurred [%d]->[%d]", sal_result, result);
		}
	}
	return result;
}

/* Maps the error number err of the SAL library to a result of the core. */
static tc_result_t salerrno_map(int err)
{
	switch (err) {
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
	case EKB_CAPABILITY_TABLE_BAD_MAC:
	case NETMD_CO_ERR_INVALID_KEK:
	case NETMD_CO_ERR_INVALID_CHECKOUT_COUNT:
	case NETMD_CI_ERR_INVALID_KEK:
	case MGRMS_ERR_INVALID_KEK_VERSION:
	case MGRMS_ERR_INVALID_KEK:
	case MGRMS_CO_ERR_INVALID_KEK:
	case TUSAGE_NO_USAGE_STATUS:
	case TUSAGE_NO_MARK:
	case TUSAGE_NO_DOMAIN_MAC:
	case TUSAGE_ALREADY_EXIST:
	case TUSAGE_INVALID_DOMAIN_MAC:
	case TUSAGE_INCORRECT_ICV:
	case TUSAGE_INCORRECT_STAT:
	case TUSAGE_SMD_NO_SERV_ID_DATA:
		return TC_ERR_SYSTEM_DATA;
	case EKB_REVOKED_ID:
		return TC_ERR_REVOKED;
	case INVALID_CONTENT_CERT:
	case INVALID_CONTENT_SECINFO:
	case INVALID_CONTENT_HEADER:
	case TUSAGE_NO_CID:
	case TUSAGE_NOT_FOUND_CONTENT_ATOM:
	case REND_DECRYPT_ERROR:
		return TC_ERR_MQT_CORRUPT;
	case SALLCM_SUCCESS:
		return TC_OK;
	case VMC_STATUS_BAD_RESPONSE:
		return TC_ERR_DEVICE_IO;
	case VMC_STATUS_BAD_DRM_RESPONSE:
	case NETMD_STATUS_BAD_DRM_RESPONSE:
	case MGRMS_ERR_ICV_CONT_STATUS:
	case MGRMS_ERR_INVALID_MGID:
	case MGRMS_ERR_INVALID_ICV_ENTRY_MAC:
	case MGRMS_ERR_INVALID_ICV:
	case MGRMS_ERR_INVALID_KEK_VER_OF_EMPTY_ICV:
		return TC_ERR_DEVICE_AUTH;
	case SALLCM_NOTFOUND_COSTAT:
	case TUSAGE_MISMATCH_CONTENT:
		return TC_ERR_RIGHT_MISMATCH;
	case TAMPERED_REQUEST:
	case NETMD_CO_ERR_CID:
	case NETMD_CI_ERR_MAC:
	case NETMD_CI_ERR_INVALID_CONT:
	case MGRMS_ERR_BASE:
	case MGRMS_CO_ERR_BASE:
	case MGRMS_CO_ERR_INVALID_CID:
	case MGRMS_CI_ERR_BASE:
	case MGRMS_CI_ERR_INVALID_CONT_STATUS:
	case MGRMS_CI_ERR_INVALID_MAC:
	case MGRMS_CI_ERR_INVALID_CHECK_IN_SOURCE:
	case TUSAGE_CREATE_USTAT_ERROR:
	case TUSAGE_NO_UPDATE_PARAMS:
	case L3_REG_INVALID_OBJECT_ID:
	case L3_REG_FAILED_VERIFY_SIG:
	case L3_REG_INVALID_TIME_MAC:
	case L3_REG_INVALID_DNK_MAC:
	case REND_DECODE_REQUIRED:
		return TC_ERR_FATAL;
	case CANNOT_CHECKOUT_BY_UR:
	case TUSAGE_INVALID_LIC:
	case TUSAGE_MISMATCH_PLCOND:
	case TUSAGE_MISMATCH_COCOND:
	case TUSAGE_NOT_FOUND_PARAMS:
	case TUSAGE_MISMATCH_COND:
		return TC_ERR_RIGHT_CONDITION;
	case NETMD_CI_ERR_CHECKIN:
		return TC_ERR_DEVICE_NETMD_HASH;
	case MGRMS_CO_ERR_HIDDEN_AREA_FULL:
		return TC_ERR_DEVICE_OUT_OF_SPACE;
	case TUSAGE_NO_DOMAIN_SPACE:
		return TC_ERR_INTERNAL_OUT_OF_MEM;
	case TUSAGE_INCORRECT_TIME:
		return TC_ERR_LOCAL_TIME;
	case TUSAGE_INVALID_USAGERIGHT:
	case TUSAGE_TYPE_MISMATCH_COND_PARAM:
	case TUSAGE_INVALID_DOMAIN_ID:
		return TC_ERR_RIGHT_CORRUPT;
	case TUSAGE_URIGHT_PROFILE_UNSUPPORTED:
	case TUSAGE_DNK_VERSION_ERROR:
	case TUSAGE_DNK_VERSION_INVALID:
	case TUSAGE_DNK_KEY_CAPABILITY_ERROR:
		return TC_ERR_TCORE_VERSION;
	case TUSAGE_MISMATCH_SP_ID:
		return TC_ERR_SERVICE_UNKNOWN;
	case RIP_WM_TRIGGER_SET:
	case RIP_WM_NO_MORE_COPY:
	case RIP_WM_ONE_COPY_ALLOWED:
		return TC_ERR_WATERMARK_DETECTED;
	case REND_NOT_FRINGE_DATA:
		return TC_ERR_MQT_TRACK_CODEC_UNKNOWN;
	default:
		return TC_ERR_FATAL;
	}
}
