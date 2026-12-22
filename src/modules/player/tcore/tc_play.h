/*
 * Playback of an MQT track by the OpenMG core: ATRAC3 audio decrypted and decoded to PCM, JPEG
 * pictures decrypted; and the MQT file a stream is written to while it is played.
 */
#ifndef TC_PLAY_H
#define TC_PLAY_H

#include <sys/types.h>

#include "tc_types.h"
#include "tc_mqt.h"
#include "tsalwrap.h"
#include "rendering_service.h"
#include "qt/mqtparse_api.h"

/* The decryption state of a track, kept by the MQT file layer (mf_api.c) and the renderer. */
typedef struct tc_play_crypt {
	/* 0x00 */ u_char unk_00[48];
	/* 0x30 */ u_char fringe_iv[8]; /* the IV of the next block of a picture */
	/* 0x38 */ u_char unk_38[16];
	/* 0x48 */ tc_render_context_t render;
} /* size = 0x10108 */ tc_play_crypt_t;

typedef struct tc_play_context *tc_play_context_t;

struct tc_play_context {
	/* 0x00 */ tc_mqt_context_t mqt_context;
	/* 0x04 */ unsigned int track_no;
	/* 0x08 */ tc_mqt_track_info_t track_info;
	/* 0x18 */ tc_bool_t seek_requested;
	/* 0x1C */ unsigned int time; /* the position, in ms */
	/* 0x20 */ int at3_bitrate;   /* the parameters of the ATRAC3 decoder */
	/* 0x24 */ int at3_mode;
	/* 0x28 */ tc_play_crypt_t crypt;
} /* size = 0x10130 */;

tc_result_t tc_init_mqt_context_for_streaming(tc_mqt_context_t *mqt_context_p);
tc_result_t tc_play_init_context(tc_mqt_context_t mqt_context, unsigned int track_no, char *ur_path,
    tc_play_context_t *play_context_p);
tc_result_t tc_play_progress(tc_play_context_t play_context, u_char *buf, unsigned int *size_p);
tc_result_t tc_append_to_mqt(tc_mqt_context_t mqt_context, u_char *buf, size_t size, tc_bool_t *initialized_p);
tc_result_t tc_play_fin_context(tc_play_context_t play_context);
tc_result_t tc_seek(tc_play_context_t play_context, unsigned int time);

#endif /* TC_PLAY_H */
