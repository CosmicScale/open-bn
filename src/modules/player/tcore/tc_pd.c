/*
 * Check-out and check-in on a portable device: each call goes to the implementation of the kind of
 * device (Net MD, Memory Stick Walkman, Falcon, memory card) and logs its failure.
 */
#include <sys/types.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_mqt.h"
#include "tc_pd.h"
#include "falcon_ci.h"
#include "falcon_co.h"
#include "falcon_co_context.h"
#include "mswm_co_context.h"
#include "mswm_co.h"
#include "mswm_ci.h"
#include "netmd_co_context.h"
#include "netmd_co.h"
#include "netmd_ci.h"
#include "vmc_co_context.h"
#include "vmc_co.h"
#include "vmc_ci.h"

tc_result_t tc_checkout_init_context(tc_mqt_context_t mqt_context, unsigned int track_no, char *ur_path, tc_pd_t *pd_p,
    void *track_name_p, tc_checkout_context_t *checkout_context_p, unsigned int *total_p)
{
	tc_result_t result;

	switch (pd_p->type) {
	case TC_PD_NETMD:
		result = netmd_checkout_init_context(mqt_context, track_no, ur_path, pd_p, track_name_p,
		    checkout_context_p, total_p);
		if (result != TC_OK)
			write_log(TC_LOG_ERR, "%30s() netmd_checkout_init_context() tc_result_t = [%d]", __FUNCTION__,
			    result);
		return result;
	case TC_PD_MSWM:
		result = mswm_checkout_init_context(mqt_context, track_no, ur_path, pd_p, track_name_p,
		    checkout_context_p, total_p);
		if (result != TC_OK)
			write_log(TC_LOG_ERR, "mswm_checkout_init_context() tc_result_t = [%d]", result);
		return result;
	case TC_PD_FALCON:
		result = falcon_checkout_init_context(mqt_context, track_no, ur_path, pd_p, track_name_p,
		    checkout_context_p, total_p);
		if (result != TC_OK)
			write_log(TC_LOG_ERR, "%30s() falcon_checkout_init_context() tc_result_t = [%d]", __FUNCTION__,
			    result);
		return result;
	case TC_PD_VMC:
		result = vmc_checkout_init_context(mqt_context, track_no, ur_path, pd_p, track_name_p,
		    checkout_context_p, total_p);
		if (result != TC_OK)
			write_log(TC_LOG_ERR, "%30s() vmc_checkout_init_context() tc_result_t = [%d]", __FUNCTION__,
			    result);
		return result;
	default:
		write_log(TC_LOG_ERR, "%s() failed. Unknown tc_pd_type_t", __FUNCTION__);
		return TC_ERR_FATAL;
	}
}

tc_result_t tc_checkout_progress(tc_checkout_context_t checkout_context, unsigned int *progress_p)
{
	tc_result_t result;

	switch (checkout_context->pd.type) {
	case TC_PD_NETMD:
		result = netmd_checkout_progress(checkout_context, progress_p);
		if (result != TC_OK)
			write_log(TC_LOG_ERR, "%30s() netmd_checkout_progress() tc_result_t = [%d]", __FUNCTION__,
			    result);
		return result;
	case TC_PD_MSWM:
		result = mswm_checkout_progress(checkout_context, progress_p);
		if (result != TC_OK)
			write_log(TC_LOG_ERR, "mswm_checkout_progress() tc_result_t = [%d]", result);
		return result;
	case TC_PD_FALCON:
		result = falcon_checkout_progress(checkout_context, progress_p);
		if (result != TC_OK)
			write_log(TC_LOG_ERR, "falcon_checkout_progress() tc_result_t = [%d]", result);
		return result;
	case TC_PD_VMC:
		result = vmc_checkout_progress(checkout_context, progress_p);
		if (result != TC_OK)
			write_log(TC_LOG_ERR, "vmc_checkout_progress() tc_result_t = [%d]", result);
		return result;
	default:
		write_log(TC_LOG_ERR, "%30s() failed. Unknown tc_pd_type_t", __FUNCTION__);
		return TC_ERR_FATAL;
	}
}

/* Net MD has no check-out information. */
tc_result_t tc_checkout_get_checkout_info(tc_checkout_context_t checkout_context, void *checkout_info_p)
{
	tc_result_t result;

	switch (checkout_context->pd.type) {
	case TC_PD_MSWM:
		result = mswm_checkout_get_checkout_info(checkout_context, checkout_info_p);
		if (result != TC_OK)
			write_log(TC_LOG_ERR, "mswm_checkout_get_checkout_info() tc_result_t = [%d]", result);
		return result;
	case TC_PD_FALCON:
		result = falcon_checkout_get_checkout_info(checkout_context, checkout_info_p);
		if (result != TC_OK)
			write_log(TC_LOG_ERR, "falcon_checkout_get_checkout_info() tc_result_t = [%d]", result);
		return result;
	case TC_PD_VMC:
		result = vmc_checkout_get_checkout_info(checkout_context, checkout_info_p);
		if (result != TC_OK)
			write_log(TC_LOG_ERR, "vmc_checkout_get_checkout_info() tc_result_t = [%d]", result);
		return result;
	case TC_PD_NETMD:
	default:
		write_log(TC_LOG_ERR, "%s() failed. Unknown tc_pd_type_t", __FUNCTION__);
		return TC_ERR_FATAL;
	}
}

tc_result_t tc_checkout_fin_context(tc_checkout_context_t checkout_context, void *checkout_info_p, void *id_p)
{
	tc_result_t result;

	switch (checkout_context->pd.type) {
	case TC_PD_NETMD:
		result = netmd_checkout_fin_context(checkout_context, checkout_info_p, id_p);
		if (result != TC_OK)
			write_log(TC_LOG_ERR, "netmd_checkout_fin_context() tc_result_t = [%d]", result);
		return result;
	case TC_PD_MSWM:
		result = mswm_checkout_fin_context(checkout_context, checkout_info_p, id_p);
		if (result != TC_OK)
			write_log(TC_LOG_ERR, "mswm_checkout_fin_context() tc_result_t = [%d]", result);
		return result;
	case TC_PD_FALCON:
		result = falcon_checkout_fin_context(checkout_context, checkout_info_p, id_p);
		if (result != TC_OK)
			write_log(TC_LOG_ERR, "falcon_checkout_fin_context() tc_result_t = [%d]", result);
		return result;
	case TC_PD_VMC:
		result = vmc_checkout_fin_context(checkout_context, checkout_info_p, id_p);
		if (result != TC_OK)
			write_log(TC_LOG_ERR, "vmc_checkout_fin_context() tc_result_t = [%d]", result);
		return result;
	default:
		write_log(TC_LOG_ERR, "%s() failed. Unknown tc_pd_type_t", __FUNCTION__);
		return TC_ERR_FATAL;
	}
}

tc_result_t tc_checkin(tc_pd_t *pd_p, int ntracks, void *tracks)
{
	tc_result_t result;

	switch (pd_p->type) {
	case TC_PD_NETMD:
		result = netmd_ci(pd_p, ntracks, tracks);
		if (result != TC_OK)
			write_log(TC_LOG_ERR, "netmd_ci() tc_result_t = [%d]", result);
		return result;
	case TC_PD_MSWM:
		result = mswm_ci(pd_p, ntracks, tracks);
		if (result != TC_OK)
			write_log(TC_LOG_ERR, "mswm_checkin() tc_result_t = [%d]", result);
		return result;
	case TC_PD_FALCON:
		result = falcon_ci(pd_p, ntracks, tracks);
		if (result != TC_OK)
			write_log(TC_LOG_ERR, "falcon_checkin() tc_result_t = [%d]", result);
		return result;
	case TC_PD_VMC:
		result = vmc_ci(pd_p, ntracks, tracks);
		if (result != TC_OK)
			write_log(TC_LOG_ERR, "vmc_checkin() tc_result_t = [%d]", result);
		return result;
	default:
		write_log(TC_LOG_ERR, "%s() failed. Unknown tc_pd_type_t", __FUNCTION__);
		return TC_ERR_FATAL;
	}
}
