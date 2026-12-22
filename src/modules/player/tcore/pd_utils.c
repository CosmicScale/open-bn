/*
 * Helpers of the check-out to the portable devices: the sound units of a track read for the device and the ATRAC3
 * parameters of a bit rate.
 */
#include <sys/types.h>

#include "tc_types.h"
#include "tc_mqt.h"
#include "mf_api.h"
#include "pd_utils.h"

/* The ATRAC3 parameters of a bit rate, given by its value in bit/s or by its tc_at3_bitrate_t. */
typedef struct {
	unsigned int bitrate;
	unsigned int kbps;
	unsigned int su_count;
	unsigned int su_size;
	tc_bool_t joint_stereo;
} pd_at3_rate_t;

/*
 * Reads the sound units of the track track_no as mfCPDGetEncAudioDataBySU() does, and sets *data_p to the buffer
 * they are in and *size_p to their size.
 */
tc_result_t get_data_for_co_by_su(tc_bool_t whole_block, u_char *buf, int nsu, unsigned int track_no, u_char **data_p,
    unsigned int *size_p, tc_mqt_wrapper_t api)
{
	tc_result_t result;
	unsigned int size;

	if ((result = mfCPDGetEncAudioDataBySU(api, whole_block, buf, nsu, track_no, &size)) != TC_OK) {
		return result;
	}
	*data_p = mfCGetAudioBuf(api, track_no);
	*size_p = size;
	return TC_OK;
}

/* Sets *at3_param_p to the parameters of the bit rate of audio_info, in bit/s. */
void set_in_audio_info(tc_audio_info_t audio_info, pd_at3_param_t *at3_param_p)
{
	const pd_at3_rate_t rates[8] = {
		{ 33000, 33, 169, 96, TC_TRUE },
		{ 47000, 47, 119, 136, TC_TRUE },
		{ 66000, 66, 84, 192, TC_TRUE },
		{ 84000, 94, 59, 272, TC_TRUE },
		{ 105000, 105, 53, 304, TC_FALSE },
		{ 132000, 132, 42, 384, TC_FALSE },
		{ 146000, 146, 38, 424, TC_FALSE },
		{ 176000, 176, 31, 512, TC_FALSE },
	};
	int i;

	at3_param_p->sampling_rate = audio_info.sampling_rate;
	for (i = 0; i < 8; i++) {
		if (audio_info.bitrate == rates[i].bitrate) {
			at3_param_p->kbps = rates[i].kbps;
			at3_param_p->su_count = rates[i].su_count;
			at3_param_p->su_size = rates[i].su_size;
			at3_param_p->block_size = rates[i].su_count * rates[i].su_size;
			at3_param_p->bitrate = i;
			at3_param_p->joint_stereo = rates[i].joint_stereo;
			break;
		}
	}
}

/* Sets *at3_param_p to the parameters of the bit rate of at3_info. */
void set_in_at3_info(tc_at3_info_t at3_info, pd_at3_param_t *at3_param_p)
{
	const pd_at3_rate_t rates[8] = {
		{ TC_AT3_BITRATE_33K, 33, 169, 96, TC_TRUE },
		{ TC_AT3_BITRATE_47K, 47, 119, 136, TC_TRUE },
		{ TC_AT3_BITRATE_66K, 66, 84, 192, TC_TRUE },
		{ TC_AT3_BITRATE_94K, 94, 59, 272, TC_TRUE },
		{ TC_AT3_BITRATE_105K, 105, 53, 304, TC_FALSE },
		{ TC_AT3_BITRATE_132K, 132, 42, 384, TC_FALSE },
		{ TC_AT3_BITRATE_146K, 146, 38, 424, TC_FALSE },
		{ TC_AT3_BITRATE_176K, 176, 31, 512, TC_FALSE },
	};
	int i;

	at3_param_p->sampling_rate = at3_info.sampling_rate;
	for (i = 0; i < 8; i++) {
		if (at3_info.bitrate == rates[i].bitrate) {
			at3_param_p->kbps = rates[i].kbps;
			at3_param_p->su_count = rates[i].su_count;
			at3_param_p->su_size = rates[i].su_size;
			at3_param_p->block_size = rates[i].su_count * rates[i].su_size;
			at3_param_p->bitrate = i;
			at3_param_p->joint_stereo = rates[i].joint_stereo;
			break;
		}
	}
}
