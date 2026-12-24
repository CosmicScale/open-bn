/*
 * Helpers of the check-out to a Net MD recorder and the check-in from it: the newest EKB of a capability, the
 * local EKB of the leaf of the recorder, and the check of a track against the bit rates the recorder plays.
 */
#include <sys/types.h>
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_mqt.h"
#include "tc_ekbman.h"
#include "tc_get_contents_info.h"
#include "tc_netmd_get_info.h"
#include "mqt_utils.h"
#include "netmd_utils.h"

/* The size of the leaf ID of a recorder and of the buffer of its local EKB. */
#define NETMD_LEAF_ID_SIZE 8
#define NETMD_LOCAL_EKB_MAX 1024

/* Copies the newest EKB of the capability cap1, cap2 to ekb and sets *size to its size. */
tc_result_t get_and_check_ekb(u_char cap1, u_char cap2, unsigned char *ekb, size_t *size)
{
	u_int version;
	tc_result_t result;

	if ((result = tc_ekb_getNewestVersion(cap1, cap2, &version)) != TC_OK) {
		write_log(TC_LOG_ERR, "%s() tc_ekb_getNewestVersion() tc_result_t = %d", __FUNCTION__, result);
		return result;
	}
	if (version == 0) {
		write_log(TC_LOG_ERR, "%s not found ekb of capability = %d", __FUNCTION__, cap1);
		return TC_ERR_EKB;
	}
	if ((result = tc_ekb_getImage(version, ekb, size)) != TC_OK) {
		write_log(TC_LOG_ERR, "%s() tc_ekb_getImage() tc_result_t = %d", __FUNCTION__, result);
		return result;
	}
	return TC_OK;
}

/* Sends the recorder of netmd_context the local EKB of its leaf, made from the newest Net MD EKB. */
tc_result_t netmd_send_local_ekb(struct netmd_context *netmd_context)
{
	char leaf_id[NETMD_LEAF_ID_SIZE];
	u_char lekb[NETMD_LOCAL_EKB_MAX];
	u_int version;
	int lekb_size;
	tc_result_t result;

	memset(leaf_id, 0, sizeof(leaf_id));
	if (!NetMDSendRecv(netmd_context->fd, NETMD_GET_LEAF_ID, NULL, 0, leaf_id, sizeof(leaf_id))) {
		write_log(TC_LOG_ERR, "%s() NetMDSendRecv(GET_LEAF_ID) is failed", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	memset(lekb, 0, sizeof(lekb));
	if ((result = tc_ekb_getNewestVersion(NETMD_EKB_CAPABILITY, NETMD_EKB_CAPABILITY, &version)) != TC_OK) {
		write_log(TC_LOG_ERR, "%s() tc_ekb_getNewestVersion() tc_result_t = %d", __FUNCTION__, result);
		return result;
	}
	lekb_size = sizeof(lekb);
	if ((result = tc_ekb_getLocalImage(version, leaf_id, lekb, &lekb_size)) != TC_OK) {
		write_log(TC_LOG_ERR, "%s() tc_ekb_getLocalImage() tc_result_t = %d", __FUNCTION__, result);
		return result;
	}
	if (!NetMDSendRecv(netmd_context->fd, NETMD_SEND_LOCAL_EKB, lekb, lekb_size, NULL, 0)) {
		write_log(TC_LOG_ERR, "%s() NetMDSendRecv(SEND_LOCAL_EKB) is failed", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	return TC_OK;
}

/*
 * Checks that the track track_no of mqt_context can go to a Net MD recorder: an ATRAC3 audio track at a bit rate
 * it plays. Its ATRAC3 information goes to *at3_info_p.
 */
tc_result_t check_mqt_netmd(tc_mqt_context_t mqt_context, unsigned int track_no, tc_at3_info_t *at3_info_p)
{
	tc_result_t result;

	if ((result = check_mqt(mqt_context, track_no)) != TC_OK) {
		write_log(TC_LOG_ERR, "%s() check_mqt() tc_result_t = %d", __FUNCTION__, result);
		return result;
	}
	if ((result = tc_get_audio_info(mqt_context, track_no, at3_info_p)) != TC_OK) {
		write_log(TC_LOG_ERR, "%s() tc_get_audio_info() tc_result_t = %d", __FUNCTION__, result);
		return result;
	}
	switch (at3_info_p->bitrate) {
	case TC_AT3_BITRATE_66K:
	case TC_AT3_BITRATE_105K:
	case TC_AT3_BITRATE_132K:
		return TC_OK;
	default:
		write_log(TC_LOG_ERR, "%s() This track is device unsupported bitrate", __FUNCTION__);
		return TC_ERR_DEVICE_UNSUPPORTED_BITRATE;
	}
}
