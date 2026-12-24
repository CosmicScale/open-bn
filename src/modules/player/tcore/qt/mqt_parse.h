/*
 * The parser of the QT library: the atoms of an MQT file found by their path, the attributes of its tracks, and
 * the sample tables of a media with the positions in it that the media data is read from.
 */
#ifndef MQT_PARSE_H
#define MQT_PARSE_H

#include <sys/types.h>

#include "mqtinf.h"

/* The attributes of a track, read from its track atom. */
typedef struct _MqtTrackAttr {
	/* 0x00 */ u_int64_t offset; /* of the track atom in the file */
	/* 0x08 */ u_int32_t media_type;
	/* 0x0C */ u_int32_t data_format;
	/* 0x10 */ u_int32_t data_format2; /* of a protected track, 0 otherwise */
	/* 0x14 */ u_int32_t presen_type; /* of the track property atom, 0 without one */
} /* size = 0x18 */ MqtTrackAttr;

/* A time in the time scale of a media, and a set of flags. */
typedef u_int32_t scaled_time_t;
typedef u_int32_t flag_t;

/* The data of a media from a time on, as long as a size allows. */
typedef struct _MqtMediaAccess {
	/* 0x00 */ scaled_time_t req_start_time; /* in the time scale of the media */
	/* 0x04 */ u_int32_t req_bytes; /* the most bytes to read */
	/* 0x08 */ scaled_time_t start_time; /* of the first sample */
	/* 0x0C */ scaled_time_t end_time; /* of the sample after the last one */
	/* 0x10 */ u_int32_t bytes;
	/* 0x18 */ u_int64_t start_offset; /* in the file */
	/* 0x20 */ u_char *data;
} /* size = 0x28 */ MqtMediaAccess;

/* The states of a position in a media: each one has what the ones before it have. */
enum media_access_position_status {
	MQT_MAP_STAT_INIT_DONE = 1,
	MQT_MAP_STAT_SAMPLE_NUM_READY = 2,
	MQT_MAP_STAT_CHUNK_NUM_READY = 3,
	MQT_MAP_STAT_CHUNK_OFFSET_READY = 4,
	MQT_MAP_STAT_DATA_ACCESS_READY = 5
};

typedef enum media_access_position_status map_stat_t;

/* A position in a media: a sample, its chunk and where they are in the file. */
typedef struct _MqtMediaAccessPosition {
	/* 0x00 */ map_stat_t status; /* 0 until initialized */
	/* 0x04 */ scaled_time_t regular_time; /* of the sample, in the time scale of the media */
	/* 0x08 */ u_int32_t sample_num;
	/* 0x10 */ u_int64_t regular_offset; /* of the sample from the one a search by offset started at */
	/* 0x18 */ u_int32_t chunk_num;
	/* 0x1C */ u_int32_t head_sample_num;
	/* 0x20 */ u_int32_t samples_in_chunk;
	/* 0x24 */ u_int32_t offset_in_chunk; /* of the sample */
	/* 0x28 */ u_int32_t bytes_in_chunk;
	/* 0x30 */ u_int64_t chunk_offset; /* in the file */
	/* 0x38 */ u_int32_t sd_id; /* unused, but part of the layout */
} /* size = 0x40 */ MqtMediaAccessPos;

/* The sample tables of a media. */
typedef struct _MqtMediaAccessRefData {
	/* 0x00 */ MqtTimeToSampleAtom stts;
	/* 0x14 */ MqtSampleToChunkAtom stsc;
	/* 0x28 */ MqtSampleSizeAtom stsz;
	/* 0x40 */ MqtChunkOffsetAtom stco;
} /* size = 0x54 */ MqtMediaAccessRefData;

/*
 * How the samples of a media are compressed, from its handler and its only sample description: a fixed
 * compression (compressionID -1) packs samplesPerPacket samples in a packet of bytesPerFrame bytes.
 */
typedef struct _MqtCompressionInfo {
	/* 0x00 */ u_int32_t media_type;
	/* 0x04 */ u_int32_t n_stsd; /* the number of sample descriptions; the rest is read only if it is 1 */
	/* 0x08 */ u_int32_t data_format;
	/* 0x0C */ u_int16_t soun_desc_version; /* of the sound description */
	/* 0x0E */ u_int16_t numChannels;
	/* 0x10 */ u_int16_t compressionID;
	/* 0x12 */ u_int16_t padding;
	/* 0x14 */ u_int32_t samplesPerPacket;
	/* 0x18 */ u_int32_t bytesPerPacket;
	/* 0x1C */ u_int32_t bytesPerFrame;
	/* 0x20 */ u_int32_t bytesPerSample;
	/* 0x24 */ u_int32_t
	    comp_ratio_numerator; /* the compressed bytes for comp_ratio_denominator uncompressed ones */
	/* 0x28 */ u_int32_t comp_ratio_denominator;
	/* 0x2C */ u_int32_t padding2;
} /* size = 0x30 */ MqtCompressionInfo;

/* The access information of a media: its header, the compression and the sample tables, and two positions. */
typedef struct _MqtMediaAccessInfo {
	/* 0x000 */ u_int64_t track_offset; /* of the track atom in the file */
	/* 0x008 */ u_int32_t time_scale;
	/* 0x00C */ u_int32_t duration;
	/* 0x010 */ MqtCompressionInfo comp_info;
	/* 0x040 */ MqtMediaAccessRefData mard;
	/* 0x098 */ MqtMediaAccessPos start_map; /* the start of the data read */
	/* 0x0D8 */ MqtMediaAccessPos end_map; /* the end of the data read by time */
} /* size = 0x118 */ MqtMediaAccessInfo;

mqt_ret_t mqtFGetSampleDescExtOffset(int fd, u_int64_t offset, u_int32_t type, u_int64_t *ext_offset);
u_int64_t mqtCountDataSize(MqtSampleSizeAtom *stsz);
mqt_ret_t mqtFCountChildAtoms(int fd, u_int32_t size, u_int32_t *num);
mqt_ret_t mqtFSeekDecompressionParams(int fd, u_int64_t offset, u_int64_t *stsd_offset, AtomSizeAndType *st);
u_int64_t mqtFCalcNextAtomOffset(int fd, AtomSizeAndType *st);
mqt_ret_t mqtFGlanceAtomSizeAndType(int fd, AtomSizeAndType *st);
mqt_ret_t mqtFGetAtomSizeAndType(int fd, AtomSizeAndType *st, u_int32_t *header_size);
mqt_ret_t mqtFSeekForAtomEnd(int fd, AtomSizeAndType *st, u_int32_t header_size, u_int64_t *body_size);
mqt_ret_t mqtFGetOffsetByPath(int fd, char *path, u_int64_t *offset, AtomSizeAndType *st);
mqt_ret_t mqtFGetBrosCount(int fd, char *path, char *type, u_int32_t *count);
mqt_ret_t mqtFGetTrackNum(int fd, u_int32_t *ntracks_p);
mqt_ret_t mqtFGetTrackAttr(int fd, u_int32_t ntracks, MqtTrackAttr *attr);
mqt_ret_t mqtFGetMediaDataBySample(int fd, u_int32_t sample_no, u_int32_t nsamples, u_char *buf, u_int32_t *size_p,
    MqtMediaAccessInfo *info);
u_int32_t mqtGetMaxChunkSize(MqtSampleToChunkAtom *stsc, MqtSampleSizeAtom *stsz, MqtChunkOffsetAtom *stco);
mqt_ret_t mqtFGetMediaDataOfAChunk(int fd, u_int32_t chunk_no, u_int32_t *size_p, u_char *buf,
    MqtMediaAccessInfo *info);
u_int32_t mqtGetMaxSampleSize(MqtSampleSizeAtom *stsz);
mqt_ret_t mqtFGetMediaDataOfASample(int fd, u_int32_t sample_no, u_int32_t *size_p, u_char *buf,
    MqtMediaAccessInfo *info);
u_int32_t mqtConvMSecToScaledTime(u_int32_t msec, u_int32_t time_scale);
u_int32_t mqtConvScaledTimeToMSec(u_int32_t scaled_time, u_int32_t time_scale);
mqt_ret_t mqtGetRegularMediaAccess(MqtMediaAccess *rma, MqtMediaAccessInfo *info);
mqt_ret_t mqtFGetMediaDataByRegularTime(int fd, MqtMediaAccess *rma, MqtMediaAccessInfo *info);
mqt_ret_t mqtFGetMediaData(int fd, u_int64_t offset, u_int32_t size, u_char *buf, MqtMediaAccessInfo *info);
mqt_ret_t mqtFGetMediaDataByTime(int fd, MqtMediaAccess *rma, MqtMediaAccessInfo *info);
mqt_ret_t mqtFGetMediaAccessInfo(int fd, u_int64_t offset, MqtMediaAccessInfo *info);
void mqtFreeMediaAccessInfo(MqtMediaAccessInfo *info);
mqt_ret_t mqtConvTimeToSampleNum(MqtTimeToSampleAtom *stts, u_int32_t scaled_time, MqtMediaAccessPos *access);
mqt_ret_t mqtConvSampleNumToTime(MqtTimeToSampleAtom *stts, u_int32_t sample_no, u_int32_t *scaled_time_p);
mqt_ret_t mqtConvChunkNumToSampleNum(MqtSampleToChunkAtom *stsc, MqtChunkOffsetAtom *stco, u_int32_t chunk_no,
    u_int32_t *first_p, u_int32_t *end_p);
mqt_ret_t mqtConvSampleNumToChunkNum(MqtSampleToChunkAtom *stsc, MqtChunkOffsetAtom *stco, MqtMediaAccessPos *access);
mqt_ret_t mqtConvChunkNumToOffset(MqtChunkOffsetAtom *stco, MqtSampleSizeAtom *stsz, MqtMediaAccessPos *access);
u_int32_t mqtGetCompressedBytes(u_int32_t bytes, u_int32_t sd_index, MqtCompressionInfo *comp);
u_int32_t mqtGetUnCompressedBytes(u_int32_t bytes, u_int32_t sd_index, MqtCompressionInfo *comp);
mqt_ret_t mqtFGetCompressionInfo(int fd, u_int64_t offset, u_int32_t sd_index, MqtCompressionInfo *comp);
mqt_ret_t mqtGetBytesBetweenSamples(MqtSampleSizeAtom *stsz, u_int32_t from, u_int32_t to, u_int32_t *size_p);
mqt_ret_t mqtConvOffsetToSampleNum(MqtSampleSizeAtom *stsz, u_int32_t offset, u_int32_t start,
    MqtMediaAccessPos *access);
mqt_ret_t mqtSetSampleNumToMediaAccessPos(u_int32_t sample_no, MqtMediaAccessPos *access, MqtMediaAccessRefData *stbl);
u_int32_t mqtGetSampleSize(MqtSampleSizeAtom *stsz, u_int32_t sample_no);

#endif /* MQT_PARSE_H */
