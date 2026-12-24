/*
 * The results of the MQT library mapped to the results of the core. An error of the file or of its format is logged
 * with the name of the MQT function.
 */
#include "tc_types.h"
#include "tc_log.h"
#include "ri_mqt_params.h"
#include "tc_error_map_mqt.h"

/* The format the failures are logged with. */
#define MQT_ERROR_LOG_FORMAT "%s: mqt_ret_t[%d] -> tc_result_t[%d]"

/* Maps the result mqt_ret of the MQT function func_name to a result of the core. */
tc_result_t tc_error_map_mqt(mqt_ret_t mqt_ret, char *func_name)
{
	switch (mqt_ret) {
	case MQT_RET_OK:
		return TC_OK;
	case MQT_RET_EOF:
	case MQT_RET_FILE_READ_SHORT:
	case MQT_RET_FILE_SEEK_ERR:
		return TC_ERR_MQT_NOT_READY;
	case MQT_RET_ACCESS_INVALID_TIME:
	case MQT_RET_ACCESS_INVALID_CHUNK:
	case MQT_RET_ACCESS_INVALID_SAMPLE:
		return TC_ERR_END_OF_TRACK;
	case MQT_RET_FILE_READ_ERR:
	case MQT_RET_FILE_WRITE_ERR:
	case MQT_RET_FILE_OPEN_ERR:
		write_log(TC_LOG_ERR, MQT_ERROR_LOG_FORMAT, func_name, mqt_ret, TC_ERR_MQT_IO);
		return TC_ERR_MQT_IO;
	case MQT_RET_MALFORMED_INPUT:
	case MQT_RET_NOT_FOUND:
	case MQT_RET_MALFORMED_NUM_OF_ENTRIES:
	case MQT_RET_MALFORMED_ATOM_SIZE:
	case MQT_RET_MALFORMED_ATOM_TYPE:
	case MQT_RET_INVALID_AT3_PARAMS:
	case MQT_RET_NOT_SUPPORTED:
	case MQT_RET_END_OF_DATA:
	case MQT_RET_PROCEDURE_ERR:
		write_log(TC_LOG_ERR, MQT_ERROR_LOG_FORMAT, func_name, mqt_ret, TC_ERR_MQT_CORRUPT);
		return TC_ERR_MQT_CORRUPT;
	case MQT_RET_MALLOC_FAILED:
		write_log(TC_LOG_ERR, MQT_ERROR_LOG_FORMAT, func_name, mqt_ret, TC_ERR_OUT_OF_MEM);
		return TC_ERR_OUT_OF_MEM;
	case MQT_RET_INVALID_MEMORY_ACCESS:
	case MQT_RET_PARSE_ERR:
		write_log(TC_LOG_ERR, MQT_ERROR_LOG_FORMAT, func_name, mqt_ret, TC_ERR_FATAL);
		return TC_ERR_FATAL;
	default:
		write_log(TC_LOG_ERR, "%s: Unkown mqt_ret_t[%d]", func_name, mqt_ret);
		return TC_ERR_FATAL;
	}
}
