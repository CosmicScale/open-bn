/*
 * Check-out of a track to a Memory Card (VMC) or a Falcon device: the first call completes the
 * check-out with the LCM and the DRM and prepares the device, every call then sends the next block
 * of the track. The device takes the track in whole blocks: what is read beyond a block is kept for
 * the next one, and the last block is padded with zeros.
 */
#include <sys/types.h>
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_internal.h"
#include "pd_drm.h"
#include "ri.h"
#include "pd_utils.h"
#include "vmc_co.h"

/*
 * Sends the next block of the check-out context checkout_context to the device and adds the bytes sent to
 * *progress_p.
 */
tc_result_t vmc_checkout_progress(tc_checkout_context_t checkout_context, unsigned int *progress_p)
{
	vmc_checkout_context_t *context = (vmc_checkout_context_t *)checkout_context;
	static u_char vmch[512] __attribute__((aligned(64)));
	tc_result_t result;
	int size;
	u_char buf[VMC_CO_BLOCK_MAX];

	if (context->data.state == VMC_CO_STATE_INIT) {
		if (context->pd.type == TC_PD_VMC) {
			memset(vmch, 0, sizeof(vmch));
			if ((result = tc_error_map(lcm_vmc_get_time_restrict_mac(&context->data.drm_data.drm_session,
			                               vmch + 384, vmch + 388, vmch + 392),
			         "lcm_vmc_get_time_restrict_mac()"))
			    != TC_OK) {
				write_log(TC_LOG_ERR, "%s() %d lcm_vmc_get_time_restrict_mac() tc_result_t = %d",
				    __FUNCTION__, __LINE__, result);
				goto error;
			}
		}
		if ((result = tc_error_map(lcm_vmc_co_complete(context->data.mgid, &context->data.drm_data),
		         "lcm_vmc_co_complete()"))
		    != TC_OK) {
			write_log(TC_LOG_ERR, "%s() %d failed. lcm_vmc_co_complete() tc_result_t = %d", __FUNCTION__,
			    __LINE__, result);
			goto error;
		}
		if ((result = pd_drm_complete(2, &context->data.drm_data, context->colist_handle)) != TC_OK) {
			write_log(TC_LOG_ERR, "%s() %d failed. pd_drm_complete() tc_result_t = %d", __FUNCTION__,
			    __LINE__, result);
			goto error;
		}
		context->data.state = VMC_CO_STATE_COMPLETE;

		if (context->pd.type == TC_PD_VMC) {
			if ((result = vmc_co_send_data_prepare(context, &context->track_name, (VMCFileInfo *)vmch))
			    != TC_OK) {
				write_log(TC_LOG_ERR, "%s() %d failed. vmc_co_send_data_prepare() tc_result_t = %d",
				    __FUNCTION__, __LINE__, result);
				goto error;
			}
		} else {
			if ((result = falcon_co_send_data_prepare((struct falcon_co_context *)context,
			         (struct falcon_track_name *)&context->track_name))
			    != TC_OK) {
				write_log(TC_LOG_ERR, "%s() %d failed. falcon_co_send_data_prepare() tc_result_t = %d",
				    __FUNCTION__, __LINE__, result);
				goto error;
			}
		}
		context->data.state = VMC_CO_STATE_SEND;
	}

	memset(buf, 0, sizeof(buf));
	if ((result = vmc_store_buffer_for_alignment(&context->data, context->mqt_context->mqt_wrapper,
	         context->track_no, buf, &size))
	    != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d failed. vmc_store_buffer_for_alignment() tc_result_t = %d", __FUNCTION__,
		    __LINE__, result);
		goto error;
	}
	if (context->pd.type == TC_PD_VMC) {
		if ((result = vmc_co_send_data(context, buf, &size)) != TC_OK) {
			write_log(TC_LOG_ERR, "%s() %d failed. vmc_co_send_data() tc_result_t = %d", __FUNCTION__,
			    __LINE__, result);
			goto error;
		}
	} else {
		if ((result = falcon_co_send_data((struct falcon_co_context *)context, buf, &size)) != TC_OK) {
			write_log(TC_LOG_ERR, "%s() %d failed. falcon_co_send_data() tc_result_t = %d", __FUNCTION__,
			    __LINE__, result);
			goto error;
		}
	}

	context->data.sent_size += size;
	*progress_p = size + context->data.header_size;
	context->data.header_size = 0;
	if (context->data.sent_size >= context->data.total_size) {
		context->data.state = VMC_CO_STATE_INIT;
	}
	context->valid = TC_TRUE;
	return TC_OK;

error:
	context->valid = TC_FALSE;
	return result;
}

/*
 * Fills buf with the next block of the track for the device and sets *size_p to its size: first what
 * the previous block left, then the sound units read from the track; what does not fit is kept in
 * data->rest. The last block is padded with zeros.
 */
tc_result_t vmc_store_buffer_for_alignment(vmc_co_data_t *data, tc_mqt_wrapper_t api, unsigned int track_no,
    u_char *buf, int *size_p)
{
	unsigned int rest;
	tc_result_t result;

	*size_p = 0;
	if (data->sent_size >= data->total_size) {
		return TC_OK;
	}
	rest = data->total_size - data->sent_size;
	if (rest > VMC_CO_BLOCK_MAX) {
		rest = VMC_CO_BLOCK_MAX;
	}

	if (data->rest_size != 0) {
		memcpy(buf, data->rest, data->rest_size);
		*size_p += data->rest_size;
		rest -= data->rest_size;
		data->rest_size = 0;
	}

	while (rest != 0) {
		u_char *su_data;
		unsigned int su_size;

		if (data->sent_size - data->header_offset + *size_p >= data->data_end) {
			memset(buf + *size_p, 0, rest);
			*size_p += rest;
			break;
		}
		if ((result = get_data_for_co_by_su(TC_TRUE, NULL, 0, track_no, &su_data, &su_size, api)) != TC_OK) {
			write_log(TC_LOG_ERR, "%s() %d failed. get_data_for_co_by_su() tc_result_t = %d", __FUNCTION__,
			    __LINE__, result);
			return result;
		}
		if (rest < su_size) {
			memcpy(buf + *size_p, su_data, rest);
			*size_p += rest;
			data->rest_size = su_size - rest;
			memcpy(data->rest, su_data + rest, su_size - rest);
			return TC_OK;
		}
		memcpy(buf + *size_p, su_data, su_size);
		rest -= su_size;
		*size_p += su_size;
	}
	return TC_OK;
}
