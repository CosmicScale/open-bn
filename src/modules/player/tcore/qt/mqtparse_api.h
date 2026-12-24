/*
 * The parser API of the QT library: the user data entries, the movie header, the video and ATRAC3 parameters, the
 * jacket picture and the security information of a track, read from an MQT file.
 */
#ifndef MQTPARSE_API_H
#define MQTPARSE_API_H

#include <sys/types.h>

#include "mqt_parse.h"

/* The parameters of a video track. */
typedef struct _MqtVideoParams {
	/* 0x00 */ u_int32_t width;
	/* 0x04 */ u_int32_t height;
	/* 0x08 */ u_int32_t n_samples;
	/* 0x0C */ fixed_t h_res;
	/* 0x10 */ fixed_t v_res;
} /* size = 0x14 */ MqtVideoParams;

/* The parameters of an ATRAC3 track. */
typedef struct _MqtAt3Params {
	/* 0x00 */ u_int32_t mode; /* channel mode, see qt/utils/atr3inf.h */
	/* 0x04 */ u_int32_t kbps;
} /* size = 0x8 */ MqtAt3Params;

/* Where an atom of the security information is, and its size and type. */
typedef struct _MqtSecAtomParams {
	/* 0x00 */ u_int64_t offset;
	/* 0x08 */ AtomSizeAndType st;
} /* size = 0x18 */ MqtSecAtomParams;

/* The atoms of the security information of a track. */
typedef struct _MqtSecInfoParams {
	/* 0x00 */ MqtSecAtomParams schm;
	/* 0x18 */ MqtSecAtomParams ckdt;
	/* 0x30 */ MqtSecAtomParams tekb;
	/* 0x48 */ MqtSecAtomParams catb;
	/* 0x60 */ MqtSecAtomParams cert;
	/* 0x78 */ MqtSecAtomParams csig;
} /* size = 0x90 */ MqtSecInfoParams;

/* The buffers the atoms of the security information are read into. */
typedef struct _MqtExtSecInfo {
	/* 0x00 */ u_int8_t *schm_str;
	/* 0x04 */ u_int8_t *ckdt_str;
	/* 0x08 */ u_int8_t *tekb_str;
	/* 0x0C */ u_int8_t *catb_str;
	/* 0x10 */ u_int8_t *cert_str;
	/* 0x14 */ u_int8_t *csig_str;
} /* size = 0x18 */ MqtExtSecInfo;

/* The sizes of the atoms of the security information. */
typedef struct _MqtExtSecInfoSize {
	/* 0x00 */ u_int32_t schm_sz;
	/* 0x04 */ u_int32_t ckdt_sz;
	/* 0x08 */ u_int32_t tekb_sz;
	/* 0x0C */ u_int32_t catb_sz;
	/* 0x10 */ u_int32_t cert_sz;
	/* 0x14 */ u_int32_t csig_sz;
} /* size = 0x18 */ MqtExtSecInfoSize;

mqt_ret_t mqtFGetUdtaEntNum(int fd, u_int64_t offset, u_int32_t *num);
mqt_ret_t mqtFGetUdtaEntTypes(int fd, u_int64_t offset, u_int32_t *types);
mqt_ret_t mqtFGetUdtaEnt(int fd, u_int64_t offset, u_int32_t type, int index, void *ent);
void mqtFreeUdtaEnt(void *ent);
mqt_ret_t mqtFGetMovieResourceEndOffset(int fd, u_int64_t *offset);
mqt_ret_t mqtFGetVideoParams(int fd, u_int64_t offset, MqtVideoParams *params);
mqt_ret_t mqtFGetAt3Params(int fd, u_int64_t offset, MqtAt3Params *params);
mqt_ret_t mqtFGetMovieDuration(int fd, u_int32_t *duration_p);
mqt_ret_t mqtGetJcktPictOffset(int fd, u_int32_t *offset, u_int32_t *size);
mqt_ret_t mqtFGetSecInfoSize(int fd, u_int64_t offset, int flags, MqtExtSecInfoSize *size);
mqt_ret_t mqtFGetSecInfo(int fd, u_int64_t offset, int flags, MqtExtSecInfo *sinf);

#endif /* MQTPARSE_API_H */
