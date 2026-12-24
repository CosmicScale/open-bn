/*
 * Check-in of tracks from a Memory Stick Walkman (MSWM): every track of the array is first found in the check-out
 * list and checked in with the LCM, then, once the ICV of the memory stick is updated, its check-in is completed
 * with the DRM and its MSA file deleted from the memory stick. The check-in goes on with the next track after the
 * failures that concern only one track.
 */
#include <sys/types.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_misc.h"
#include "tc_mqt.h"
#include "tc_pd.h"
#include "tc_error_map.h"
#include "tc_ms_file.h"
#include "tc_ms_file_io.h"
#include "pd_drm.h"
#include "ri.h"
#include "pblist.h"
#include "vmc_ci.h"
#include "mswm_co_context.h"
#include "mswm_co.h"
#include "mswm_ci.h"

/* An entry of the check-out list: a content checked out to a memory stick. */
typedef struct {
	/* 0x00 */ u_char cid[20];
	/* 0x14 */ u_char mgid[16]; /* the MagicGate identifier of the memory stick */
	/* 0x24 */ u_char unknown24[16];
	/* 0x34 */ u_char mac[8];
	/* 0x3C */ u_char unknown3C[8];
	/* 0x44 */ u_int fno; /* the number of the file of the track on the memory stick */
} /* size = 0x48 */ mswm_ci_colist_entry_t;

/* The check-out list: a header and its entries. */
typedef struct {
	/* 0x00 */ int unknown0;
	/* 0x04 */ u_int count; /* the entries of the list */
	/* 0x08 */ int size;    /* the bytes of the list */
	/* 0x0C */ mswm_ci_colist_entry_t entry[1];
} mswm_ci_colist_t;

/* The bytes of the header of an MSA file read for its track information. */
#define MSWM_MSA_TRKINF_END 880

static tc_result_t mswm_ci_is_continue(vmc_ci_track_t *track, tc_result_t result);
static tc_result_t mswm_ci_init(mswm_co_data_t *data, tc_pd_t *pd_p);
static tc_result_t mswm_ci_progress(mswm_co_data_t *data, vmc_ci_track_t *track, PdInfo *pdinfo);
static tc_result_t mswm_ci_fin(mswm_co_data_t *data, vmc_ci_track_t *track, PdInfo *pdinfo);
static tc_result_t mswm_ci_set_lcm_pdinfo(mswm_co_data_t *data, vmc_ci_track_t *track, PdInfo *pdinfo,
    tc_icv_handle_t *colist_handle_p);
static tc_result_t mswm_ci_set_drm_cont(mswm_co_data_t *data, vmc_ci_track_t *track, tc_icv_handle_t *colist_handle_p);
static tc_result_t mswm_ci_find_pdinfo(u_char *cid, u_int fno, u_char *mgid, mswm_ci_colist_t *colist, int unused,
    PdInfo *pdinfo);
static tc_result_t mswm_ci_delete_msa(mswm_co_data_t *data, vmc_ci_track_t *track);
static tc_result_t mswm_ci_read_trkinf(mswm_trkinf_t *trkinf, char *path, int unit);

/* Checks in the ntracks tracks of the array tracks from the memory stick pd_p. */
tc_result_t mswm_ci(tc_pd_t *pd_p, int ntracks, void *tracks)
{
	mswm_co_data_t data;
	tc_result_t result;
	tc_result_t progress = -1; /* TC_OK once a track is checked in with the LCM */
	vmc_ci_track_t *track = (vmc_ci_track_t *)tracks;
	PdInfo *pdinfo;
	unsigned int i;

	write_log(TC_LOG_DEBUG, "%s() start", __FUNCTION__);
	if (ntracks == 0) {
		write_log(TC_LOG_WARNING, "%s() checkin num(0).", __FUNCTION__);
		return TC_OK;
	}
	memset(&data, 0, sizeof(data));
	pdinfo = calloc(ntracks, sizeof(PdInfo));
	if (pdinfo == NULL) {
		write_log(TC_LOG_ERR, "%s() failed. alloc(PdInfo)", __FUNCTION__);
		return TC_ERR_OUT_OF_MEM;
	}
	result = mswm_ci_init(&data, pd_p);
	if (result != TC_OK) {
		goto end;
	}
	for (i = 0; i < ntracks; i++) {
		result = mswm_ci_progress(&data, &track[i], &pdinfo[i]);
		if (result != TC_OK) {
			result = mswm_ci_is_continue(&track[i], result);
			if (result != TC_OK) {
				goto end;
			}
		} else {
			progress = TC_OK;
		}
	}
	if (progress == TC_OK) {
		result = MGRMS_UpdateICV(&data.ms.mgrms);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s() failed. MGRMS_UpdateICV()", __FUNCTION__);
			goto end;
		}
	}
	for (i = 0; i < ntracks; i++) {
		if (track[i].result != TC_OK) {
			continue;
		}
		result = mswm_ci_fin(&data, &track[i], &pdinfo[i]);
		if (result != TC_OK) {
			result = mswm_ci_is_continue(&track[i], result);
			if (result != TC_OK) {
				goto end;
			}
		}
	}

end:
	free(pdinfo);
	return result;
}

/*
 * Records the result of the check-in of track and tells whether the check-in goes on with the next track: TC_OK
 * after the failures that concern only this track, result otherwise. NOTE: unlike vmc_ci_is_continue, a failure
 * that stops the check-in is recorded as TC_OK.
 */
static tc_result_t mswm_ci_is_continue(vmc_ci_track_t *track, tc_result_t result)
{
	if (result == TC_ERR_MQT_CORRUPT || result == TC_ERR_MQT_IO || result == TC_ERR_MQT_TRACK_MEDIA_DATA_UNKNOWN
	    || result == TC_ERR_MQT_TRACK_CODEC_UNKNOWN || result == TC_ERR_RIGHT_NOT_FOUND || result == TC_ERR_RIGHT_IO
	    || result == TC_ERR_RIGHT_CORRUPT || result == TC_ERR_RIGHT_MISMATCH || result == TC_ERR_RIGHT_CONDITION) {
		track->result = result;
		return TC_OK;
	}
	track->result = TC_OK;
	return result;
}

/* Opens the memory stick pd_p for the check-in. */
static tc_result_t mswm_ci_init(mswm_co_data_t *data, tc_pd_t *pd_p)
{
	write_log(TC_LOG_DEBUG, "%s() start", __FUNCTION__);
	return mswm_init(data, pd_p);
}

/* Finds track in the check-out list, sets *pdinfo to its entry and checks it in with the LCM. */
static tc_result_t mswm_ci_progress(mswm_co_data_t *data, vmc_ci_track_t *track, PdInfo *pdinfo)
{
	tc_icv_handle_t colist_handle;
	tsalwrap_ret_code_t ret;
	tc_result_t result;

	write_log(TC_LOG_DEBUG, "%s() start", __FUNCTION__);
	data->fno = track->ur->fno;
	track->result = TC_ERR_FATAL;
	result = mswm_ci_set_lcm_pdinfo(data, track, pdinfo, &colist_handle);
	if (result == TC_OK) {
		ret = lcm_mgr_checkin1(pdinfo, data->ms.mgrms.icv, &data->ms.mgrms.icv_size, data->ms.mgrms.mgid);
		if (ret != TC_SUCCESS) {
			result = tc_error_map(ret, "lcm_mgr_checkin1()");
			write_log(TC_LOG_ERR, "%s() failed. lcm_mgr_checkin1() = %d", __FUNCTION__, result);
		} else {
			result = pd_drm_fin(&data->drm_data, colist_handle);
			if (result != TC_OK) {
				write_log(TC_LOG_ERR, "%s() pd_drm_fine() failed", __FUNCTION__);
			}
		}
	}
	track->result = result;
	return result;
}

/* Completes the check-in of track, found in the check-out list as *pdinfo, and deletes its MSA file. */
static tc_result_t mswm_ci_fin(mswm_co_data_t *data, vmc_ci_track_t *track, PdInfo *pdinfo)
{
	MGRMS *mgrms = &data->ms.mgrms;
	tc_icv_handle_t colist_handle;
	tsalwrap_ret_code_t ret;
	tc_result_t result;

	write_log(TC_LOG_DEBUG, "%s() start", __FUNCTION__);
	data->fno = track->ur->fno;
	result = mswm_ci_set_drm_cont(data, track, &colist_handle);
	if (result == TC_OK) {
		result = mswm_ci_delete_msa(data, track);
		if (result == TC_OK) {
			ret = lcm_mgr_checkin2(pdinfo, data->ms.mgrms.icv, mgrms->icv_size);
			if (ret != TC_OK && ret != TC_SUCCESS) {
				result = tc_error_map(ret, "lcm_mgr_checkin2()");
				write_log(TC_LOG_ERR, "%s() failed. lcm_mgr_checkin2() = %d", __FUNCTION__, result);
			} else {
				ret = lcm_mgr_checkin3(pdinfo->mgid, pdinfo->mac, pdinfo->fno, &data->drm_data);
				if (ret != TC_OK && ret != TC_SUCCESS) {
					result = tc_error_map(ret, "lcm_mgr_checkin3()");
					write_log(TC_LOG_ERR, "%s() failed. lcm_mgr_checkin3() = %d", __FUNCTION__,
					    result);
				} else {
					result = pd_drm_complete(5, &data->drm_data, colist_handle);
				}
			}
		}
		free(data->drm_data.sinfo);
		data->drm_data.sinfo = NULL;
		pd_drm_fin(&data->drm_data, colist_handle);
	}
	track->result = result;
	return result;
}

/*
 * Checks that track comes from the memory stick of data, initializes the DRM with its usage rule (the check-out list
 * in *colist_handle_p) and sets *pdinfo to its entry in the check-out list.
 */
static tc_result_t mswm_ci_set_lcm_pdinfo(mswm_co_data_t *data, vmc_ci_track_t *track, PdInfo *pdinfo,
    tc_icv_handle_t *colist_handle_p)
{
	drm_file_table_t *ftable = &data->drm_data.ftable;
	tc_cid_t cid;
	tc_result_t result;

	write_log(TC_LOG_DEBUG, "%s() start", __FUNCTION__);
	result = get_track_cid(track->mqt_context, track->track_no, cid);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() error. Can't get content_id", __FUNCTION__);
		goto end;
	}
	if (memcmp(track->ur->service_id, cid, sizeof(tc_cid_t)) != 0) {
		write_log(TC_LOG_ERR, "Mismatch content_id");
		result = TC_ERR_RIGHT_MISMATCH;
		goto end;
	}
	if (memcmp(track->ur->pd_id, data->ms.mgrms.mgid, sizeof(track->ur->pd_id)) != 0) {
		write_log(TC_LOG_ERR, "Mismatch pd_id");
		result = TC_ERR_RIGHT_MISMATCH;
		goto end;
	}
	result = pd_drm_init(track->ur_path, cid, &data->drm_data, colist_handle_p);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() error. Can't drm init", __FUNCTION__);
		goto end;
	}
	ftable->uright_p = data->drm_data.ur_data;
	ftable->uright_size = data->drm_data.ur_size;
	result = mswm_ci_find_pdinfo(track->ur->content_id, track->ur->fno, track->ur->pd_id,
	    (mswm_ci_colist_t *)data->drm_data.enccont, 4, pdinfo);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() not found log. ", __FUNCTION__);
		pd_drm_fin(&data->drm_data, *colist_handle_p);
		goto end;
	}
	data->mqt_fd = track->mqt_context->fd;
	write_log(TC_LOG_DEBUG, "%s() end", __FUNCTION__);
	return TC_OK;

end:
	write_log(TC_LOG_DEBUG, "%s() end", __FUNCTION__);
	return result;
}

/*
 * Initializes the DRM with the usage rule and the security information of track (the check-out list in
 * *colist_handle_p) and generates the content identifier of the check-in.
 */
static tc_result_t mswm_ci_set_drm_cont(mswm_co_data_t *data, vmc_ci_track_t *track, tc_icv_handle_t *colist_handle_p)
{
	drm_file_table_t *ftable = &data->drm_data.ftable;
	char secinfo[10240];
	tc_cid_t cid;
	tsalwrap_ret_code_t ret;
	tc_result_t result;

	write_log(TC_LOG_DEBUG, "%s() start", __FUNCTION__);
	if (!get_mqt_secinfo(track->mqt_context, track->track_no, secinfo, (size_t *)&data->drm_data.sinfo_size)) {
		write_log(TC_LOG_ERR, "%s() error. Can't get mqt secinfo.", __FUNCTION__);
		result = TC_ERR_MQT_CORRUPT;
		goto end;
	}
	if ((data->drm_data.sinfo = malloc(data->drm_data.sinfo_size)) == NULL) {
		write_log(TC_LOG_ERR, "%s() error. Can't get mqt secinfo.", __FUNCTION__);
		result = TC_ERR_OUT_OF_MEM;
		goto end;
	}
	memcpy(data->drm_data.sinfo, secinfo, data->drm_data.sinfo_size);
	ftable->mqt_sec_info_p = data->drm_data.sinfo;
	ftable->mqt_sec_info_size = data->drm_data.sinfo_size;
	result = get_track_cid(track->mqt_context, track->track_no, cid);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() error. Can't get content_id", __FUNCTION__);
		goto free;
	}
	result = pd_drm_init(track->ur_path, cid, &data->drm_data, colist_handle_p);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() error. Can't drm init", __FUNCTION__);
		goto free;
	}
	ftable->uright_p = data->drm_data.ur_data;
	ftable->uright_size = data->drm_data.ur_size;
	result = pd_get_encck(5, &data->drm_data);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() error. Can't get enc ck", __FUNCTION__);
		goto fin;
	}
	ret = lcm_vmc_generate_cid(&data->drm_data, (u_char *)data->cid, 20);
	if (ret == TC_SUCCESS) {
		data->mqt_fd = track->mqt_context->fd;
		write_log(TC_LOG_DEBUG, "%s() end", __FUNCTION__);
		return TC_OK;
	}
	result = tc_error_map(ret, "lcm_vmc_generate_cid()");
	write_log(TC_LOG_ERR, "%s() error. Can't generate Content ID", __FUNCTION__);
fin:
	pd_drm_fin(&data->drm_data, *colist_handle_p);
free:
	free(data->drm_data.sinfo);
end:
	write_log(TC_LOG_DEBUG, "%s() end", __FUNCTION__);
	return result;
}

/*
 * Finds in the check-out list colist the content cid checked out to the memory stick mgid as its file fno, and sets
 * *pdinfo to the entry: TC_ERR_RIGHT_MISMATCH if there is none.
 */
static tc_result_t mswm_ci_find_pdinfo(u_char *cid, u_int fno, u_char *mgid, mswm_ci_colist_t *colist, int unused,
    PdInfo *pdinfo)
{
	tc_result_t result = TC_ERR_RIGHT_MISMATCH;
	mswm_ci_colist_entry_t *entry;
	unsigned int i;

	write_log(TC_LOG_DEBUG, "%s() start", __FUNCTION__);
	entry = colist->entry;
	memset(pdinfo, 0, sizeof(PdInfo));
	for (i = 0; i < colist->count; entry++, i++) {
		if (memcmp(entry->cid, cid, sizeof(entry->cid)) == 0
		    && memcmp(entry->mgid, mgid, sizeof(entry->mgid)) == 0 && entry->fno == fno) {
			memcpy(pdinfo->mgid, entry->mgid, sizeof(pdinfo->mgid));
			memcpy(pdinfo->mac, entry->mac, sizeof(pdinfo->mac));
			pdinfo->fno = entry->fno;
			result = TC_OK;
			break;
		}
	}
	write_log(TC_LOG_DEBUG, "%s() end", __FUNCTION__);
	return result;
}

/*
 * Deletes the MSA file of the track of data from the memory stick, if it holds the content of data: the file is
 * removed from the playback list, deleted, and the EKB it was written with released.
 */
static tc_result_t mswm_ci_delete_msa(mswm_co_data_t *data, vmc_ci_track_t *track)
{
	MGRMS *mgrms = &data->ms.mgrms;
	Pblist *pblist = &data->ms.pblist;
	char path[4096];
	u_int ekb_version;
	tc_result_t result;

	write_log(TC_LOG_DEBUG, "%s() start", __FUNCTION__);
	sprintf(path, "/HIFI/A3D%05X.MSA", track->ur->fno);
	result = mswm_ci_read_trkinf(&data->ms.trkinf, path, mgrms->unit);
	if (result != TC_OK) {
		if (result != 4) {
			return TC_OK;
		}
	} else if (memcmp(data->ms.trkinf.cid, data->cid, sizeof(data->cid)) != 0) {
		return TC_OK;
	}
	if (Pblist_unreg(pblist, data->fno)) {
		if (!Pblist_save(pblist, 1)) {
			write_log(TC_LOG_WARNING, "%s() failed. Pblist_save()", __FUNCTION__);
		}
	}
	if (result != TC_OK) {
		return TC_OK;
	}
	if (tc_ms_rmfile(mgrms->unit, path) != 0) {
		write_log(TC_LOG_WARNING, "%s() failed. not delete file. [%s]", __FUNCTION__, path);
	}
	ekb_version = BE_Read4(data->ms.trkinf.ekb_version);
	if (MGRMS_ReleaseEKB(mgrms, ekb_version) != 0) {
		write_log(TC_LOG_WARNING, "%s() failed. MGRMS_ReleaseEKB(%d)", __FUNCTION__, ekb_version);
	}
	return TC_OK;
}

/* Reads the track information of the MSA file path of the memory stick unit into *trkinf. */
static tc_result_t mswm_ci_read_trkinf(mswm_trkinf_t *trkinf, char *path, int unit)
{
	u_char header[MSWM_MSA_TRKINF_END];
	tc_ms_file_t *file;
	int size = sizeof(header);
	tc_result_t result;

	memset(trkinf, 0, sizeof(mswm_trkinf_t));
	memset(header, 0, sizeof(header));
	result = tc_ms_open_file(unit, path, TC_MS_O_STREAM, &file);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() error. Can't open file. [%s]", __FUNCTION__, path);
		return result;
	}
	result = tc_ms_read_file(file, header, &size);
	if (result != TC_OK || size != sizeof(header)) {
		write_log(TC_LOG_ERR, "%s() read error(%d). size=%d file[%s]", __FUNCTION__, result, size, path);
		if (tc_ms_close_file(file) != 0) {
			write_log(TC_LOG_ERR, "%s() error. Can't close file. [%s]", __FUNCTION__, path);
		}
		return 1;
	}
	result = tc_ms_close_file(file);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() error. Can't close file. [%s]", __FUNCTION__, path);
		return result;
	}
	*trkinf = *(mswm_trkinf_t *)(header + MSWM_MSA_TRKINF_OFFSET);
	return TC_OK;
}

/* Prints title, then the bytes start to end - 1 of mem in format. */
void mswm_ci_putMem(char *title, u_char *mem, char *format, int start, int end)
{
	int i;

	printf("%s ", title);
	for (i = start; i < end; i++) {
		printf(format, mem[i]);
	}
	printf("\n");
}
