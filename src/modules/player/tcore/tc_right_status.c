/*
 * Status of the usage right of an MQT track (how long and how many times it may still be played and
 * checked out), and whether a usage right belongs to a track at all.
 */
#include "tc_types.h"
#include "ri_right_parser.h"
#include "ri.h"
#include "tc_log.h"
#include "tc_dataloader.h"
#include "tc_mqt.h"
#include "tc_icvman.h"
#include "tc_cid.h"
#include <fcntl.h>
#include <string.h>
#include "tc_right_status.h"

static tc_result_t ri_right_match(tc_mqt_context_t mqt_context, unsigned int track_no, UsageRightWrapping *ur_p,
    tc_bool_t *match_flag_p);
static void i_init_right_status(tc_right_status_t *right_status_p);

/* A period or a count the usage right does not limit. */
#define UNLIMITED 0x7fffffff

/*
 * Reads the status of the usage right at ur_path for track track_no of the open MQT file
 * mqt_context into *right_status_p.
 *
 * The usage right is a file of its own: it is loaded and decoded, checked against the track (its
 * usage rules ID must name the content of the track and its condition must hold for the parameters
 * of the right and of the track), and the static part of the status (what the right allows, its
 * periods and counts) is taken from it. The counts already used are kept by the SAL in the usage
 * status of the service, which is queried with the usage right and searched for the content ID of
 * the track.
 *
 * Returns TC_OK, or:
 *   TC_ERR_RIGHT_NOT_FOUND, TC_ERR_RIGHT_IO   the usage right cannot be read;
 *   TC_ERR_OUT_OF_MEM                          no memory to load it;
 *   TC_ERR_RIGHT_MISMATCH                      the usage right is not the one of the track;
 *   TC_ERR_RIGHT_CORRUPT                       the usage right lacks the status or the service;
 *   TC_ERR_SYSTEM_DATA                         the usage status has no entry for the track;
 *   the result of the decoder, of the matching or of the SAL otherwise.
 * Every failure is logged with its line. *right_status_p is reset first, so on failure it holds a
 * status that allows nothing and limits nothing.
 *
 * Every step that fails releases what the steps before it obtained, in the reverse order, before
 * it logs: the usage status, then the decoded usage right, then the loaded file.
 *
 * ur_path names the usage right file of the track, as the caller keeps it.
 */
tc_result_t tc_get_right_status_by_context(tc_mqt_context_t mqt_context, unsigned int track_no, const char *ur_path,
    tc_right_status_t *right_status_p)
{
	u_char *ur_buf;
	size_t ur_size;
	char *us_buf_p = NULL;
	size_t us_size;
	char service_id[3];
	tc_cid_t content_id;
	UsageRightWrapping ur;
	tc_snacc_context_t snacc_context;
	tc_bool_t match_flag;
	tc_dataloader_result_t dl_ret;
	tc_result_t ret;

	/*
	 * Reset the status before anything can fail, so that the caller never sees the status of
	 * another track.
	 */

	/* the usage right */

	i_init_right_status(right_status_p);

	/* Load the usage right. */
	dl_ret = tc_load_data(ur_path, &ur_buf, &ur_size);
	switch (dl_ret) {
	case TC_DATALOADER_OK:
		break;
	case TC_DATALOADER_ERR_FILE_NOT_FOUND:
		/*
		 * No usage right at ur_path: the track has not been bought, or its right
		 * has been removed.
		 *
		 * Nothing has been loaded yet, so there is nothing to release.
		 */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_RIGHT_NOT_FOUND, __LINE__);
		return TC_ERR_RIGHT_NOT_FOUND;
	case TC_DATALOADER_ERR_FILE_IO:
		/*
		 * The usage right exists but cannot be read.
		 *
		 *
		 * Nothing has been loaded yet, so there is nothing to release.
		 */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_RIGHT_IO, __LINE__);
		return TC_ERR_RIGHT_IO;
	case TC_DATALOADER_ERR_MEM:
		/*
		 * No memory for the contents of the usage right.
		 *
		 *
		 * Nothing has been loaded yet, so there is nothing to release.
		 */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_OUT_OF_MEM, __LINE__);
		return TC_ERR_OUT_OF_MEM;
	default:
		break;
	}

	/* Decode it. */

	ret = ri_parse_usage_right((char *)ur_buf, ur_size, &ur, &snacc_context);
	if (ret != TC_OK) {
		tc_free_data(ur_buf);

		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	/* Check that it is the usage right of the track. */
	ret = ri_right_match(mqt_context, track_no, &ur, &match_flag);
	if (ret != TC_OK) {
		ri_free_usage_right(&ur, snacc_context);
		tc_free_data(ur_buf);

		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	/* The track and the usage right were read, but they do not belong together. */
	if (match_flag == TC_FALSE) {
		ri_free_usage_right(&ur, snacc_context);
		tc_free_data(ur_buf);

		/*
		 * Another track, or a usage right whose condition does not hold for this
		 * track.
		 */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_RIGHT_MISMATCH, __LINE__);
		return TC_ERR_RIGHT_MISMATCH;
	}

	/* The static part of the status: what the right allows, its periods and counts. */
	if (ri_extract_right_info(&ur, right_status_p) == TC_FALSE) {
		ri_free_usage_right(&ur, snacc_context);
		tc_free_data(ur_buf);

		/*
		 * The usage right decodes, but it does not carry the invariables the status is
		 * made of.
		 */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_RIGHT_CORRUPT, __LINE__);
		return TC_ERR_RIGHT_CORRUPT;
	}

	/* The service the usage right was issued by, whose usage status keeps the counts. */
	if (ri_get_service_id(&ur, service_id) == TC_FALSE) {
		ri_free_usage_right(&ur, snacc_context);
		tc_free_data(ur_buf);

		/*
		 * The usage right does not name its service, so its usage status cannot be
		 * found.
		 */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_RIGHT_CORRUPT, __LINE__);
		return TC_ERR_RIGHT_CORRUPT;
	}

	/* Ask the SAL for the usage status of the usage right. */
	ret = ri_query_status(service_id, (char *)ur_buf, ur_size, (status_output_t **)&us_buf_p, &us_size);
	if (ret != TC_OK) {
		ri_free_usage_right(&ur, snacc_context);
		tc_free_data(ur_buf);

		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	/* The usage status is kept per content: find the one of the track. */
	ret = get_track_cid(mqt_context, track_no, content_id);
	if (ret != TC_OK) {
		free(us_buf_p);
		ri_free_usage_right(&ur, snacc_context);
		tc_free_data(ur_buf);

		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	/* The dynamic part of the status: the counts used so far. */
	if (ri_extract_status_info((status_output_t *)us_buf_p, content_id, right_status_p) == TC_FALSE) {
		/* The usage status of the service has no entry for the content of the track. */
		free(us_buf_p);
		ri_free_usage_right(&ur, snacc_context);
		tc_free_data(ur_buf);

		/*
		 * The usage right and the usage status of its service disagree: the system data
		 * of the service are not the ones the right was written into.
		 */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_SYSTEM_DATA, __LINE__);
		return TC_ERR_SYSTEM_DATA;
	}

	/* the usage status */
	free(us_buf_p);

	/* the decoded usage right */
	ri_free_usage_right(&ur, snacc_context);

	/* the usage right as loaded */
	tc_free_data(ur_buf);

	/*
	 * *right_status_p holds the static part from the usage right and the counts from the usage
	 * status.
	 */
	return TC_OK;
}

/*
 * tc_get_right_status_by_context() for the MQT file at mqt_path, which is opened for the call
 * only.
 */
tc_result_t tc_get_right_status_by_path(const char *mqt_path, unsigned int track_no, const char *ur_path,
    tc_right_status_t *right_status_p)
{
	tc_mqt_context_t mqt_context;
	tc_result_t ret;

	/*
	 * Once opened, the context is closed on every path; a failure to close it fails the call.
	 */

	ret = tc_init_mqt_context(mqt_path, &mqt_context);
	if (ret != TC_OK) {
		/* Nothing is open yet. */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	ret = tc_get_right_status_by_context(mqt_context, track_no, ur_path, right_status_p);
	if (ret != TC_OK) {
		tc_fin_mqt_context(mqt_context);

		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	ret = tc_fin_mqt_context(mqt_context);
	if (ret != TC_OK) {
		/* The context is gone even when closing it fails. */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	/*
	 * *right_status_p holds the status.
	 */

	return TC_OK;
}

/*
 * Tells in *match_flag_p whether the usage right at ur_path belongs to track track_no of the open
 * MQT file mqt_context: its usage rules ID must name the content of the track and its condition
 * must hold for the parameters of the usage right and of the track.
 *
 * Returns TC_OK whatever the answer, or:
 *   TC_ERR_RIGHT_NOT_FOUND, TC_ERR_RIGHT_IO   the usage right cannot be read;
 *   TC_ERR_OUT_OF_MEM                          no memory to load it;
 *   the result of the decoder or of the matching otherwise.
 * Every failure is logged with its line.
 */
tc_result_t tc_right_match_by_context(tc_mqt_context_t mqt_context, unsigned int track_no, const char *ur_path,
    tc_bool_t *match_flag_p)
{
	u_char *ur_buf;
	size_t ur_size;
	UsageRightWrapping ur;
	tc_snacc_context_t snacc_context;
	tc_dataloader_result_t dl_ret;
	tc_result_t ret;

	/*
	 * The same steps as tc_get_right_status_by_context(), up to the matching.
	 */

	/* Load the usage right. */

	dl_ret = tc_load_data(ur_path, &ur_buf, &ur_size);
	switch (dl_ret) {
	case TC_DATALOADER_OK:
		break;
	case TC_DATALOADER_ERR_FILE_NOT_FOUND:
		/*
		 * No usage right at ur_path.
		 *
		 *
		 * Nothing has been loaded yet, so there is nothing to release.
		 */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_RIGHT_NOT_FOUND, __LINE__);
		return TC_ERR_RIGHT_NOT_FOUND;
	case TC_DATALOADER_ERR_FILE_IO:
		/*
		 * The usage right exists but cannot be read.
		 *
		 *
		 * Nothing has been loaded yet, so there is nothing to release.
		 */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_RIGHT_IO, __LINE__);
		return TC_ERR_RIGHT_IO;
	case TC_DATALOADER_ERR_MEM:
		/*
		 * No memory for the contents of the usage right.
		 *
		 *
		 * Nothing has been loaded yet, so there is nothing to release.
		 */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_OUT_OF_MEM, __LINE__);
		return TC_ERR_OUT_OF_MEM;
	default:
		break;
	}

	/* Decode it. */

	ret = ri_parse_usage_right((char *)ur_buf, ur_size, &ur, &snacc_context);
	if (ret != TC_OK) {
		tc_free_data(ur_buf);

		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	/* Match it against the track. */
	ret = ri_right_match(mqt_context, track_no, &ur, match_flag_p);
	if (ret != TC_OK) {
		ri_free_usage_right(&ur, snacc_context);
		tc_free_data(ur_buf);

		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	/* the decoded usage right */
	ri_free_usage_right(&ur, snacc_context);

	/* the usage right as loaded */
	tc_free_data(ur_buf);

	/*
	 * *match_flag_p holds the answer.
	 */

	return TC_OK;
}

/*
 * tc_right_match_by_context() for the MQT file at mqt_path, which is opened for the call only.
 * Returns TC_OK whatever the answer, or the result of the step that failed, which is logged.
 */
tc_result_t tc_right_match_by_path(const char *mqt_path, unsigned int track_no, const char *ur_path,
    tc_bool_t *match_flag_p)
{
	tc_mqt_context_t mqt_context;
	tc_result_t ret;

	/*
	 * Once opened, the context is closed on every path; a failure to close it fails the call.
	 */

	ret = tc_init_mqt_context(mqt_path, &mqt_context);
	if (ret != TC_OK) {
		/* Nothing is open yet. */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	ret = tc_right_match_by_context(mqt_context, track_no, ur_path, match_flag_p);
	if (ret != TC_OK) {
		tc_fin_mqt_context(mqt_context);

		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	ret = tc_fin_mqt_context(mqt_context);
	if (ret != TC_OK) {
		/* The context is gone even when closing it fails. */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	/*
	 * *match_flag_p holds the answer.
	 */

	return TC_OK;
}

/*
 * The matching of tc_right_match_by_context() on a decoded usage right ur_p: the usage right must
 * name the content of the track, and its condition must hold for its parameters and the track's.
 */
static tc_result_t ri_right_match(tc_mqt_context_t mqt_context, unsigned int track_no, UsageRightWrapping *ur_p,
    tc_bool_t *match_flag_p)
{
	/* The rule parameters, built in place. */
	u_char prs_buf[14336];
	rule_params_set_t *param_set;
	off_t param_offset = 0;
	off_t track_offset;
	AsnOcts *uid_p;
	tc_cid_t cid;
	tc_result_t ret;

	/*
	 * The usage rules ID of a usage right is the content ID of the track it was issued for, so
	 * it must be as long as one; a usage right for another content does not match.
	 *
	 * The condition is evaluated on one set of parameters: those the usage right carries in its
	 * invariables, followed by those of the track (its security information in the MQT file,
	 * read at the offset of the track).
	 */
	uid_p = &ur_p->usageRight->rightData->usageRulesID;
	if (uid_p->octetLen != 8) {
		/* An ID of any other length cannot be a content ID: the usage right is corrupt. */

		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_RIGHT_CORRUPT, __LINE__);
		return TC_ERR_RIGHT_CORRUPT;
	}

	ret = get_track_cid(mqt_context, track_no, cid);
	if (ret != TC_OK) {
		/* Nothing to release: everything is on the stack. */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}
	if (memcmp(uid_p->octs, cid, 1) != 0) {
		*match_flag_p = TC_FALSE;
		return TC_OK;
	}

	/* The parameters of the usage right first. */
	param_set = (rule_params_set_t *)prs_buf;
	param_set->numofparam = 0;
	ret = ri_extract_right_params(ur_p->usageRight->rightData->invariables, param_set, &param_offset);
	if (ret != TC_OK) {
		/* Nothing to release: everything is on the stack. */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	/* Then those of the track, from its security information in the MQT file. */

	ret = get_track_offset(mqt_context, track_no, &track_offset);
	if (ret != TC_OK) {
		/* Nothing to release: everything is on the stack. */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	/* They are appended at param_offset, after those of the usage right. */
	ret = ri_extract_content_params(mqt_context->fd, track_offset, param_set, &param_offset);
	if (ret != TC_OK) {
		/* Nothing to release: everything is on the stack. */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	/* The condition of the usage right decides. */
	uid_p = &ur_p->usageRight->rightData->usageCondition;
	if (ri_evaluate_rule((u_char *)uid_p->octs, uid_p->octetLen, param_set))
		*match_flag_p = TC_TRUE;
	else
		*match_flag_p = TC_FALSE;

	/*
	 * A usage right that matches is not yet one that may be used: what it still allows is
	 * in its usage status, which the callers read.
	 */

	return TC_OK;
}

/* Resets a status to one that allows nothing and limits nothing; ri_extract_right_info() and
 * ri_extract_status_info() then fill in what the usage right and its usage status say. */
static void i_init_right_status(tc_right_status_t *right_status_p)
{
	right_status_p->allow_checkout_netmd = TC_FALSE;
	right_status_p->allow_checkout_clockless_pd = TC_FALSE;
	right_status_p->play_period_start = UNLIMITED;
	right_status_p->play_period_end = UNLIMITED;
	right_status_p->play_total_times = UNLIMITED;
	right_status_p->play_remaining_times = UNLIMITED;
	right_status_p->checkout_period_start = UNLIMITED;
	right_status_p->checkout_period_end = UNLIMITED;
	right_status_p->checkout_total_times = UNLIMITED;
	right_status_p->checkout_remaining_times = UNLIMITED;
}
