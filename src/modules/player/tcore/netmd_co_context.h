/*
 * The check-out context of a Net MD recorder (netmd_co_context.c).
 */
#ifndef NETMD_CO_CONTEXT_H
#define NETMD_CO_CONTEXT_H

#include <sys/types.h>

#include "tc_types.h"
#include "tc_mqt.h"
#include "tc_icvman.h"
#include "tc_pd.h"
#include "pdlcm.h"
#include "pd_utils.h"

/* The state of a check-out to a Net MD recorder. */
typedef struct {
	/* 0x000 */ u_char unk_00[8];
	/* 0x008 */ u_char cont[16]; /* the content the LCM completes the check-out with */
	/* 0x018 */ long remain; /* the bytes left on the recorder, then the bytes of the track left to convert */
	/* 0x01C */ int unk_1C;
	/* 0x020 */ int track_size;
	/* 0x024 */ int block_count; /* the blocks of ATRAC3 data of the track */
	/* 0x028 */ int unk_28;
	/* 0x02C */ int converted; /* the bytes of the track converted so far */
	/* 0x030 */ pd_at3_param_t at3_param;
	/* 0x04C */ u_char mqt_icv[8];
	/* 0x054 */ u_char msa_icv[8];
	/* 0x05C */ u_char unk_5C[8];
	/* 0x064 */ int fd; /* the usbpd device */
	/* 0x068 */ u_char cid[20]; /* the content identifier generated for the device */
	/* 0x07C */ u_char record_response[32]; /* the answer of the recorder to the recorded track */
	/* 0x09C */ u_char session[0x80];       /* the session of the LCM with the recorder */
	/* 0x11C */ int session_size;
	/* 0x120 */ int unk_120; /* set to 1 by the initialization: the track is sent only when set */
	/* 0x124 */ int mqt_fd;
	/* 0x128 */ int format; /* the recording format of the bit rate of the track */
	/* 0x12C */ int track;  /* the number of the track on the disc */
	/* 0x130 */ u_int hash_id[2]; /* the hash the LCM computes for the recorder */
	/* 0x138 */ DRMDataForLCM drm_data;
	/* 0x101FC */ u_char unk_101FC[0x6E04];
} /* size = 0x17000 */ netmd_co_data_t;

/* The name of the track on the recorder, as the caller passes it. */
typedef struct {
	/* 0x00 */ char *half_title; /* in single-byte characters */
	/* 0x04 */ char *title;      /* in double-byte characters */
	/* 0x08 */ u_int unk_08[4];
} /* size = 0x18 */ netmd_track_name_t;

/* The check-out context of a Net MD recorder. */
typedef struct {
	/* 0x00 */ struct tc_checkout_context common;
	/* 0x18 */ netmd_track_name_t track_name;
	/* 0x30 */ tc_icv_handle_t colist_handle;
	/* 0x34 */ int state; /* 1 once a block is sent, 0 when a step of the check-out fails */
	/* 0x38 */ u_char unk_38[8];
	/* 0x40 */ netmd_co_data_t data;
} /* size = 0x17040 */ netmd_checkout_context_t;

/* The check-out information returned to the caller. */
typedef struct {
	/* 0x00 */ tc_pd_type_t pd_type;
	/* 0x04 */ u_char mgid[16];
	/* 0x14 */ u_char cid[20];
	/* 0x28 */ u_int hash_id[2]; /* the hash of the check-out, which the check-in gives back to the recorder */
	/* 0x30 */ int fno;
} /* size = 0x34 */ netmd_checkout_info_t;

tc_result_t netmd_checkout_init_context(tc_mqt_context_t mqt_context, unsigned int track_no, char *ur_path,
    tc_pd_t *pd_p, void *track_name_p, tc_checkout_context_t *checkout_context_p, unsigned int *total_p);
tc_result_t netmd_checkout_fin_context(tc_checkout_context_t checkout_context, void *checkout_info_p, void *id_p);

#endif /* NETMD_CO_CONTEXT_H */
