/*
 * Check-out of a track to a Memory Card (VMC) or a Falcon device: the check-out context and the
 * sending of the track in blocks (vmc_co.c).
 */
#ifndef VMC_CO_H
#define VMC_CO_H

#include <sys/types.h>

#include "tc_types.h"
#include "tc_mqt.h"
#include "tc_icvman.h"
#include "pdlcm.h"
#include "tc_pd.h"
#include "pd_utils.h"
#include "vmc_utils.h"
#include "falcon_utils.h"

/* The largest block sent to the device at a time. */
#define VMC_CO_BLOCK_MAX 0x4000

/* The progress of a check-out: what is sent and what is kept for the next block. */
typedef struct {
	/* 0x00 */ char pd_id[8]; /* how the LCM names the device */
	/* 0x08 */ u_char mgid[16]; /* the MagicGate identifier of the device */
	/* 0x18 */ unsigned int space;  /* the bytes left on the device */
	/* 0x1C */ int fno;             /* the number of the file the track goes to */
	/* 0x20 */ int data_end;        /* where the audio data ends: the size of the track */
	/* 0x24 */ int total_size;      /* the bytes the device receives */
	/* 0x28 */ int sent_size;       /* the bytes sent so far */
	/* 0x2C */ pd_at3_param_t at3_param;
	/* 0x48 */ u_char iv[8]; /* the chaining value of the encryption of the next block */
	/* 0x50 */ u_char padding[8]; /* what fills the last block up to the size of the file */
	/* 0x58 */ u_char unk_58[8];
	/* 0x60 */ unsigned int rest_size; /* the bytes of rest[] not sent yet */
	/* 0x64 */ u_char rest[VMC_CO_BLOCK_MAX];
	/* 0x4064 */ DRMDataForLCM drm_data;
	/* 0x14128 */ u_int cid[5]; /* the content identifier generated for the device */
	/* 0x1413C */ unsigned int header_size; /* reported once with the next block */
	/* 0x14140 */ int header_offset;
	/* 0x14144 */ int state; /* VMC_CO_STATE_* */
	/* 0x14148 */ tc_bool_t name_set[6]; /* which names of vmc_track_name_t were written to the device */
} vmc_co_data_t;

/* vmc_co_data_t.state */
#define VMC_CO_STATE_INIT 0
#define VMC_CO_STATE_COMPLETE 1
#define VMC_CO_STATE_SEND 2

/* The names of the track on the device, as the caller passes them; NULL for a name it does not have. */
typedef struct vmc_track_name {
	/* 0x00 */ char *half_title;
	/* 0x04 */ char *title; /* written when there is no half_title */
	/* 0x08 */ char *artist;
	/* 0x0C */ char *album;
	/* 0x10 */ char *genre;
	/* 0x14 */ char *comment;
} /* size = 0x18 */ vmc_track_name_t;

typedef struct vmc_checkout_context {
	/* 0x00 */ tc_mqt_context_t mqt_context;
	/* 0x04 */ unsigned int track_no;
	/* 0x08 */ int unk_08;
	/* 0x0C */ tc_pd_t pd;
	/* 0x18 */ vmc_track_name_t track_name;
	/* 0x30 */ tc_icv_handle_t colist_handle;
	/* 0x34 */ tc_bool_t valid; /* cleared when a step of the check-out fails */
	/* 0x38 */ u_char unk_38[8];
	/* 0x40 */ vmc_co_data_t data;
	/* 0x141A0 */ u_char unk_141A0[0x2EA0];
} /* size = 0x17040 */ vmc_checkout_context_t;

tc_result_t vmc_checkout_progress(tc_checkout_context_t checkout_context, unsigned int *progress_p);
tc_result_t vmc_store_buffer_for_alignment(vmc_co_data_t *data, tc_mqt_wrapper_t api, unsigned int track_no,
    u_char *buf, int *size_p);

#endif /* VMC_CO_H */
