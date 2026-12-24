/*
 * The MQT file layer of the core (mf_api.c): the tracks of an open MQT file, the ATRAC3 data of its sound
 * tracks read by sound units, and the information on the file.
 */
#ifndef MF_API_H
#define MF_API_H

#include <sys/types.h>

#include "tc_types.h"
#include "tc_mqt.h"
#include "mf_mqt.h"

/* The decryption state of a track (tc_play.h). */
struct tc_play_crypt;

/* The ATRAC3 parameters of a sound track and a buffer for one block of its sound units. */
typedef struct _MfAt3Param {
	/* 0x0000 */ u_char buf[0x4000];
	/* 0x4000 */ int bitrate_index;
	/* 0x4004 */ u_int32_t bitrate; /* in kbps */
	/* 0x4008 */ u_int32_t su_count; /* the sound units of a block */
	/* 0x400C */ u_int32_t su_size;
	/* 0x4010 */ int total_su;
	/* 0x4014 */ int cur_su; /* the next sound unit */
	/* 0x4018 */ u_int32_t frame_size;
	/* 0x401C */ u_char unk_401C[0x24];
} /* size = 0x4040 */ MfAt3Param;

/* An open MQT file. */
struct mf_api_t {
	/* 0x00 */ int fd;
	/* 0x04 */ MfMqt mqt;
	/* 0x28 */ MfAt3Param **at3; /* of each track, NULL if it is not ATRAC3 */
	/* 0x2C */ u_int32_t seek_time; /* the time searched last, in ms */
} /* size = 0x30 */;

tc_result_t mfApiInit(tc_mqt_wrapper_t api, int fd);
void mfApiRelease(tc_mqt_wrapper_t api);
tc_result_t mfCGetEncAT3SU(tc_mqt_wrapper_t api, unsigned int track_no, int nsu, unsigned int *time_p, u_char *buf,
    unsigned int *size_p);
tc_result_t mfCPDGetEncAudioDataBySU(tc_mqt_wrapper_t api, tc_bool_t whole_block, u_char *buf, int nsu,
    unsigned int track_no, unsigned int *size_p);
tc_result_t mfCGetEncFringeData(tc_mqt_wrapper_t api, unsigned int track_no, unsigned int *time_p, int *size_p,
    struct tc_play_crypt *crypt_p);
tc_result_t mfCSeekFromTime(tc_mqt_wrapper_t api, int track_no, unsigned int *time_p);
tc_result_t mfCSeekFringeFromTime(tc_mqt_wrapper_t api, int track_no, unsigned int *time_p);
tc_result_t mfCFixEncAudioDataIV(tc_mqt_wrapper_t api, unsigned int track_no, unsigned int *time_p,
    struct tc_play_crypt *crypt_p);
tc_result_t mfCGetMQTInfo(tc_mqt_wrapper_t api, MQTInf *mqt_inf);
size_t mfCGetRequiredSize(tc_mqt_wrapper_t api, unsigned int track_no);
unsigned int mfCGetNTracks(tc_mqt_wrapper_t api);
u_char *mfCGetAudioBuf(tc_mqt_wrapper_t api, unsigned int track_no);
unsigned int mfCGetAudioSamplingRate(tc_mqt_wrapper_t api, unsigned int track_no);
unsigned int mfCGetAudioDecodeFrameSize(tc_mqt_wrapper_t api, unsigned int track_no);
unsigned int mfCGetAtrac3Bitrate(tc_mqt_wrapper_t api, unsigned int track_no);
u_char *mfCGetFringeBuf(tc_mqt_wrapper_t api, unsigned int track_no);

#endif /* MF_API_H */
