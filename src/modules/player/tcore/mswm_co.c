/*
 * Check-out of a track to a Memory Stick Walkman (MSWM): the LCM starts the check-out and gives the number of the
 * file, the MSA file is created with its header, every call then converts the next block of the MQT track to MSA
 * and writes it, and the end of the check-out registers the file in the playback list and writes its track
 * information.
 */
#include <sys/types.h>
#include <stdio.h>
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_misc.h"
#include "tc_ekbman.h"
#include "tc_error_map.h"
#include "tc_ms_file_io.h"
#include "pd_drm.h"
#include "ri.h"
#include "pd_utils.h"
#include "mgpdcmd.h"
#include "pblist.h"
#include "mswm_co_context.h"
#include "mswm_co.h"

u_char lcm_ekb[4096] __attribute__((aligned(64)));

/* The size of the header of an MSA file and of each of its blocks. */
#define MSWM_MSA_BLOCK_SIZE 0x4000

/* The version the MSA file is written with. */
#define MSWM_MSA_VERSION 21

/* The attribute of the ATRAC3 data in the MSA file, -1 for an unknown sound unit size. */
static int mswm_get_at3_attibute(pd_at3_param_t *at3_param)
{
	int attr;

	switch ((int)at3_param->su_size) {
	case 96:
		attr = 0x80;
		break;
	case 136:
		attr = 0x90;
		break;
	case 192:
		attr = 0xA0;
		break;
	case 272:
		attr = 0xB0;
		break;
	case 304:
		attr = 0x40;
		break;
	case 384:
		attr = 0x50;
		break;
	case 424:
		attr = 0x60;
		break;
	case 512:
		attr = 0x70;
		break;
	default:
		return -1;
	}
	if (at3_param->joint_stereo) {
		attr |= 0x80;
	}
	return attr;
}

/* Creates the MSA file of the check-out data on the memory stick and writes its header. */
static tc_result_t mswm_write_msa_header(mswm_co_data_t *data, mswm_track_name_t *track_name)
{
	u_char header[MSWM_MSA_BLOCK_SIZE];
	u_char *p = header;
	tc_result_t result = TC_OK;
	mswm_ms_t *ms = &data->ms;
	int size = sizeof(header);
	u_short nblock;
	int rem;
	int last;

	if (tc_ms_open_file(ms->unit, ms->path, TC_MS_O_RDWR | TC_MS_O_CREAT, &ms->file) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. open MSA file.", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	memset(p, 0, sizeof(header));
	header[0] = 'H';
	header[1] = 'D';
	header[2] = '-';
	header[3] = '0';
	BE_Write2(header + 6, MSWM_MSA_VERSION);
	BE_Write4(header + 12, 0);
	header[16] = 0x01;
	header[17] = 0x09;
	header[18] = 0x90;
	header[19] = 0x69;
	BE_Write2(header + 20, 0);
	BE_Write2(header + 22, 1);
	BE_Write4(header + 24, ms->nsu);
	BE_Write2(header + 28, 0);
	BE_Write2(header + 30, 0);
	p = header + 0x20;
	if (track_name->half_title != NULL) {
		strncpy(p, track_name->half_title, 255);
	}
	p = header + 0x120;
	if (track_name->title != NULL) {
		strncpy(p, track_name->title, 510);
	}
	p = header + 0x370;
	nblock = (ms->nsu + ms->su_count - 1) / ms->su_count;
	rem = ms->nsu % ms->su_count;
	if (rem != 0) {
		last = rem - 1;
	} else {
		last = ms->nsu - (nblock - 1) * ms->su_count - 1;
	}
	BE_Write2(p, nblock);
	p += 2;
	*p = 0;
	p += 1;
	*p = last;
	p += 17;
	memcpy(p, &data->cid[4], 4);
	memcpy(header + sizeof(header) - 16, header, 16);
	if (tc_ms_write_file(ms->file, header, &size) != 0 || size != sizeof(header)) {
		write_log(TC_LOG_ERR, "%s() failed. write MSA file.", __FUNCTION__);
		if (tc_ms_close_file(NULL) != 0) { /* NOTE: bug: closes NULL, the file stays open */
			write_log(TC_LOG_ERR, "%s() failed. close MSA file.", __FUNCTION__);
		}
		result = TC_ERR_DEVICE_IO;
	}
	return result;
}

/* Starts the check-out with the LCM: the memory stick receives the content key of the track. */
static tc_result_t mswm_attempt_checkout(mswm_co_data_t *data)
{
	MGRMS *mgrms = &data->ms.mgrms;
	u_char *ekb = lcm_ekb;
	u_int ekb_version;
	size_t ekb_size;
	int attr;
	tc_result_t result;

	attr = mswm_get_at3_attibute(&data->at3_param);
	if (attr < 0) {
		write_log(TC_LOG_ERR, "%s() error. Unknown su_size: %d", __FUNCTION__, data->at3_param.su_size);
		return TC_ERR_FATAL;
	}
	result = tc_ekb_getNewestVersion(1, 1, &ekb_version);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "tc_ekb_getNewestVersion() = %d", result);
		return result;
	}
	result = tc_ekb_getImage(ekb_version, ekb, &ekb_size);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "tc_ekb_getImage() failed = %d", result);
		return result;
	}
	result = tc_error_map(lcm_mgr_checkout1(&data->drm_data.drm_session, mgrms->icv, mgrms->icv_size,
	                          mgrms->session_data, &mgrms->session_size, ekb_version, ekb, ekb_size,
	                          &data->ms.trkinf, attr, data->cid),
	    "lcm_mgr_checkout1");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed lcm_mgr_checkout1 = %d", __FUNCTION__, result);
		return result;
	}
	mgrms->ekb_version = BE_Read4(data->ms.trkinf.ekb_version);
	result = MGRMS_MigrateContentKey(mgrms, &data->ms.trkinf);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed MGRMS_MigrateContentKey", __FUNCTION__);
		return result;
	}
	return TC_OK;
}

/*
 * Starts the check-out of data: the LCM gives the number of the file, and the MSA file is created with the header
 * of the track *track_name_p.
 */
tc_result_t mswm_co_init(mswm_co_data_t *data, void *track_name_p)
{
	tc_result_t result;

	result = mswm_attempt_checkout(data);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() mswm_attempt_checkout() is failed", __FUNCTION__);
	} else {
		data->fno = BE_Read2(data->ms.trkinf.fno);
		sprintf(data->ms.path, "/HIFI/A3D%05X.MSA", data->fno);
		data->ms.nsu = data->track_size / (int)data->at3_param.su_size;
		data->ms.su_count = data->at3_param.su_count;
		result = mswm_write_msa_header(data, track_name_p);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s() mswm_write_msa_header() is failed", __FUNCTION__);
		} else {
			data->remain = data->track_size;
		}
	}
	return result;
}

/* Sets seed_p to the seed of the conversion of the next block. */
static void get_seed(u_char *seed_p)
{
	static int num = 1;
	u_char seed[8] = "omg_seed";

	seed[7] = num;
	num++;
	memcpy(seed_p, seed, sizeof(seed));
}

/*
 * Converts the next size bytes of the track track_no of the MQT file api to an MSA block in buf, and sets *size_p
 * to the size of the block.
 */
static tc_result_t mqt_to_msa_convert(mswm_co_data_t *data, unsigned int track_no, tc_mqt_wrapper_t api,
    unsigned int size, u_char *buf, int *size_p)
{
	static u_char mqt_icv[8];
	static u_char msa_icv[8];
	static int blk_num;
	u_char seed[8] = "omg_seed";
	u_char *msa_data = buf + 16;
	u_char *su_data;
	unsigned int su_size;
	tc_result_t result;
	int line;

	if (data->remain == data->track_size) {
		memset(mqt_icv, 0, sizeof(mqt_icv));
		memset(msa_icv, 0, sizeof(msa_icv));
		blk_num = 1;
	}
	get_seed(seed);
	*size_p = MSWM_MSA_BLOCK_SIZE;
	memset(buf, 0, MSWM_MSA_BLOCK_SIZE);
	memcpy(buf, "A3D ", 4);
	BE_Write2(buf + 6, MSWM_MSA_VERSION);
	memcpy(buf + 8, &data->cid[4], 4);
	BE_Write4(buf + 12, blk_num++);
	if (size == data->at3_param.block_size) {
		result = get_data_for_co_by_su(TC_TRUE, NULL, 0, track_no, &su_data, &su_size, api);
		if (result != TC_OK) {
			line = __LINE__;
			goto end;
		}
	} else {
		result = get_data_for_co_by_su(TC_FALSE, NULL, size / data->at3_param.su_size, track_no, &su_data,
		    &su_size, api);
		if (result != TC_OK) {
			line = __LINE__;
			goto end;
		}
	}
	if (su_size != size) {
		line = __LINE__;
		result = TC_ERR_MQT_IO;
		goto end;
	}
	result = tc_error_map(
	    lcm_conv_mqt_to_msa(seed, msa_icv, su_data, size, mqt_icv, &data->drm_data.drm_session, msa_data),
	    "lcm_conv_mqt_to_msa");
	if (result != TC_OK) {
		line = __LINE__;
		goto end;
	}
	memcpy(buf + MSWM_MSA_BLOCK_SIZE - 32, msa_icv, sizeof(msa_icv));
	memcpy(buf + MSWM_MSA_BLOCK_SIZE - 16, buf, 16);
	return TC_OK;

end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/*
 * Converts the next block of the track track_no of the MQT file api to buf, sets *size_p to its size and
 * *progress_p to the bytes of the track it holds. Nothing is left once the whole track is converted.
 */
static tc_result_t read_data_convert_mswm(mswm_co_data_t *data, unsigned int track_no, tc_mqt_wrapper_t api,
    u_char *buf, int *size_p, unsigned int *progress_p)
{
	unsigned int size;
	tc_result_t result;

	if (size_p != NULL) {
		*size_p = 0;
	}
	if (data->remain != 0) {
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

/*
 * Writes the next block of the check-out context checkout_context to the MSA file and sets *progress_p to the
 * bytes of the track it holds. A failure closes the file.
 */
tc_result_t mswm_checkout_progress(tc_checkout_context_t checkout_context, unsigned int *progress_p)
{
	mswm_checkout_context_t *context = (mswm_checkout_context_t *)checkout_context;
	u_char buf[MSWM_MSA_BLOCK_SIZE];
	int size;
	int written;
	tc_result_t result;

	result = read_data_convert_mswm(&context->data, context->common.track_no,
	    context->common.mqt_context->mqt_wrapper, buf, &size, progress_p);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. read_data_convert_mswm()", __FUNCTION__);
		goto error;
	}
	written = size;
	if (written != 0) {
		if (tc_ms_write_file(context->data.ms.file, buf, &size) != 0 || size != written) {
			write_log(TC_LOG_ERR, "%s() failed. write MSA file", __FUNCTION__);
			result = TC_ERR_DEVICE_IO;
			goto error;
		}
	}
	context->valid = TC_TRUE;
	if (result == TC_OK) {
		return TC_OK;
	}

error:
	context->valid = TC_FALSE;
	if (tc_ms_close_file(context->data.ms.file) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. close MSA file", __FUNCTION__);
		result = TC_ERR_DEVICE_IO;
	}
	return result;
}

/* Ends the check-out of data with the LCM and the DRM and updates the ICV of the memory stick. */
static tc_result_t mswm_complete_checkout(mswm_co_data_t *data, tc_icv_handle_t colist_handle)
{
	MGRMS *mgrms = &data->ms.mgrms;
	tc_result_t result;

	if (!MGPDCmd_ExecTestUnitReady(&mgrms->cmd)) {
		write_log(TC_LOG_ERR, "MemoryStick not found. (check out end)");
		result = TC_ERR_DEVICE_IO;
		goto fin;
	}
	result = tc_error_map(lcm_mgr_checkout2(mgrms->icv, &mgrms->icv_size, mgrms->session_data, mgrms->session_size,
	                          data->cid, data->ms.key),
	    "lcm_mgr_checkout2");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() lcm_mgr_checkout2() failed", __FUNCTION__);
		goto fin;
	}
	result = tc_error_map(lcm_mgr_checkout3(data->cid, mgrms->mgid, data->ms.key, data->fno, &data->drm_data),
	    "lcm_mgr_checkout3");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() lcm_mgr_checkout3() failed", __FUNCTION__);
		goto fin;
	}
	result = pd_drm_complete(4, &data->drm_data, colist_handle);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "pd_drm_complete() failed");
		goto fin;
	}
	if (MGRMS_IncrementEKBVersion(mgrms) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. MGRMS_IncrementEKBVersion()", __FUNCTION__);
	}
	result = MGRMS_UpdateICV(mgrms);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. MGRMS_UpdateICV()", __FUNCTION__);
		result = TC_ERR_DEVICE_IO_CONTENT;
	}

fin:
	if (pd_drm_fin(&data->drm_data, colist_handle) != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. pd_drm_fin()", __FUNCTION__);
	}
	return result;
}

/*
 * Ends the check-out context: a check-out whose blocks were all written is completed, its file registered in the
 * playback list and its track information written; *id_p then identifies the track. The MSA file is closed.
 */
tc_result_t mswm_co_fin(mswm_checkout_context_t *context, void *checkout_info_p, u_int *id_p)
{
	mswm_co_data_t *data = &context->data;
	int offset = MSWM_MSA_TRKINF_OFFSET;
	int size = sizeof(mswm_trkinf_t);
	int ret;
	tc_result_t result;

	write_log(TC_LOG_DEBUG, "%s() start", __FUNCTION__);
	if (context->data.remain != 0) {
		write_log(TC_LOG_ERR, "%s() CO size remain = %ld", __FUNCTION__, context->data.remain);
		result = TC_OK;
		goto cancel;
	}
	if (!context->valid) {
		result = TC_OK;
		goto cancel;
	}
	result = mswm_complete_checkout(data, context->colist_handle);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. mswm_complete_checkout", __FUNCTION__);
		goto close;
	}
	ret = Pblist_reg(&context->data.ms.pblist, context->data.fno);
	if (!ret) {
		write_log(TC_LOG_ERR, "%s() failed. Pblist_reg()", __FUNCTION__);
		result = TC_ERR_DEVICE_IO_CONTENT;
		goto close;
	}
	Pblist_save(&context->data.ms.pblist, 1);
	if (!ret) { /* NOTE: bug: tests the result of Pblist_reg again, the result of Pblist_save is lost */
		write_log(TC_LOG_ERR, "%s() failed. Pblist_save()", __FUNCTION__);
		result = TC_ERR_DEVICE_IO_CONTENT;
		goto close;
	}
	if (tc_ms_seek_file(data->ms.file, &offset, TC_MS_SEEK_SET) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. lseek MSA file", __FUNCTION__);
		result = TC_ERR_DEVICE_IO_CONTENT;
		goto close;
	}
	if (tc_ms_write_file(data->ms.file, &context->data.ms.trkinf, &size) != 0 || size != sizeof(mswm_trkinf_t)) {
		write_log(TC_LOG_ERR, "%s() failed. write MSA file", __FUNCTION__);
		result = TC_ERR_DEVICE_IO_CONTENT;
	}
	goto close;

cancel:
	if (pd_drm_fin(&data->drm_data, context->colist_handle) != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. pd_drm_fin()", __FUNCTION__);
	}
close:
	if (tc_ms_close_file(data->ms.file) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. close MSA file", __FUNCTION__);
		if (result == TC_OK) {
			result = TC_ERR_DEVICE_IO_CONTENT;
		}
	}
	if (result == TC_OK) {
		id_p[0] = 1;
		id_p[1] = 1;
	}
	return result;
}
