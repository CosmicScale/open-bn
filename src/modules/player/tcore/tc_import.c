/*
 * Import of a track into an MQT file: the encoder takes the PCM data of the track and writes it, encrypted under the
 * usage right of the import service, to a new MQT file.
 */
#include <sys/types.h>
#include <stdlib.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_dataloader.h"
#include "tc_import.h"
#include "tc_import_util.h"
#include "tc_import_mqt.h"

/* The format of an EKB: no function of the core reads or writes it. */
int ekb_format;

/*
 * Creates in *import_context_p an import context for the audio parameters *audio_param_p. Returns TC_OK, or the
 * result of the call that failed, logged with the line.
 */
tc_result_t tc_import_init_context2(tc_audio_param_t *audio_param_p, tc_import_context_t *import_context_p)
{
	tc_result_t result;
	int line;

	if ((result = init_import_context(import_context_p)) != TC_OK) {
		line = __LINE__;
		goto end;
	}
	if ((result = set_quality2(audio_param_p, &(*import_context_p)->quality)) != TC_OK) {
		line = __LINE__;
		goto fin;
	}
	if ((result = init_import_sal()) != TC_OK) {
		line = __LINE__;
		goto fin;
	}
	return TC_OK;

fin:
	fin_import_context(*import_context_p);
end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/*
 * Starts the import of a track of track_size bytes into the new MQT file mqt_path, under the usage right at ur_path.
 * Returns TC_OK, or the result of the call that failed, logged with the line.
 */
tc_result_t tc_import_start_track(tc_import_context_t import_context, char *mqt_path, char *ur_path, int track_size)
{
	tc_result_t result;
	int line;

	if ((result = load_ur_data(ur_path, &import_context->ur_data, &import_context->ur_size)) != TC_OK) {
		line = __LINE__;
		goto end;
	}
	if ((result = init_import_context_security_data(import_context)) != TC_OK) {
		line = __LINE__;
		goto free_ur;
	}
	if ((result = init_import_context_encoder(track_size, import_context)) != TC_OK) {
		line = __LINE__;
		goto fin_security_data;
	}
	if ((result = init_import_context_file(mqt_path, import_context)) != TC_OK) {
		line = __LINE__;
		goto fin_encoder;
	}
	return TC_OK;

fin_encoder:
	fin_import_context_encoder(import_context);
fin_security_data:
	fin_import_context_security_data(import_context);
free_ur:
	tc_free_data(import_context->ur_data);
	import_context->ur_data = NULL;
end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/*
 * Encodes and writes the size bytes of PCM data at buf; the last block of the track is the one that reaches its
 * size. Returns TC_OK, or the result of encode_and_write(), logged with the line.
 */
tc_result_t tc_import_progress(tc_import_context_t import_context, u_char *buf, int size)
{
	tc_result_t result;
	tc_bool_t is_last;

	import_context->written_size += size;
	is_last = TC_FALSE;
	if (import_context->written_size >= import_context->track_size)
		is_last = import_context->written_size == import_context->track_size;
	if ((result = encode_and_write(import_context, buf, size, is_last)) != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	return TC_OK;
}

/*
 * Completes the MQT file of the imported track and releases what tc_import_start_track() set up. Returns TC_OK,
 * TC_ERR_FATAL if fewer bytes than the size of the track were written, or the result of make_mqt_file(), logged
 * with the line.
 */
tc_result_t tc_import_end_track(tc_import_context_t import_context)
{
	tc_result_t result;
	int line;

	if (import_context->track_size > 0 && import_context->written_size != import_context->track_size) {
		line = __LINE__;
		result = TC_ERR_FATAL;
		goto end;
	}
	if ((result = make_mqt_file(import_context)) != TC_OK) {
		line = __LINE__;
		goto end;
	}
	fin_import_context_file(import_context);
	fin_import_context_security_data(import_context);
	tc_free_data(import_context->ur_data);
	import_context->ur_data = NULL;
	return TC_OK;

end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/* Frees the import context, abandoning the file of a track still being imported. Returns TC_OK. */
tc_result_t tc_import_fin_context(tc_import_context_t import_context)
{
	fin_import_context_encoder(import_context);
	if (import_context->ur_data != NULL && import_context->mqt_path != NULL && import_context->mqt_fd != -1
	    && import_context->tmp_fd != -1) {
		fin_import_context_file_abort(import_context);
		fin_import_context_security_data(import_context);
		tc_free_data(import_context->ur_data);
		import_context->ur_data = NULL;
	}
	fin_import_sal();
	fin_import_context(import_context);
	return TC_OK;
}

/*
 * Creates in *import_context_p an import context for the ATRAC3 bitrate and stereo mode given. Returns TC_OK, or
 * the result of the call that failed, logged with the line.
 */
tc_result_t tc_import_init_context(int bitrate, int stereo_mode, tc_import_context_t *import_context_p)
{
	tc_result_t result;
	int line;

	if ((result = init_import_context(import_context_p)) != TC_OK) {
		line = __LINE__;
		goto end;
	}
	set_quality(bitrate, stereo_mode, &(*import_context_p)->quality);
	if ((result = init_import_sal()) != TC_OK) {
		line = __LINE__;
		goto fin;
	}
	return TC_OK;

fin:
	fin_import_context(*import_context_p);
end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}
