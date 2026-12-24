/*
 * Steps of the check-out to a Falcon device and of the check-in from it (falcon_utils.c): the device information,
 * the authentication, the writing of a track and its cancellation.
 */
#ifndef FALCON_UTILS_H
#define FALCON_UTILS_H

#include <sys/types.h>

#include "tc_types.h"
#include "pdlcm.h"

/* The device handle a transfer in progress works on. */
struct falcon_progress {
	/* 0x00 */ u_char unk_00[4];
	/* 0x04 */ int fd;
};

/* The format of the track. */
struct falcon_codec {
	/* 0x00 */ u_int sampling_rate;
	/* 0x04 */ int bitrate; /* kbps */
	/* 0x08 */ u_char unk_08[0x10];
	/* 0x18 */ int lp;
};

/* The track on its way to the device. */
struct falcon_track {
	/* 0x00 */ char pd_id[8];
	/* 0x08 */ u_char mgid[16];
	/* 0x18 */ u_int space;
	/* 0x1C */ int fno;
	/* 0x20 */ u_char unk_20[4];
	/* 0x24 */ int file_size;
	/* 0x28 */ int written;
	/* 0x2C */ struct falcon_codec codec;
	/* 0x48 */ u_char iv[8];
	/* 0x50 */ u_char unk_50[0x10];
	/* 0x60 */ int rest_size; /* the bytes of data kept for the next block */
	/* 0x64 */ u_char unk_64[0x4000];
	/* 0x4064 */ DRMDataForLCM drm_data;
	/* 0x14128 */ u_char content_id[20];
	/* 0x1413C */ int sent;
	/* 0x14140 */ int sent_blocks;
	/* 0x14144 */ u_char unk_14144[4];
	/* 0x14148 */ int stopped;
	/* 0x1414C */ int has_title;
	/* 0x14150 */ int has_artist;
	/* 0x14154 */ u_char unk_14154[4];
	/* 0x14158 */ int buffered;
	/* 0x1415C */ int buffered_blocks;
};

/* The context of a check-out to a Falcon device. */
struct falcon_co_context {
	/* 0x00 */ u_char unk_00[0xC];
	/* 0x0C */ struct falcon_progress progress;
	/* 0x14 */ u_char unk_14[0x2C];
	/* 0x40 */ struct falcon_track track;
};

/* The names of the track. */
struct falcon_track_name {
	/* 0x00 */ u_char unk_00[4];
	/* 0x04 */ char *title;
	/* 0x08 */ char *artist;
};

tc_result_t falcon_co_init(struct falcon_co_context *context);
tc_result_t falcon_co_auth(struct falcon_co_context *context);
tc_result_t falcon_co_send_data_prepare(struct falcon_co_context *context, struct falcon_track_name *name);
tc_result_t falcon_co_send_data(struct falcon_co_context *context, u_char *data, int *size_p);
tc_result_t falcon_ci_init(struct falcon_progress *progress, struct falcon_track *track);
tc_result_t falcon_ci_auth(struct falcon_progress *progress, struct falcon_track *track);
tc_result_t falcon_cancel_falcon_progress(struct falcon_progress *progress);

#endif /* FALCON_UTILS_H */
