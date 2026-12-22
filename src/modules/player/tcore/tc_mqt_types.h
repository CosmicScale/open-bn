/*
 * Public types of the MQT files of the OpenMG core (tcore): the context of an open file and the information on its
 * tracks. size_t comes from the includer.
 */
#ifndef TC_MQT_TYPES_H
#define TC_MQT_TYPES_H

#include "tc_base_types.h"

typedef struct tc_mqt_context *tc_mqt_context_t;

typedef int tc_file_handle_t;

typedef enum {
	TC_MEDIA_DATA_AUDIO = 0,
	TC_MEDIA_DATA_VIDEO = 1,
	TC_MEDIA_DATA_UNKNOWN = 2
} tc_media_data_t;

typedef struct {
	/* 0x00 */ unsigned int sampling_rate;
	/* 0x04 */ tc_bitrate_t bitrate;
	/* 0x08 */ tc_stereo_mode_t stereo_mode;
} /* size = 0xC */ tc_audio_info_t;

typedef struct {
	/* 0x00 */ tc_media_data_t media_data;
	/* 0x04 */ tc_codec_t codec;
	/* 0x08 */ size_t min_buf_size;
	/* 0x0C */ tc_bool_t encrypted;
} /* size = 0x10 */ tc_mqt_track_info2_t;

typedef enum {
	TC_TRACK_MEDIA_DATA_AUDIO = 0,
	TC_TRACK_MEDIA_DATA_VIDEO = 1,
	TC_TRACK_MEDIA_DATA_UNKNOWN = 2
} tc_track_media_data_t;

typedef enum {
	TC_TRACK_CODEC_AT3 = 0,
	TC_TRACK_CODEC_MPEG4 = 1,
	TC_TRACK_CODEC_JPEG = 2,
	TC_TRACK_CODEC_UNKNOWN = 3
} tc_track_codec_t;

typedef struct {
	/* 0x00 */ unsigned int sampling_rate;
	/* 0x04 */ tc_at3_bitrate_t bitrate;
	/* 0x08 */ tc_at3_mode_t stereo_mode;
} /* size = 0xC */ tc_at3_info_t;

typedef struct {
	/* 0x00 */ tc_track_media_data_t media_data;
	/* 0x04 */ tc_track_codec_t codec;
	/* 0x08 */ size_t min_buf_size;
	/* 0x0C */ tc_bool_t encrypted;
} /* size = 0x10 */ tc_mqt_track_info_t;

#endif /* TC_MQT_TYPES_H */
