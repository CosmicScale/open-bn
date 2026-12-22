/*
 * The renderer of the OpenMG core: the DRM session a track is decrypted with and the decryption of
 * its blocks, ATRAC3 audio and pictures (rendering_service.c).
 */
#ifndef RENDERING_SERVICE_H
#define RENDERING_SERVICE_H

#include <sys/types.h>

#include "tc_types.h"
#include "tsalwrap.h"

/* The renderer state of a track. */
typedef struct {
	/* 0x00 */ void *decoder; /* the ATRAC3 decoder, NULL until it is needed */
	/* 0x04 */ u_char iv[8];
	/* 0x0C */ tc_bool_t iv_valid;
	/* 0x10 */ drm_context_t drm_context;
	/* 0x2C */ drm_file_table_t ftable; /* the files the content key is decrypted with */
	/* 0x8C */ drm_session_t session;   /* the content key of the track */
	/* 0x100BC */ u_char unk_100BC[4];
} /* size = 0x100C0 */ tc_render_context_t;

tc_result_t render_service_init(u_char *ur_data, int ur_size, char *secinfo, size_t secinfo_size, int at3_bitrate,
    int at3_mode, tc_render_context_t *render_p);
tc_result_t render_service_convblk(u_char *out, unsigned int *out_size_p, u_char *in, unsigned int in_size,
    tc_render_context_t *render_p);
tc_result_t render_service_fin(tc_render_context_t *render_p);
tc_result_t render_fringe_init(u_char *ur_data, int ur_size, char *secinfo, size_t secinfo_size,
    tc_render_context_t *render_p);
tc_result_t render_fringe_convblk(u_char *out, unsigned int *out_size_p, u_char *in, unsigned int in_size, u_char *iv,
    tc_render_context_t *render_p);
tc_result_t render_fringe_fin(tc_render_context_t *render_p);

/* tsalwrap/renderer.c, where iv_valid_p is an int *. */
tsalwrap_ret_code_t rend_mqt2pcm_conv_blk(u_char *out, unsigned int *out_size_p, u_char *in, unsigned int in_size,
    void *decoder, u_char *iv, tc_bool_t *iv_valid_p, drm_session_t *session);
tsalwrap_ret_code_t rend_fringe_conv_blk(u_char *out, unsigned int *out_size_p, u_char *in, unsigned int in_size,
    u_char *iv, drm_session_t *session);

#endif /* RENDERING_SERVICE_H */
