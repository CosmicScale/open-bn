/*
 * Check-in of tracks from a Net MD recorder: the LCM opens a session with the recorder, every track is checked in
 * on the recorder (its content identifier kept), the recorder then ends the check-in of all the tracks at once and
 * every track is completed with the LCM and the DRM. The check-in goes on with the next track after the failures
 * that concern only one track.
 */
#include <sys/types.h>
#include <stdlib.h>
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_misc.h"
#include "tc_mqt.h"
#include "tc_pd.h"
#include "tc_error_map.h"
#include "pd_drm.h"
#include "ri.h"
#include "netmd_utils.h"
#include "vmc_ci.h"
#include "netmd_co.h"
#include "netmd_ci.h"

/* The state of a check-in from a Net MD recorder: up to drm_data, laid out as netmd_co_data_t. */
typedef struct {
	/* 0x00000 */ u_char unk_00[8];
	/* 0x00008 */ u_char cont[16]; /* the content the LCM completes the check-in with */
	/* 0x00018 */ u_char unk_18[0x4C];
	/* 0x00064 */ int fd; /* the usbpd device */
	/* 0x00068 */ u_char cid[20]; /* the content identifier generated for the track */
	/* 0x0007C */ u_char unk_7C[0xA8];
	/* 0x00124 */ int mqt_fd;
	/* 0x00128 */ u_char unk_128[8];
	/* 0x00130 */ u_int
	    hash_id[2]; /* from the usage rule of the track, what the recorder answers to its check-in */
	/* 0x00138 */ DRMDataForLCM drm_data;
	/* 0x101FC */ u_char **content_ids; /* the content identifiers of the tracks checked in on the recorder */
	/* 0x10200 */ u_char session[0x1000];  /* the session of the LCM with the recorder */
	/* 0x11200 */ int session_size;
	/* 0x11204 */ u_char unk_11204[0x200];
	/* 0x11404 */ int unk_11404;
	/* 0x11408 */ u_char session_response[8]; /* the answer of the recorder to the start of the session */
	/* 0x11410 */ unsigned int ncontent_ids;
} netmd_ci_data_t;

static tc_result_t netmd_device_init(netmd_ci_data_t *data, int ntracks);
static tc_result_t netmd_ci_init(vmc_ci_track_t *track, netmd_ci_data_t *data);
static tc_result_t netmd_ci_progress(netmd_ci_data_t *data, unsigned int netmd_track_no);
static tc_result_t netmd_ci_fin(unsigned int index, netmd_ci_data_t *data, vmc_ci_track_t *track);
static tc_result_t netmd_flush(netmd_ci_data_t *data);
static tc_result_t netmd_device_fin(netmd_ci_data_t *data);

/*
 * Records result as the result of the check-in of track and tells whether the check-in goes on with the next track:
 * TC_OK after the failures that concern only this track, result otherwise. NOTE: unlike vmc_ci_is_continue, a failure
 * that stops the check-in is not recorded.
 */
static tc_result_t netmd_ci_is_continue(tc_result_t result, vmc_ci_track_t *track)
{
	switch (result) {
	case TC_OK:
		track->result = result;
		return result;
	case TC_ERR_MQT_TRACK_CODEC_UNKNOWN:
	case TC_ERR_MQT_TRACK_MEDIA_DATA_UNKNOWN:
	case TC_ERR_RIGHT_CONDITION:
	case TC_ERR_RIGHT_MISMATCH:
	case TC_ERR_RIGHT_CORRUPT:
	case TC_ERR_RIGHT_IO:
	case TC_ERR_RIGHT_NOT_FOUND:
	case TC_ERR_MQT_CORRUPT:
	case TC_ERR_MQT_IO:
		track->result = result;
		return TC_OK;
	default:
		return result;
	}
}

/* Checks in the ntracks tracks of the array tracks from the recorder pd_p. */
tc_result_t netmd_ci(tc_pd_t *pd_p, int ntracks, void *tracks)
{
	netmd_ci_data_t data;
	tc_result_t result;
	int checked_in = 0; /* 1 once a track is checked in on the recorder */
	vmc_ci_track_t *track = (vmc_ci_track_t *)tracks;
	int count;
	unsigned int i;
	int j;

	data.fd = pd_p->fd;
	count = NetMDFileCount(data.fd);
	if (count < 0) {
		return TC_ERR_DEVICE_IO;
	}
	if (count == 0) {
		for (i = 0; i < ntracks; i++) {
			track[i].result = TC_ERR_FATAL;
		}
		return TC_OK;
	}
	data.content_ids = malloc(ntracks * sizeof(u_char *));
	if (data.content_ids == NULL) {
		write_log(TC_LOG_ERR, "%s() memory allocation error(contentIDs)", __FUNCTION__);
		return TC_ERR_OUT_OF_MEM;
	}
	for (i = 0; i < ntracks; i++) {
		data.content_ids[i] = malloc(20);
		if (data.content_ids[i] == NULL) {
			for (j = i - 1; j >= 0; j--) {
				free(data.content_ids[j]);
			}
			free(data.content_ids);
			write_log(TC_LOG_ERR, "%s() memory allocation error(contentIDs[i])", __FUNCTION__);
			return TC_ERR_OUT_OF_MEM;
		}
	}
	data.ncontent_ids = 0;
	result = netmd_device_init(&data, ntracks);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() netmd_device_init() tc_result_t = %d", __FUNCTION__, result);
		goto end;
	}
	for (i = 0; i < ntracks; i++) {
		result = netmd_ci_init(&track[i], &data);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s() netmd_ci_init() tc_result_t = %d", __FUNCTION__, result);
		} else if (track[i].netmd_track_no > count) {
			result = TC_ERR_FATAL;
			write_log(TC_LOG_ERR, "%s() invalide netmd_track_no", __FUNCTION__);
		} else {
			result = netmd_ci_progress(&data, track[i].netmd_track_no);
			if (result != TC_OK) {
				write_log(TC_LOG_ERR, "%s() netmd_ci_progress() tc_result_t = %d", __FUNCTION__,
				    result);
			}
		}
		result = netmd_ci_is_continue(result, &track[i]);
		if (result != TC_OK) {
			goto error;
		}
		if (track[i].result == TC_OK) {
			checked_in = 1;
		}
	}
	if (!checked_in) {
		goto error;
	}
	result = netmd_flush(&data);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() netmd_flush() tc_result_t = %d", __FUNCTION__, result);
		goto error;
	}
	for (i = 0; i < ntracks; i++) {
		result = netmd_ci_fin(i, &data, &track[i]);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s() netmd_ci_fin() tc_result_t = %d", __FUNCTION__, result);
		}
		result = netmd_ci_is_continue(result, &track[i]);
		if (result != TC_OK) {
			goto error;
		}
	}
	result = netmd_device_fin(&data);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() netmd_device_fin tc_result_t = %d", __FUNCTION__, result);
		goto error;
	}
	for (i = 0; i < ntracks; i++) {
		free(data.content_ids[i]);
	}
	free(data.content_ids);
	return result;

error:
	NetMDTerminate(data.fd, 0);
	NetMDSendRecv(data.fd, NETMD_AUTHENTICATION_END, NULL, 0, 0, 0);
end:
	for (i = 0; i < ntracks; i++) {
		free(data.content_ids[i]);
	}
	free(data.content_ids);
	return result;
}

/* Opens the session of the LCM with the recorder of data. A failure ends the session with the recorder. */
static tc_result_t netmd_device_init(netmd_ci_data_t *data, int ntracks)
{
	u_char session_start[NETMD_SESSION_START_SIZE];
	u_char ekb[4096];
	size_t ekb_size;
	tc_result_t result;

	if (!NetMDSendRecv(data->fd, NETMD_AUTHENTICATION_START, NULL, 0, 0, 0)) {
		write_log(TC_LOG_ERR, "%s() NetMDSendRecv(AUTHENTICATION_START) is failed", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	result = netmd_send_local_ekb((struct netmd_context *)data);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() netmd_send_local_ekb() tc_result_t = %d", __FUNCTION__, result);
		goto error;
	}
	memset(session_start, 0, sizeof(session_start));
	memset(data->session_response, 0, sizeof(data->session_response));
	result = get_and_check_ekb(NETMD_EKB_CAPABILITY, NETMD_EKB_CAPABILITY, ekb, &ekb_size);
	if (result != TC_OK) {
		/* NOTE: bug: no function name for the %s, the result takes its place */
		write_log(TC_LOG_ERR, "%s() get_and_check_ekb() tc_result_t = %d", result);
		goto error;
	}
	result = tc_error_map(lcm_netmd_checkin_begin(data->session, &data->session_size, data->unk_11204,
	                          &data->unk_11404, ekb, ekb_size, session_start),
	    "lcm_netmd_checkin_begin()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() lcm_netmd_checkin_begin()", __FUNCTION__);
		goto error;
	}
	session_start[8] = 1;
	session_start[9] = 0;
	if (!NetMDSendRecv(data->fd, NETMD_SESSION_START, session_start, sizeof(session_start), data->session_response,
	        sizeof(data->session_response))) {
		write_log(TC_LOG_ERR, "%s() NetMDSendRecv(SESSION_START) is failed", __FUNCTION__);
		result = TC_ERR_DEVICE_IO;
		goto error;
	}
	return TC_OK;

error:
	NetMDTerminate(data->fd, 0);
	NetMDSendRecv(data->fd, NETMD_AUTHENTICATION_END, NULL, 0, 0, 0);
	return result;
}

/* Checks that track is an ATRAC3 track the recorder can play and initializes the DRM with its usage rule. */
static tc_result_t netmd_ci_init(vmc_ci_track_t *track, netmd_ci_data_t *data)
{
	char secinfo[10240];
	tc_cid_t cid;
	tc_at3_info_t at3_info;
	tc_icv_handle_t colist_handle;
	tc_result_t result;

	result = check_mqt_netmd(track->mqt_context, track->track_no, &at3_info);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() check_mqt() tc_result_t = %d", __FUNCTION__, result);
		return result;
	}
	if (!get_mqt_secinfo(track->mqt_context, track->track_no, secinfo, (size_t *)&data->drm_data.sinfo_size)) {
		return TC_ERR_MQT_CORRUPT;
	}
	data->drm_data.sinfo = secinfo;
	data->drm_data.ftable.mqt_sec_info_p = data->drm_data.sinfo;
	data->drm_data.ftable.mqt_sec_info_size = data->drm_data.sinfo_size;
	result = get_track_cid(track->mqt_context, track->track_no, cid);
	if (result != TC_OK) {
		return result;
	}
	result = pd_drm_init(track->ur_path, cid, &data->drm_data, &colist_handle);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() pd_drm_init() tc_result_t = %d", __FUNCTION__, result);
		return result;
	}
	data->drm_data.ftable.uright_p = data->drm_data.ur_data;
	data->drm_data.ftable.uright_size = data->drm_data.ur_size;
	result = pd_get_encck(5, &data->drm_data);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() pd_get_encck() tc_result_t = %d", __FUNCTION__, result);
		goto fin;
	}
	result = tc_error_map(lcm_vmc_generate_cid(&data->drm_data, data->cid, 20), "lcm_vmc_generate_cid()");
	if (result != TC_OK) {
		/* NOTE: bug: no function name for the %s */
		write_log(TC_LOG_ERR, "%s() lcm_vmc_generate_cid()");
		goto fin;
	}
	memcpy(data->cont, "\x01\x0f\x50\x00\x00\x06\x00\x00\x00\x00\x00\x00\x00\x00\x00\x01", 16);
	memcpy(data->hash_id, track->ur->hash_id, sizeof(data->hash_id));
	data->mqt_fd = track->mqt_context->fd;
	result = pd_drm_fin(&data->drm_data, colist_handle);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. pd_drm_fin()", __FUNCTION__);
		return result;
	}
	return TC_OK;

fin:
	pd_drm_fin(&data->drm_data, colist_handle);
	return result;
}

/*
 * Checks in on the recorder of data its track netmd_track_no, and keeps the content identifier of the track: the LCM
 * takes the answer of the recorder, with a new EKB unless the recorder answers the hash of the usage rule.
 */
static tc_result_t netmd_ci_progress(netmd_ci_data_t *data, unsigned int netmd_track_no)
{
	u_char response[8];
	u_char be[4];
	u_char ekb[4096];
	size_t ekb_size;
	tc_result_t result;

	memset(response, 0, sizeof(response));
	BE_Write4(be, netmd_track_no);
	if (!NetMDSendRecv(data->fd, NETMD_MULTI_CHECK_IN, be, sizeof(be), response, sizeof(response))) {
		write_log(TC_LOG_ERR, "%s() NetMDSendRecv(MULTI_CHECK_IN(stack)) is failed", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	if (memcmp(response, data->hash_id, sizeof(response)) == 0) {
		result = tc_error_map(lcm_netmd_checkin_next2(data->session, &data->session_size, response),
		    "lcm_netmd_checkin_next2");
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s() failed. lcm_netmd_checkin_next2()", __FUNCTION__);
			return result;
		}
	} else {
		result = get_and_check_ekb(NETMD_EKB_CAPABILITY, NETMD_EKB_CAPABILITY, ekb, &ekb_size);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s() get_and_check_ekb() tc_result_t = %d", __FUNCTION__, result);
			return result;
		}
		result = tc_error_map(lcm_netmd_checkin_next(data->session, &data->session_size, data->unk_11204,
		                          &data->unk_11404, ekb, ekb_size, response, data->hash_id),
		    "lcm_netmd_checkin_next()");
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s() lcm_netmd_checkin_next()", __FUNCTION__);
			return result;
		}
	}
	memcpy(data->content_ids[data->ncontent_ids++], data->cid, sizeof(data->cid));
	return TC_OK;
}

/*
 * Completes the check-in of track, the index-th of the check-in, with the LCM and the DRM, if the recorder checked
 * it in.
 */
static tc_result_t netmd_ci_fin(unsigned int index, netmd_ci_data_t *data, vmc_ci_track_t *track)
{
	char secinfo[10240];
	tc_cid_t cid;
	tc_icv_handle_t colist_handle;
	tc_result_t result;

	if (track->result != TC_OK) {
		return track->result;
	}
	if (!get_mqt_secinfo(track->mqt_context, track->track_no, secinfo, (size_t *)&data->drm_data.sinfo_size)) {
		write_log(TC_LOG_ERR, "%s() error. get_mqt_secinfo()", __FUNCTION__);
		result = TC_ERR_MQT_CORRUPT;
		goto end;
	}
	data->drm_data.sinfo = secinfo;
	data->drm_data.ftable.mqt_sec_info_p = data->drm_data.sinfo;
	data->drm_data.ftable.mqt_sec_info_size = data->drm_data.sinfo_size;
	result = get_track_cid(track->mqt_context, track->track_no, cid);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() error. get_track_cid()", __FUNCTION__);
		goto end;
	}
	result = pd_drm_init(track->ur_path, cid, &data->drm_data, &colist_handle);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() pd_drm_init()", __FUNCTION__);
		goto end;
	}
	data->drm_data.ftable.uright_p = data->drm_data.ur_data;
	data->drm_data.ftable.uright_size = data->drm_data.ur_size;
	result = pd_get_encck(5, &data->drm_data);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() pd_get_encck() failed", __FUNCTION__);
		goto fin;
	}
	result = tc_error_map(lcm_vmc_generate_cid(&data->drm_data, data->cid, 20), "lcm_vmc_generate_cid()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() lcm_vmc_generate_cid() failed", __FUNCTION__);
		goto fin;
	}
	result = tc_error_map(
	    lcm_netmd_checkin_complete2(data->cont, data->content_ids[index], track->ur->hash_id, &data->drm_data),
	    "lcm_netmd_checkin_complete2()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() lcm_netmd_checkin_complete2() failed", __FUNCTION__);
		goto fin;
	}
	result = pd_drm_complete(5, &data->drm_data, colist_handle);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() pd_drm_complete() tc_result_t = %d", __FUNCTION__, result);
		goto fin;
	}
	if ((result = pd_drm_fin(&data->drm_data, colist_handle)) != TC_OK) {
		/* the check-in is complete: a failure of the end of the DRM does not fail it */
		write_log(TC_LOG_ERR, "%s() failed. pd_drm_fin()", __FUNCTION__);
		result = TC_OK;
	}
	if (result == TC_OK) {
		track->result = result;
		return result;
	}

fin:
	pd_drm_fin(&data->drm_data, colist_handle);
end:
	return result;
}

/* Ends the check-in of the tracks on the recorder of data, and with the LCM. */
static tc_result_t netmd_flush(netmd_ci_data_t *data)
{
	u_char check_in[8];
	u_char ekb[4096];
	size_t ekb_size;
	tc_result_t result;

	memset(check_in, 0, sizeof(check_in));
	if (!NetMDSendRecv(data->fd, NETMD_CHECK_IN, NULL, 0, check_in, sizeof(check_in))) {
		write_log(TC_LOG_ERR, "%s() NetMDSendRecv(CHECK_IN) is failed", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	result = get_and_check_ekb(NETMD_EKB_CAPABILITY, NETMD_EKB_CAPABILITY, ekb, &ekb_size);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() get_and_check_ekb() tc_result_t = %d", __FUNCTION__, result);
		return result;
	}
	result = tc_error_map(lcm_netmd_checkin_complete1(data->session, &data->session_size, ekb, ekb_size,
	                          data->content_ids, data->session_response, check_in),
	    "lcm_netmd_checkin_complete1()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() lcm_netmd_checkin_complete1() HashMac1 maybe invalid", __FUNCTION__);
		return result;
	}
	return TC_OK;
}

/* Ends the session with the recorder of data. */
static tc_result_t netmd_device_fin(netmd_ci_data_t *data)
{
	u_char session_end[2];

	session_end[0] = 1;
	session_end[1] = 0;
	if (!NetMDSendRecv(data->fd, NETMD_SESSION_END, session_end, sizeof(session_end), NULL, 0)) {
		write_log(TC_LOG_ERR, "%s() NetMDSendRecv(SESSION_END) failed", __FUNCTION__);
	}
	if (!NetMDSendRecv(data->fd, NETMD_AUTHENTICATION_END, NULL, 0, NULL, 0)) {
		/* NOTE: the message of the end of the session */
		write_log(TC_LOG_ERR, "%s() NetMDSendRecv(SESSION_END) failed", __FUNCTION__);
	}
	return TC_OK;
}
