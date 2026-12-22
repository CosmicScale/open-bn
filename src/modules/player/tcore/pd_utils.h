/*
 * Helpers of the check-out to the portable devices: the sound units of a track read for the device and the ATRAC3
 * parameters of a bit rate.
 */
#ifndef PD_UTILS_H
#define PD_UTILS_H

#include <sys/types.h>

#include "tc_types.h"
#include "tc_mqt.h"

/* The ATRAC3 parameters of a track as a device takes them. */
typedef struct {
	/* 0x00 */ unsigned int sampling_rate;
	/* 0x04 */ unsigned int kbps;
	/* 0x08 */ unsigned int su_size;
	/* 0x0C */ unsigned int su_count; /* the sound units of a block */
	/* 0x10 */ unsigned int block_size;
	/* 0x14 */ tc_at3_bitrate_t bitrate;
	/* 0x18 */ tc_bool_t joint_stereo;
} /* size = 0x1C */ pd_at3_param_t;

/* x rounded up to a multiple of n. */
#define ROUND_UP(x, n) (((x) + (n) - 1) / (n) * (n))

tc_result_t get_data_for_co_by_su(tc_bool_t whole_block, u_char *buf, int nsu, unsigned int track_no, u_char **data_p,
    unsigned int *size_p, tc_mqt_wrapper_t api);
void set_in_audio_info(tc_audio_info_t audio_info, pd_at3_param_t *at3_param_p);
void set_in_at3_info(tc_at3_info_t at3_info, pd_at3_param_t *at3_param_p);

#endif /* PD_UTILS_H */
