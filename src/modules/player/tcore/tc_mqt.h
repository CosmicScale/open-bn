/*
 * The MQT context of the core: an open MQT file, the wrapper of the MQT library around it and the
 * information on its tracks.
 */
#ifndef TC_MQT_H
#define TC_MQT_H

#include <sys/types.h>

#include "tc_types.h"

/* The media of a track, in MQTTrkInf.media. */
#define MQT_MEDIA_UNKNOWN 0
#define MQT_MEDIA_AUDIO 1
#define MQT_MEDIA_VIDEO 2

/* The format of a track, in MQTTrkInf.format. */
#define MQT_FORMAT_UNKNOWN 0
#define MQT_FORMAT_ATRAC3 1
#define MQT_FORMAT_MPEG4 2
#define MQT_FORMAT_JPEG 3
#define MQT_FORMAT_TEXT 4

struct mf_mqttrkinf_t {
	/* 0x00 */ unsigned int media;
	/* 0x04 */ unsigned int format;
	/* 0x08 */ u_int64_t offset;
	/* 0x10 */ unsigned int encrypted;
} /* size = 0x18 */;

typedef struct mf_mqttrkinf_t MQTTrkInf;

struct mf_mqtinf_t {
	/* 0x00 */ unsigned int track_num;
	/* 0x04 */ MQTTrkInf *track_inf;
	/* 0x08 */ unsigned int duration;
} /* size = 0xC */;

typedef struct mf_mqtinf_t MQTInf;

typedef struct mf_api_t *tc_mqt_wrapper_t;

typedef struct {
	/* 0x00 */ unsigned int ntracks;
	/* 0x04 */ tc_mqt_track_info_t *track_info_p;
	/* 0x08 */ unsigned int duration;
} /* size = 0xC */ tc_mqt_info_t;

typedef struct tc_track_context *tc_track_context_t;

struct tc_mqt_context {
	/* 0x00 */ tc_bool_t is_initialized;
	/* 0x04 */ int fd;
	/* 0x08 */ tc_mqt_wrapper_t mqt_wrapper;
	/* 0x0C */ tc_mqt_info_t mqt_info;
	/* 0x18 */ tc_track_context_t *tracks;
	/* 0x1C */ off_t pos;
} /* size = 0x20 */;

/* tc_init_context.c */
tc_result_t tc_init_mqt_context(const char *mqt_path, tc_mqt_context_t *mqt_context_p);
tc_result_t tc_fin_mqt_context(tc_mqt_context_t mqt_context);

/* tc_get_contents_info.c: the offset of a track in the file. */
tc_result_t get_track_offset(tc_mqt_context_t mqt_context, unsigned int track_no, off_t *track_offset_p);

#endif /* TC_MQT_H */
