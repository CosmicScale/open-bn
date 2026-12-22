/*
 * Check-out of a track to a Net MD recorder: the LCM opens a session with the recorder and sends it the content
 * key, the recorder is told the size and the format of the track, every call then converts the next block of the
 * MQT track and sends it, and the end of the check-out completes it with the LCM and the DRM and writes the titles
 * of the track.
 */
#include <sys/types.h>
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_misc.h"
#include "tc_error_map.h"
#include "pd_drm.h"
#include "pd_utils.h"
#include "netmd_utils.h"
#include "netmd_co_context.h"
#include "netmd_co.h"

/* The largest block of ATRAC3 data sent to the recorder at a time, and what a block adds to it. */
#define NETMD_CO_BLOCK_MAX 0x4000
#define NETMD_CO_BLOCK_HEADER 8
#define NETMD_CO_BLOCK_OVERHEAD 24

/* The size of the session data the recorder gives at its start, and of the content key. */
#define NETMD_SESSION_RESPONSE_SIZE 8
#define NETMD_CONTENTS_KEY_SIZE 33

/*
 * Converts the next size bytes of the track track_no of the MQT file api to a block in buf, and sets *size_p to the
 * size of the block.
 */
static tc_result_t mqt_to_msa_convert(netmd_co_data_t *data, unsigned int track_no, tc_mqt_wrapper_t api,
    unsigned int size, u_char *buf, int *size_p)
{
	u_char seed[8] = "omg_seed";
	u_char *su_data;
	unsigned int su_size;
	tc_result_t result;
	int line;

	if (data->remain == data->track_size) {
		memset(data->mqt_icv, 0, sizeof(data->mqt_icv));
		memset(data->msa_icv, 0, sizeof(data->msa_icv));
	}
	*size_p = size + NETMD_CO_BLOCK_OVERHEAD;
	result = get_data_for_co_by_su(TC_TRUE, NULL, 0, track_no, &su_data, &su_size, api);
	if (result != TC_OK) {
		line = __LINE__;
		goto end;
	}
	if (su_size != size) {
		line = __LINE__;
		result = TC_ERR_MQT_IO;
		goto end;
	}
	result = tc_error_map(lcm_conv_mqt_to_msa(seed, data->msa_icv, su_data, size, data->mqt_icv,
	                          &data->drm_data.drm_session, buf + NETMD_CO_BLOCK_HEADER),
	    "lcm_conv_mqt_to_msa()");
	if (result != TC_OK) {
		line = __LINE__;
		goto end;
	}
	memset(buf, 0, 4);
	BE_Write4(buf + 4, size);
	return TC_OK;

end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/*
 * Converts the next block of the track track_no of the MQT file api to buf, sets *size_p to its size and
 * *progress_p to the bytes of the track it holds. Nothing is left once the whole track is converted.
 */
static tc_result_t read_data_convert_netmd(netmd_co_data_t *data, unsigned int track_no, tc_mqt_wrapper_t api,
    u_char *buf, int *size_p, unsigned int *progress_p)
{
	int size;
	tc_result_t result;

	if (data->remain > 0) {
		size = data->at3_param.block_size;
		if (data->remain < size) {
			size = data->remain;
		}
		result = mqt_to_msa_convert(data, track_no, api, size, buf, size_p);
		if (result != TC_OK) {
			return result;
		}
		data->remain -= size;
		data->converted += size;
		*progress_p = size;
	}
	return TC_OK;
}

/* Opens the session of the LCM with the recorder and sends it the content key of the track. */
static tc_result_t netmd_attempt_checkout(netmd_co_data_t *data)
{
	u_char session_start[NETMD_SESSION_START_SIZE];
	u_char session_response[NETMD_SESSION_RESPONSE_SIZE];
	u_char contents_key[NETMD_CONTENTS_KEY_SIZE];
	u_char ekb[4096];
	size_t ekb_size;
	tc_result_t result;

	memset(session_start, 0, sizeof(session_start));
	memset(session_response, 0, sizeof(session_response));
	result = tc_error_map(lcm_netmd_checkout_attempt1(&data->drm_data.drm_session, data->session,
	                          &data->session_size, session_start, data->cid),
	    "lcm_netmd_checkout_attempt1()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() lcm_netmd_checkout_attempt1()", __FUNCTION__);
		return result;
	}
	if (!NetMDSendRecv(data->fd, NETMD_SESSION_START, session_start, sizeof(session_start), session_response,
	        sizeof(session_response))) {
		write_log(TC_LOG_ERR, "%s() NetMDSendRecv(SESSION_START) is failed", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	memset(contents_key, 0, sizeof(contents_key));
	result = get_and_check_ekb(NETMD_EKB_CAPABILITY, NETMD_EKB_CAPABILITY, ekb, &ekb_size);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() get_and_check_ekb() tc_result_t = %d", __FUNCTION__, result);
		return result;
	}
	result = tc_error_map(lcm_netmd_checkout_attempt2(data->session, &data->session_size, ekb, ekb_size,
	                          contents_key, session_response),
	    "lcm_netmd_checkout_attempt2()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() lcm_netmd_checkout_attempt2()", __FUNCTION__);
		return result;
	}
	contents_key[32] = 0;
	if (!NetMDSendRecv(data->fd, NETMD_SEND_CONTENTS_KEY, contents_key, sizeof(contents_key), NULL, 0)) {
		write_log(TC_LOG_ERR, "%s() NetMDSendRecv(SEND_CONTENTS_KEY) is failed", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	return TC_OK;
}

/*
 * Starts the check-out of data: the recorder receives its local EKB and the content key, then the size and the
 * format of the track. A failure ends the session with the recorder.
 */
tc_result_t netmd_co_init(netmd_co_data_t *data)
{
	u_char be[4];
	u_int record[3];
	u_char response[1];
	int size;
	int total;
	tc_result_t result;

	result = netmd_send_local_ekb((struct netmd_context *)data);
	if (result != TC_OK) {
		goto end;
	}
	result = netmd_attempt_checkout(data);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() netmd_attempt_checkout() tc_result_t = %d", __FUNCTION__, result);
		goto end;
	}
	size = data->track_size;
	data->remain = size;
	if (data->unk_120) {
		total = size + data->block_count * NETMD_CO_BLOCK_OVERHEAD;
		memset(record, 0, sizeof(record));
		BE_Write4(be, size);
		memcpy(&record[0], be, sizeof(be));
		BE_Write4(be, total);
		memcpy(&record[1], be, sizeof(be));
		switch ((int)data->at3_param.kbps) {
		case 66:
			data->format = NETMD_RECORD_ATRAC3_66;
			break;
		case 105:
			data->format = NETMD_RECORD_ATRAC3_105;
			break;
		case 132:
			data->format = NETMD_RECORD_ATRAC3_132;
			break;
		default:
			/* NOTE: bug: no function name for the %s, the bit rate takes its place */
			write_log(TC_LOG_ERR, "%s() failed. not supported bitrate for CO: %d", data->at3_param.kbps);
			result = TC_ERR_DEVICE_UNSUPPORTED_BITRATE;
			goto end;
		}
		BE_Write4(be, data->format);
		memcpy(&record[2], be, sizeof(be));
		if (data->format == 0) {
			result = TC_ERR_DEVICE_UNSUPPORTED_BITRATE;
			total = 0;
		}
		if (!NetMDSendRecv(data->fd, NETMD_RECORD_OBJECT, record, sizeof(record), response, sizeof(response))) {
			write_log(TC_LOG_ERR, "%s() NetMDSendRecv(RECORD_OBJECT) is failed", __FUNCTION__);
			result = TC_ERR_DEVICE_IO;
			goto end;
		}
	}
	if (data->unk_120) {
		return TC_OK;
	}
	result = TC_ERR_FATAL;

end:
	NetMDTerminate(data->fd, 0);
	if (!NetMDSendRecv(data->fd, NETMD_AUTHENTICATION_END, NULL, 0, 0, 0)) {
		write_log(TC_LOG_ERR, "%s() NetMDSendRecv(AUTHENTICATION_END) failed", __FUNCTION__);
	}
	return result;
}

/*
 * Sends the next block of the check-out context checkout_context to the recorder and sets *progress_p to the bytes
 * of the track it holds. A failure ends the session with the recorder.
 */
tc_result_t netmd_checkout_progress(tc_checkout_context_t checkout_context, unsigned int *progress_p)
{
	netmd_checkout_context_t *context = (netmd_checkout_context_t *)checkout_context;
	u_char buf[NETMD_CO_BLOCK_MAX + NETMD_CO_BLOCK_OVERHEAD];
	int size;
	tc_result_t result;

	if (context->data.unk_120) {
		result = read_data_convert_netmd(&context->data, context->common.track_no,
		    context->common.mqt_context->mqt_wrapper, buf, &size, progress_p);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s() failed. read_data_convert_netmd()", __FUNCTION__);
			goto error;
		}
		if (size != 0) {
			if (!NetMDSendRecv(context->data.fd, NETMD_SEND_CONTENTS_DATA, buf, size, NULL, 0)) {
				write_log(TC_LOG_ERR, "%s() failed. NetMDSendRecv(SEND_CONTENTS_DATA)", __FUNCTION__);
				result = TC_ERR_DEVICE_IO;
				goto error;
			}
		}
	}
	context->state = 1;
	return TC_OK;

error:
	context->state = 0;
	NetMDTerminate(context->data.fd, 0);
	NetMDSendRecv(context->data.fd, NETMD_AUTHENTICATION_END, NULL, 0, 0, 0);
	return result;
}

/* Ends the check-out of data with the LCM, the DRM and the recorder, and closes the session with the recorder. */
tc_result_t netmd_complete_checkout(netmd_co_data_t *data, tc_icv_handle_t colist_handle)
{
	u_char check_out[8];
	u_char session_end[2];
	tc_result_t result;

	memset(check_out, 0, sizeof(check_out));
	result = tc_error_map(lcm_netmd_checkout_complete1(data->session, &data->session_size, data->hash_id, check_out,
	                          data->record_response, data->cid),
	    "lcm_netmd_checkout_complete1()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. lcm_netmd_checkout_complete1()", __FUNCTION__);
		goto end;
	}
	result = tc_error_map(lcm_netmd_checkout_complete2(data->session, data->session_size, data->cid, data->hash_id,
	                          data->cont, &data->drm_data),
	    "lcm_netmd_checkout_complete2()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. lcm_netmd_checkout_complete2()", __FUNCTION__);
		goto end;
	}
	result = pd_drm_complete(4, &data->drm_data, colist_handle);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. pd_drm_complete()", __FUNCTION__);
		goto end;
	}
	result =
	    tc_error_map(lcm_netmd_checkout_complete3(check_out, &data->drm_data), "lcm_netmd_checkout_complete3()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. lcm_netmd_checkout_complete3()", __FUNCTION__);
		goto end;
	}
	if (!NetMDSendRecv(data->fd, NETMD_CHECK_OUT, check_out, sizeof(check_out), NULL, 0)) {
		write_log(TC_LOG_ERR, "%s() NetMDSendRecv(CHECK_OUT) is failed", __FUNCTION__);
		result = TC_ERR_DEVICE_IO;
		goto end;
	}
	memset(session_end, 0, sizeof(session_end));
	session_end[0] = 0;
	if (!NetMDSendRecv(data->fd, NETMD_SESSION_END, session_end, sizeof(session_end), NULL, 0)) {
		write_log(TC_LOG_ERR, "%s() NetMDSendRecv(SESSION_END) is failed", __FUNCTION__);
	}
	return TC_OK;

end:
	return result;
}

/*
 * Ends the sending of the track of the check-out context: the recorder records it, then takes its titles. id_p[0]
 * and id_p[1] tell whether the single-byte and the double-byte title were written.
 */
tc_result_t netmd_co_fin(netmd_checkout_context_t *context, void *checkout_info_p, u_int *id_p)
{
	if (!NetMDSendRecv(context->data.fd, NETMD_SEND_CONTENTS_DATA, NULL, 0, NULL, 0)) {
		write_log(TC_LOG_ERR, "%s() NetMDSendRecv(SEND_CONTENTS_DATA) is failed", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	memset(context->data.record_response, 0, sizeof(context->data.record_response));
	if (!NetMDSendRecv(context->data.fd, NETMD_RECORD_OBJECT_RESPONSE, NULL, 0, context->data.record_response,
	        sizeof(context->data.record_response))) {
		write_log(TC_LOG_ERR, "%s() NetMDSendRecv(RECORD_OBJECT_RESPONSE) is failed.", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	id_p[1] = 1;
	if (context->track_name.title != NULL) {
		if (!NetMDWriteMusicTitle(context->data.fd, context->data.track, context->track_name.title,
		        context->data.format, 0, 3)) {
			write_log(TC_LOG_ERR, "%s() NetMDWriteMusicTitle(2byte) is failed.", __FUNCTION__);
			id_p[1] = 0;
		}
	}
	id_p[0] = 1;
	if (context->track_name.half_title != NULL) {
		if (!NetMDWriteMusicTitle(context->data.fd, context->data.track, context->track_name.half_title,
		        context->data.format, 1, 0)) {
			write_log(TC_LOG_ERR, "%s() NetMDWriteMusicTitle(1byte) is failed.", __FUNCTION__);
			id_p[0] = 0;
		}
	}
	return TC_OK;
}
