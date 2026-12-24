/*
 * The per-track context of an open MQT file: created on first use, it caches the security
 * information of the track and the content ID found in it.
 */
#include <sys/types.h>
#include <stdlib.h>
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_mqt.h"
#include "qt/mqt_types.h"
#include "ri.h"
#include "track_context.h"

/* A big-endian 32-bit word at p. */
#define GET_BE32(p) (((p)[0] << 24) | ((p)[1] << 16) | ((p)[2] << 8) | (p)[3])

/* The attribute of the content attributes atom (MQT_TYPE_CATB) that holds the content ID. */
#define ATOM_A000 0x41303030 /* "A000" */

static tc_result_t init_track_context(tc_mqt_context_t mqt_context, unsigned int track_no)
{
	mqt_context->tracks[track_no] = calloc(1, sizeof(struct tc_track_context));
	if (mqt_context->tracks[track_no] == NULL) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_OUT_OF_MEM, __LINE__);
		return TC_ERR_OUT_OF_MEM;
	}
	return TC_OK;
}

void fin_track_context(tc_mqt_context_t mqt_context, unsigned int track_no)
{
	tc_track_context_t track = mqt_context->tracks[track_no];

	if (track != NULL) {
		if (track->secinfo != NULL)
			free(track->secinfo);
		if (track->cid != NULL)
			free(track->cid);
		free(track);
		mqt_context->tracks[track_no] = NULL;
	}
}

/* Returns in *track_p the context of track track_no, creating it if needed. */
tc_result_t get_track(tc_mqt_context_t mqt_context, unsigned int track_no, tc_track_context_t *track_p)
{
	tc_result_t result;

	if (mqt_context->tracks[track_no] == NULL) {
		if ((result = init_track_context(mqt_context, track_no)) != TC_OK) {
			write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
			return result;
		}
	}
	*track_p = mqt_context->tracks[track_no];
	return TC_OK;
}

/*
 * Returns in *secinfo_p and *secinfo_size_p the security information of track track_no, read from
 * the MQT file the first time. TC_ERR_MQT_CORRUPT if the file has none.
 */
tc_result_t get_track_secinfo(tc_mqt_context_t mqt_context, unsigned int track_no, char **secinfo_p,
    size_t *secinfo_size_p)
{
	tc_result_t result;
	tc_track_context_t track;

	if ((result = get_track(mqt_context, track_no, &track)) != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}

	if (track->secinfo == NULL) {
		track->secinfo = malloc(TC_SECINFO_MAX_SIZE);
		if (track->secinfo == NULL) {
			write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_OUT_OF_MEM, __LINE__);
			return TC_ERR_OUT_OF_MEM;
		}
		track->secinfo_size = TC_SECINFO_MAX_SIZE;
		if (!get_mqt_secinfo(mqt_context, track_no, track->secinfo, &track->secinfo_size)) {
			free(track->secinfo);
			track->secinfo = NULL;
			track->secinfo_size = 0;
			write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_MQT_CORRUPT, __LINE__);
			return TC_ERR_MQT_CORRUPT;
		}
	}
	*secinfo_p = track->secinfo;
	*secinfo_size_p = track->secinfo_size;
	return TC_OK;
}

/*
 * Copies to cid the content ID of track track_no: the "A000" atom inside the "catb" atom of the
 * security information of the track. TC_ERR_MQT_CORRUPT if it is missing or malformed.
 */
tc_result_t get_track_cid(tc_mqt_context_t mqt_context, unsigned int track_no, tc_cid_t cid)
{
	tc_result_t result;
	tc_track_context_t track;
	char *secinfo;
	size_t secinfo_size;
	unsigned char *p;
	unsigned char *end;
	unsigned int size;
	unsigned int type;
	unsigned int len;
	tc_bool_t found = TC_FALSE;

	if ((result = get_track(mqt_context, track_no, &track)) != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}

	if (track->cid == NULL) {
		track->cid = malloc(sizeof(tc_cid_t));
		if (track->cid == NULL) {
			write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_OUT_OF_MEM, __LINE__);
			return TC_ERR_OUT_OF_MEM;
		}
		if ((result = get_track_secinfo(mqt_context, track_no, &secinfo, &secinfo_size)) != TC_OK) {
			free(track->cid);
			track->cid = NULL;
			write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
			return result;
		}

		/*
		 * An atom is its size (header included), its type and its content. The atoms of the
		 * security information are 4-aligned; the content of "catb" is a list of atoms.
		 */
		p = (unsigned char *)secinfo;
		do {
			size = GET_BE32(p);
			type = GET_BE32(p + 4);
			len = (size + 3) / 4 * 4;
			p += len;
		} while (type != MQT_TYPE_CATB);
		/* Back to the content of "catb". */
		p -= len - 8;
		end = p + size - 8;
		while (p < end) {
			/* The size of the content. */
			size = GET_BE32(p) - 8;
			p += 4;
			type = GET_BE32(p);
			p += 4;
			if (type == ATOM_A000) {
				if (size != sizeof(tc_cid_t)) {
					free(track->cid);
					track->cid = NULL;
					write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_MQT_CORRUPT,
					    __LINE__);
					return TC_ERR_MQT_CORRUPT;
				}
				found = TC_TRUE;
				memcpy(track->cid, p, sizeof(tc_cid_t));
				break;
			}
			p += size;
		}
		if (!found) {
			free(track->cid);
			track->cid = NULL;
			write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_MQT_CORRUPT, __LINE__);
			return TC_ERR_MQT_CORRUPT;
		}
	}
	memcpy(cid, track->cid, sizeof(tc_cid_t));
	return TC_OK;
}
