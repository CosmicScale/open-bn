/*
 * The tracks of an open MQT file as the MQT file layer keeps them (mf_mqt.c): their attributes, the access
 * information of their media, the sample each one is at, and the parameters of the ATRAC3 track.
 */
#ifndef MF_MQT_H
#define MF_MQT_H

#include <sys/types.h>
#include <netinet/in.h>

#include "qt/mqt_parse.h"

/* A four-character code from its characters in the order of the file, as a host-order integer. */
#define MF_FOURCC(a, b, c, d) ntohl((a) | (b) << 8 | (c) << 16 | (d) << 24)

/* The state of a track. */
typedef struct _MfTrack {
	/* 0x00 */ u_int32_t seek_time;   /* the sample searched last, in the time scale of the media */
	/* 0x04 */ u_int32_t buf_size;    /* the size of the largest sample */
	/* 0x08 */ u_int32_t sample_time; /* the sample read last, in the time scale of the media */
	/* 0x0C */ u_int8_t unk_0C[0x14];
	/* 0x20 */ u_char *buf; /* a sample */
	/* 0x24 */ u_int32_t unk_24;
} /* size = 0x28 */ MfTrack;

/* The tracks of an MQT file. */
typedef struct _MfMqt {
	/* 0x00 */ u_int32_t ntracks;
	/* 0x04 */ MqtTrackAttr *attr;
	/* 0x08 */ MfTrack *track;
	/* 0x0C */ MqtMediaAccessInfo *access_info;
	/* 0x10 */ u_int32_t *sample_no; /* the next sample of each track */
	/* 0x14 */ u_int32_t at3_bitrate;
	/* 0x18 */ u_int32_t at3_bitrate_valid;
	/* 0x1C */ u_int32_t at3_su_size; /* the size of a sound unit */
	/* 0x20 */ u_int32_t at3_data_size;
} /* size = 0x24 */ MfMqt;

mqt_ret_t mfMqtInit(int fd, MfMqt *mqt);
mqt_ret_t mfMqtRelease(MfMqt *mqt);
mqt_ret_t mfMqtGetAudioData(int fd, MfMqt *mqt, u_int32_t track_no, u_int32_t *time_p, u_int32_t *size_p);
mqt_ret_t mfMqtGetAudioDataBySU(int fd, MfMqt *mqt, u_int32_t track_no, u_int32_t nsu, u_int32_t *time_p, u_char *buf,
    u_int32_t *size_p);
mqt_ret_t mfMqtSearchAudioTime(int fd, MfMqt *mqt, u_int32_t track_no, u_int32_t *time_p);
mqt_ret_t mfMqtGetMovieDuration(int fd, MfMqt *mqt, u_int32_t *duration_p);
u_int32_t mfMqtGetRequiredSize(MfMqt *mqt, u_int32_t track_no);

#endif /* MF_MQT_H */
