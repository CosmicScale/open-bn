/*
 * Basic types of the OpenMG core (tcore): booleans and the audio parameters of a track.
 */
#ifndef TC_BASE_TYPES_H
#define TC_BASE_TYPES_H

typedef enum {
	TC_FALSE = 0,
	TC_TRUE = 1
} tc_bool_t;

typedef unsigned int tc_bitrate_t;

typedef enum {
	TC_CODEC_AT = 0,
	TC_CODEC_AT3 = 1,
	TC_CODEC_AT3PLUS = 2,
	TC_CODEC_MPEG4 = 3,
	TC_CODEC_JPEG = 4,
	TC_CODEC_UNKNOWN = 5
} tc_codec_t;

typedef enum {
	TC_STEREO_MODE_STEREO_JOINT = 0,
	TC_STEREO_MODE_STEREO_DUAL = 1
} tc_stereo_mode_t;

typedef struct {
	/* 0x00 */ tc_codec_t codec;
	/* 0x04 */ tc_bitrate_t bitrate;
	/* 0x08 */ tc_stereo_mode_t stereo_mode;
} /* size = 0xC */ tc_audio_param_t;

typedef enum {
	TC_AT3_BITRATE_33K = 0,
	TC_AT3_BITRATE_47K = 1,
	TC_AT3_BITRATE_66K = 2,
	TC_AT3_BITRATE_94K = 3,
	TC_AT3_BITRATE_105K = 4,
	TC_AT3_BITRATE_132K = 5,
	TC_AT3_BITRATE_146K = 6,
	TC_AT3_BITRATE_176K = 7
} tc_at3_bitrate_t;

typedef enum {
	TC_AT3_MODE_STEREO_JOINT = 0,
	TC_AT3_MODE_STEREO_DUAL = 1
} tc_at3_mode_t;

#endif /* TC_BASE_TYPES_H */
