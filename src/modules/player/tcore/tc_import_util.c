/*
 * The steps of an import: the import context, the DRM context of the service of the usage right, the ATRAC3
 * encoder of the ripper SAL and the files the encoded track is written to.
 */
#include <sys/types.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

#include "tsalwrap.h"
#include "tsalwrap_drm.h"
#include "tc_types.h"
#include "tc_log.h"
#include "tc_internal.h"
#include "tc_icvman.h"
#include "tc_ocmloader.h"
#include "tc_system.h"
#include "ri.h"
#include "tc_init_drm_table_wrapper.h"
#include "tc_import.h"
#include "tc_import_util.h"

/* The files of the DRM table the completion of an import reads. */
#define DRM_TABLE_COMPLETE_FLAGS 0x9D
/* The files of the DRM table the content key of an import is computed from. */
#define DRM_TABLE_ENCCK_FLAGS 0x129D

/* The file the encoded track is kept in until the MQT file is made; it is unlinked as soon as it is open. */
#define IMPORT_TMP_PATH "/opt1/MusicCh/openmg/at3.tmp"

/* The size of the buffer one block of PCM data is encoded into. */
#define ENCODE_BUF_SIZE 0x4400

/* The number of ATRAC3 bitrates. */
#define AT3_BITRATE_NUM 8

/* How many import contexts use the ripper SAL. */
static int rip_ref_count = 0;

/*
 * Completes the import in the DRM context of the service: the SAL updates the usage status of the new track.
 * Returns TC_OK, or the result of the call that failed, logged with the line.
 */
tc_result_t do_complete(tc_import_context_t import_context)
{
	drm_file_table_t ftable;
	tc_drm_table_handle_t handle;
	tc_result_t result;
	int line;

	memcpy(ftable.sp_id, import_context->service_id, sizeof(ftable.sp_id));
	ftable.flag = DRM_TABLE_COMPLETE_FLAGS;
	if ((result = tc_init_drm_table_wrap(&ftable, &handle, 0)) != TC_OK) {
		line = __LINE__;
		goto end;
	}
	ftable.uright_p = import_context->ur_data;
	ftable.uright_size = import_context->ur_size;
	if ((result =
	            tc_error_map(import_context->drm_context.complete(1, &ftable, &import_context->content_attr), NULL))
	    != TC_OK) {
		line = __LINE__;
		ftable.flag = 0;
		fin_drm_table(handle, &ftable);
		goto end;
	}
	fin_drm_table(handle, &ftable);
	return TC_OK;

end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/*
 * Gets from the SAL the content key of the new track, under the local EKB of the usage right. Returns TC_OK, or the
 * result of the call that failed, logged with the line.
 */
static tc_result_t do_get_encck(tc_import_context_t import_context)
{
	drm_file_table_t ftable;
	tc_drm_table_handle_t handle;
	u_char *lekb_data;
	int lekb_size;
	u_char *ekb_data;
	int ekb_size;
	tc_result_t result;
	int line;

	memcpy(ftable.sp_id, import_context->service_id, sizeof(ftable.sp_id));
	ftable.flag = DRM_TABLE_ENCCK_FLAGS;
	if ((result = tc_init_drm_table_wrap(&ftable, &handle, 1)) != TC_OK) {
		line = __LINE__;
		goto end;
	}
	if ((lekb_data = malloc(ftable.ekb_size)) == NULL) {
		line = __LINE__;
		result = TC_ERR_OUT_OF_MEM;
		goto fin_table;
	}
	lekb_size = ftable.ekb_size;
	if ((result = tc_convert_ekb_to_localekb(ftable.ekb_p, ftable.ekb_size, lekb_data, &lekb_size,
	         import_context->ur_data, import_context->ur_size))
	    != TC_OK) {
		line = __LINE__;
		goto free_lekb;
	}
	ekb_data = ftable.ekb_p;
	ekb_size = ftable.ekb_size;
	ftable.ekb_p = lekb_data;
	ftable.ekb_size = lekb_size;
	ftable.uright_p = import_context->ur_data;
	ftable.uright_size = import_context->ur_size;
	if ((result = tc_error_map(import_context->drm_context.get_encck(1, &ftable, &import_context->content_attr),
	         "import_context->drm_context.get_encck()"))
	    != TC_OK) {
		ftable.ekb_p = ekb_data;
		ftable.ekb_size = ekb_size;
		line = __LINE__;
		goto free_lekb;
	}
	ftable.ekb_p = ekb_data;
	ftable.ekb_size = ekb_size;
	fin_drm_table(handle, &ftable);
	free(lekb_data);
	return TC_OK;

free_lekb:
	free(lekb_data);
fin_table:
	fin_drm_table(handle, &ftable);
end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/* Creates an empty import context in *import_context_p. Returns TC_OK, or TC_ERR_OUT_OF_MEM, logged. */
tc_result_t init_import_context(tc_import_context_t *import_context_p)
{
	tc_import_context_t import_context;

	*import_context_p = import_context = malloc(sizeof(struct tc_import_context));
	if (import_context == NULL) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_OUT_OF_MEM, __LINE__);
		return TC_ERR_OUT_OF_MEM;
	}
	import_context->mqt_fd = -1;
	import_context->tmp_fd = -1;
	import_context->encoder_id = -1;
	import_context->wm_id = -1;
	import_context->mqt_path = NULL;
	import_context->ur_data = NULL;
	import_context->encode_failed = TC_FALSE;
	return TC_OK;
}

/* Frees the import context. */
void fin_import_context(tc_import_context_t import_context)
{
	free(import_context);
}

/*
 * Sets up the security data of the import: the service of the usage right, its DRM context and the content key of
 * the new track. Returns TC_OK, or the result of the call that failed, logged with the line.
 */
tc_result_t init_import_context_security_data(tc_import_context_t import_context)
{
	tc_result_t result;
	int line;

	import_context->blk_count = 0;
	if ((result = get_service_id((char *)import_context->ur_data, import_context->ur_size,
	         import_context->service_id))
	    != TC_OK) {
		line = __LINE__;
		goto end;
	}
	if ((result = tc_error_map(drm_init((u_char *)import_context->service_id, &import_context->drm_context),
	         "drm_init()"))
	    != TC_OK) {
		line = __LINE__;
		goto end;
	}
	memcpy(import_context->content_attr.preset, "\x01\x0f\x57\x00\x00\x00\x78\x33",
	    sizeof(import_context->content_attr.preset));
	if ((result = do_get_encck(import_context)) != TC_OK) {
		line = __LINE__;
		drm_fin(&import_context->drm_context);
		goto end;
	}
	return TC_OK;

end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/* Releases the DRM context of the import. */
void fin_import_context_security_data(tc_import_context_t import_context)
{
	tc_error_map(drm_fin(&import_context->drm_context), "drm_fin()");
}

/*
 * Prepares the encoder for a track of track_size bytes: the first track opens it, the next ones only reset its
 * watermark detection. Returns TC_OK, or the result of the call that failed, logged with the line.
 */
tc_result_t init_import_context_encoder(int track_size, tc_import_context_t import_context)
{
	tc_result_t result;
	int line;

	import_context->track_size = track_size;
	import_context->written_size = 0;
	if (import_context->encoder_id == -1 && import_context->wm_id == -1) {
		if ((result = tc_error_map(rip_pcm2mqt_init(import_context->track_size, import_context->quality,
		                               &import_context->encoder_id, &import_context->wm_id),
		         "rip_pcm2mqt_init()"))
		    != TC_OK) {
			line = __LINE__;
			goto end;
		}
	} else {
		if ((result = tc_error_map(
		         rip_wm_reinit(import_context->track_size, import_context->quality, &import_context->wm_id),
		         "rip_wm_reinit()"))
		    != TC_OK) {
			line = __LINE__;
			goto end;
		}
	}
	return TC_OK;

end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/* Closes the encoder, unless it failed. */
void fin_import_context_encoder(tc_import_context_t import_context)
{
	if (import_context->encode_failed != TC_TRUE && import_context->encoder_id != -1) {
		tc_error_map(rip_pcm2mqt_fin(import_context->wm_id, import_context->encoder_id), "rip_pcm2mqt_fin()");
		import_context->wm_id = -1;
		import_context->encoder_id = -1;
	}
}

/*
 * Creates the new MQT file mqt_path and the temporary file of the encoded track. Returns TC_OK,
 * TC_ERR_DIRECTORY_NOT_FOUND, TC_ERR_MQT_ALREADY_EXIST or TC_ERR_MQT_IO if the MQT file cannot be created,
 * TC_ERR_FATAL or TC_ERR_OUT_OF_MEM, logged with the line.
 */
tc_result_t init_import_context_file(char *mqt_path, tc_import_context_t import_context)
{
	tc_result_t result;
	int line;
	int fd;

	if ((fd = tc_open_newwronly(mqt_path)) == -1) {
		if (errno == ENOENT)
			result = TC_ERR_DIRECTORY_NOT_FOUND;
		else if (errno == EEXIST)
			result = TC_ERR_MQT_ALREADY_EXIST;
		else
			result = TC_ERR_MQT_IO;
		line = __LINE__;
		goto end;
	}
	import_context->mqt_fd = fd;
	if ((fd = tc_open_rdwr(IMPORT_TMP_PATH)) == -1) {
		result = TC_ERR_FATAL;
		line = __LINE__;
		goto close_mqt;
	}
	import_context->tmp_fd = fd;
	if (tc_unlink(IMPORT_TMP_PATH) == -1) {
		result = TC_ERR_FATAL;
		line = __LINE__;
		goto close_tmp;
	}
	if ((import_context->mqt_path = strdup(mqt_path)) == NULL) {
		result = TC_ERR_OUT_OF_MEM;
		line = __LINE__;
		goto close_tmp;
	}
	return TC_OK;

close_tmp:
	tc_close(import_context->tmp_fd);
	import_context->tmp_fd = -1;
close_mqt:
	tc_close(import_context->mqt_fd);
	import_context->mqt_fd = -1;
end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/* Closes the files of the imported track. */
void fin_import_context_file(tc_import_context_t import_context)
{
	if (import_context->mqt_fd != -1)
		tc_close(import_context->mqt_fd);
	import_context->mqt_fd = -1;
	if (import_context->tmp_fd != -1)
		tc_close(import_context->tmp_fd);
	import_context->tmp_fd = -1;
	if (import_context->mqt_path != NULL)
		free(import_context->mqt_path);
	import_context->mqt_path = NULL;
}

/* Closes the files of an abandoned import and removes its MQT file. */
void fin_import_context_file_abort(tc_import_context_t import_context)
{
	if (import_context->mqt_fd != -1) {
		if (import_context->mqt_path != NULL)
			tc_unlink(import_context->mqt_path);
		tc_close(import_context->mqt_fd);
	}
	import_context->mqt_fd = -1;
	if (import_context->tmp_fd != -1)
		tc_close(import_context->tmp_fd);
	import_context->tmp_fd = -1;
	if (import_context->mqt_path != NULL)
		free(import_context->mqt_path);
	import_context->mqt_path = NULL;
}

/*
 * Initializes the ripper SAL for the first import context that uses it. Returns TC_OK, or the result of the call
 * that failed, logged with the line.
 */
tc_result_t init_import_sal(void)
{
	u_char *ocm;
	size_t ocm_size;
	tc_result_t result;
	int line;

	if (rip_ref_count == 0) {
		if ((result = load_ocm(OCM_RIPPER, &ocm, &ocm_size)) != TC_OK) {
			line = __LINE__;
			goto end;
		}
		if ((result = tc_error_map(rip_init(ocm, ocm_size), "rip_init()")) != TC_OK) {
			line = __LINE__;
			goto free;
		}
		free_ocm(ocm);
	}
	rip_ref_count++;
	return TC_OK;

free:
	free_ocm(ocm);
end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/* Releases the ripper SAL when the last import context that uses it is freed. */
void fin_import_sal(void)
{
	if (--rip_ref_count == 0)
		rip_fin();
}

/* Sets *quality_p to the quality of the encoder for the ATRAC3 bitrate given; any other bitrate leaves it. */
void set_quality(int bitrate, int stereo_mode, int *quality_p)
{
	struct {
		tc_at3_bitrate_t bitrate;
		tc_at3_mode_t stereo_mode;
	} qualities[AT3_BITRATE_NUM] = {
		{ TC_AT3_BITRATE_33K, TC_AT3_MODE_STEREO_JOINT },
		{ TC_AT3_BITRATE_47K, TC_AT3_MODE_STEREO_JOINT },
		{ TC_AT3_BITRATE_66K, TC_AT3_MODE_STEREO_JOINT },
		{ TC_AT3_BITRATE_94K, TC_AT3_MODE_STEREO_JOINT },
		{ TC_AT3_BITRATE_105K, TC_AT3_MODE_STEREO_DUAL },
		{ TC_AT3_BITRATE_132K, TC_AT3_MODE_STEREO_DUAL },
		{ TC_AT3_BITRATE_146K, TC_AT3_MODE_STEREO_DUAL },
		{ TC_AT3_BITRATE_176K, TC_AT3_MODE_STEREO_DUAL },
	};
	int i;

	for (i = 0; i < AT3_BITRATE_NUM; i++) {
		if (bitrate == qualities[i].bitrate) {
			*quality_p = i;
			return;
		}
	}
}

/*
 * Sets *quality_p to the quality of the encoder for the audio parameters *audio_param_p. Returns TC_OK, or
 * TC_ERR_UNSUPPORTED_AUDIO_PARAM if no quality has them.
 */
tc_result_t set_quality2(tc_audio_param_t *audio_param_p, int *quality_p)
{
	struct {
		tc_bitrate_t bitrate;
		tc_stereo_mode_t stereo_mode;
	} qualities[AT3_BITRATE_NUM] = {
		{ 33000, TC_STEREO_MODE_STEREO_JOINT },
		{ 47000, TC_STEREO_MODE_STEREO_JOINT },
		{ 66000, TC_STEREO_MODE_STEREO_JOINT },
		{ 94000, TC_STEREO_MODE_STEREO_JOINT },
		{ 105000, TC_STEREO_MODE_STEREO_DUAL },
		{ 132000, TC_STEREO_MODE_STEREO_DUAL },
		{ 146000, TC_STEREO_MODE_STEREO_DUAL },
		{ 176000, TC_STEREO_MODE_STEREO_DUAL },
	};
	int i;

	if (audio_param_p->codec != TC_CODEC_AT3)
		return TC_ERR_UNSUPPORTED_AUDIO_PARAM;
	for (i = 0; i < AT3_BITRATE_NUM; i++) {
		if (audio_param_p->bitrate == qualities[i].bitrate) {
			if (audio_param_p->stereo_mode != qualities[i].stereo_mode)
				return TC_ERR_UNSUPPORTED_AUDIO_PARAM;
			*quality_p = i;
			return TC_OK;
		}
	}
	return TC_ERR_UNSUPPORTED_AUDIO_PARAM;
}

/*
 * Encodes the size bytes of PCM data at buf and appends them to the temporary file of the track; is_last marks the
 * last block. Returns TC_OK, or the result of the call that failed, logged with the line.
 */
tc_result_t encode_and_write(tc_import_context_t import_context, u_char *buf, int size, tc_bool_t is_last)
{
	u_char *enc_buf;
	int enc_size;
	tc_result_t result;
	int line;

	if ((enc_buf = malloc(ENCODE_BUF_SIZE)) == NULL) {
		result = TC_ERR_OUT_OF_MEM;
		line = __LINE__;
		goto end;
	}
	enc_size = ENCODE_BUF_SIZE;
	if ((result = tc_error_map(rip_pcm2mqt_conv_blk(buf, size, enc_buf, &enc_size, import_context->encoder_id,
	                               import_context->wm_id, &import_context->content_attr, import_context->blk_data,
	                               &import_context->blk_count, is_last),
	         "rip_pcm2mqt_conv_blk()"))
	    != TC_OK) {
		import_context->encode_failed = TC_TRUE;
		line = __LINE__;
		goto free_buf;
	}
	if (tc_write(import_context->tmp_fd, enc_buf, enc_size) != enc_size) {
		result = TC_ERR_FATAL;
		line = __LINE__;
		goto free_buf;
	}
	free(enc_buf);
	return TC_OK;

free_buf:
	free(enc_buf);
end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}
