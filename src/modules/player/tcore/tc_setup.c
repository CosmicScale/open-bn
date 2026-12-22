/*
 * First-time setup of the OpenMG core: the security directory, the service data and the EKBs that
 * come with the program.
 */
#include "tc_error.h"
#include "tc_base_types.h"
#include <sys/types.h>
#include "tc_icvman.h"
#include "tc_log.h"
#include "tc_setup.h"

/*
 * Prepares the core for its first use: initializes it, creates the security directory, installs the
 * service data (with the default usage right at default_ur_path) and the EKBs, and shuts the core
 * down again. Returns TC_OK, or the result of the step that failed (TC_ERR_FATAL if the directory
 * cannot be created), which is logged with its line.
 *
 * Every function of the setup ends the same way: the failing step sets `line` to its own line
 * number and jumps to the common exit, which logs the result. The initialization of the core is
 * undone only when it succeeded.
 */
tc_result_t tc_setup(const char *default_ur_path)
{
	tc_result_t result;
	int line;

	/* Nothing to undo if the core does not start. */
	if ((result = tc_init()) != TC_OK) {
		line = __LINE__;
		goto end;
	}

	if (tc_icv_mkdir() != 0) {
		result = TC_ERR_FATAL;
		line = __LINE__;
		goto error;
	}
	if ((result = tc_setup_service_data_main(default_ur_path)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	if ((result = tc_setup_ekb_main()) != TC_OK) {
		line = __LINE__;
		goto error;
	}

	if ((result = tc_fin()) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	return TC_OK;

error:
	tc_fin();

end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);

	return result;
}
