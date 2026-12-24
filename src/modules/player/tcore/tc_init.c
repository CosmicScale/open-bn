/*
 * Initialization and shutdown of the OpenMG core: the SAL, then the DRM, the ICV and the LCM, each initialized
 * from its OCM and shut down in the opposite order.
 */
#include <sys/types.h>
#include <stddef.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_internal.h"
#include "tc_ocmloader.h"
#include "tc_init.h"

/* Initializes the core. Returns TC_OK, or the result of the first part that fails, logged. */
tc_result_t tc_init(void)
{
	u_char *ocm = NULL;
	size_t ocm_size = 0;
	tc_result_t result;

	result = load_ocm(OCM_INIT, &ocm, &ocm_size);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "tc_init() failed. load_ocm(INITOCM)");
		return result;
	}
	result = tc_error_map(tsal_init(ocm, ocm_size), "tsal_init()");
	if (result != TC_OK) {
		free_ocm(ocm);
		write_log(TC_LOG_ERR, "tc_init() failed. tsal_init()");
		return result;
	}
	free_ocm(ocm);

	result = load_ocm(OCM_DRM, &ocm, &ocm_size);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "tc_init() failed. Load load_ocm(DRM)");
		return result;
	}
	result = tc_error_map(drm_base_init(ocm, ocm_size), "drm_base_init()");
	if (result != TC_OK) {
		free_ocm(ocm);
		write_log(TC_LOG_ERR, "tc_init() failed. drm_base_init()");
		return result;
	}
	free_ocm(ocm);

	result = load_ocm(OCM_DRM_ICV, &ocm, &ocm_size);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "[tc_init()] failed. Load load_ocm(DRM)");
		return result;
	}
	result = tc_error_map(drm_icv_init(ocm, ocm_size), "drm_icv_init()");
	if (result != TC_OK) {
		free_ocm(ocm);
		write_log(TC_LOG_ERR, "tc_init() failed. drm_icv_init()");
		return result;
	}
	free_ocm(ocm);

	result = load_ocm(OCM_PDLCM, &ocm, &ocm_size);
	if (result != TC_OK) {
		drm_base_fin();
		write_log(TC_LOG_ERR, "tc_init() failed. load_ocm(LCM)");
		return result;
	}
	result = tc_error_map(lcm_init(ocm, ocm_size), "lcm_init()");
	if (result != TC_OK) {
		free_ocm(ocm);
		drm_base_fin();
		write_log(TC_LOG_ERR, "tc_init() failed. lcm_init()");
		return result;
	}
	free_ocm(ocm);
	return TC_OK;
}

/* Shuts the core down. Returns TC_OK, or the result of the first part that fails, logged. */
tc_result_t tc_fin(void)
{
	tc_result_t result;

	result = tc_error_map(lcm_fin(), "lcm_fin()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "tc_fin() failed. lcm_fin()");
		drm_icv_fin();
		drm_base_fin();
		return result;
	}
	result = tc_error_map(drm_icv_fin(), "drm_icv_fin()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "tc_fin() failed. drm_icv_fin()");
		drm_base_fin();
		return result;
	}
	result = tc_error_map(drm_base_fin(), "drm_base_fin()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "tc_fin() failed. drm_base_fin()");
		return result;
	}
	return TC_OK;
}
