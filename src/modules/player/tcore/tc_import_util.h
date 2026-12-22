/*
 * The steps of an import (tc_import_util.c): the import context, its security data, encoder and files, the ripper
 * SAL, the quality of the encoder and the encoding of the PCM data.
 */
#ifndef TC_IMPORT_UTIL_H
#define TC_IMPORT_UTIL_H

#include <sys/types.h>

#include "tsalwrap.h"
#include "tc_types.h"
#include "tc_import.h"

tc_result_t do_complete(tc_import_context_t import_context);
tc_result_t init_import_context(tc_import_context_t *import_context_p);
void fin_import_context(tc_import_context_t import_context);
tc_result_t init_import_context_security_data(tc_import_context_t import_context);
void fin_import_context_security_data(tc_import_context_t import_context);
tc_result_t init_import_context_encoder(int track_size, tc_import_context_t import_context);
void fin_import_context_encoder(tc_import_context_t import_context);
tc_result_t init_import_context_file(char *mqt_path, tc_import_context_t import_context);
void fin_import_context_file(tc_import_context_t import_context);
void fin_import_context_file_abort(tc_import_context_t import_context);
tc_result_t init_import_sal(void);
void fin_import_sal(void);
void set_quality(int bitrate, int stereo_mode, int *quality_p);
tc_result_t set_quality2(tc_audio_param_t *audio_param_p, int *quality_p);
tc_result_t encode_and_write(tc_import_context_t import_context, u_char *buf, int size, tc_bool_t is_last);

/*
 * tsalwrap/ripper.c, which takes the content attributes with the signature after them as the drm_session_t they are
 * (see struct tc_import_context).
 */
tsalwrap_ret_code_t rip_pcm2mqt_conv_blk(u_char *buf, int size, u_char *enc_buf, int *enc_size_p, int encoder_id,
    int wm_id, struct tc_import_content_attr *content_attr, u_char *blk_data, int *blk_count_p, tc_bool_t is_last);
tsalwrap_ret_code_t rip_get_content_attr(struct tc_import_content_attr *content_attr, u_char *catb,
    u_int32_t *catb_size_p, u_char *eck, int *eck_size_p, u_char *iv, int *iv_size_p);

#endif /* TC_IMPORT_UTIL_H */
