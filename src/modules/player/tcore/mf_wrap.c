/* The wrapper of the MQT file layer around an open MQT file: allocated here, opened and closed by mf_api.c. */
#include <stdlib.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_mqt.h"
#include "mf_api.h"
#include "mf_wrap.h"

/* Opens the MQT file fd in a new wrapper, put in *wrapper_p. */
tc_result_t mfCInit(int fd, tc_mqt_wrapper_t *wrapper_p)
{
	tc_result_t result;

	*wrapper_p = malloc(sizeof(struct mf_api_t));
	if (*wrapper_p == NULL) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_OUT_OF_MEM, __LINE__);
		return TC_ERR_OUT_OF_MEM;
	}
	result = mfApiInit(*wrapper_p, fd);
	if (result != TC_OK) {
		free(*wrapper_p);
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	return TC_OK;
}

/* Closes the MQT file of wrapper and frees the wrapper. */
void mfCRelease(tc_mqt_wrapper_t wrapper)
{
	mfApiRelease(wrapper);
	free(wrapper);
}
