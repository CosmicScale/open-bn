/*
 * Import of a track into an MQT file (ripping): the import context of the core, which holds the encoder, the
 * usage right of the new track and the files the track is written to.
 */
#ifndef TC_IMPORT_H
#define TC_IMPORT_H

#include <sys/types.h>

#include "tsalwrap.h"
#include "tc_types.h"

/* The size of the buffer the signature of the new track is built in. */
#define TC_IMPORT_SIG_BUF_SIZE 0x10000

/*
 * The attributes of the content of the track being imported, opaque to the core: the SALs fill them (the DRM SAL
 * with the content key, rip_pcm2mqt_conv_blk() block by block) and rip_get_content_attr() reads them back when the
 * MQT file is made. The core only presets the bytes at offset 4.
 */
struct tc_import_content_attr {
	/* 0x00 */ u_char header[4];
	/* 0x04 */ u_char preset[8];
	/* 0x0C */ u_char data[0x20];
} /* size = 0x2C */;

struct tc_import_context {
	/* 0x00000 */ int encoder_id;
	/* 0x00004 */ int wm_id;
	/* 0x00008 */ int track_size;
	/* 0x0000C */ int written_size;
	/* 0x00010 */ int quality;
	/* 0x00014 */ u_char *ur_data;
	/* 0x00018 */ int ur_size;
	/* 0x0001C */ u_char blk_data[8];
	/* 0x00024 */ int blk_count;
	/* 0x00028 */ drm_context_t drm_context;
	/* 0x00044 */ struct tc_import_content_attr content_attr;
	/* 0x00070 */ u_char sig[TC_IMPORT_SIG_BUF_SIZE];
	/* 0x10070 */ int sig_size;
	/* 0x10074 */ int mqt_fd;
	/* 0x10078 */ int tmp_fd;
	/* 0x1007C */ char *mqt_path;
	/* 0x10080 */ tc_bool_t encode_failed;
	/* 0x10084 */ char service_id[4];
} /* size = 0x10088 */;

typedef struct tc_import_context *tc_import_context_t;

tc_result_t tc_import_init_context2(tc_audio_param_t *audio_param_p, tc_import_context_t *import_context_p);
tc_result_t tc_import_start_track(tc_import_context_t import_context, char *mqt_path, char *ur_path, int track_size);
tc_result_t tc_import_progress(tc_import_context_t import_context, u_char *buf, int size);
tc_result_t tc_import_end_track(tc_import_context_t import_context);
tc_result_t tc_import_fin_context(tc_import_context_t import_context);
tc_result_t tc_import_init_context(int bitrate, int stereo_mode, tc_import_context_t *import_context_p);

#endif /* TC_IMPORT_H */
