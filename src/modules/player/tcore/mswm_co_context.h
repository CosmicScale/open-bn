/*
 * The check-out context of a Memory Stick Walkman (MSWM): the MagicGate memory stick in the reader, its playback
 * list and the DRM data of the track (mswm_co_context.c).
 */
#ifndef MSWM_CO_CONTEXT_H
#define MSWM_CO_CONTEXT_H

#include <sys/types.h>

#include "tc_types.h"
#include "tc_mqt.h"
#include "tc_icvman.h"
#include "tc_pd.h"
#include "tc_mgekb_file.h"
#include "tc_ms_file_io.h"
#include "pdlcm.h"
#include "pd_utils.h"
#include "mgpdcmd.h"
#include "mgrms.h"
#include "pblist.h"

/* The memory stick a check-out writes to. */
typedef struct {
	/* 0x0000 */ int unk_00;
	/* 0x0004 */ int unit;
	/* 0x0008 */ u_char unk_08[0x38];
	/* 0x0040 */ MGRMS mgrms;
	/* 0x2980 */ Pblist pblist;
	/* 0x69CC */ u_char unk_69CC[0x34];
	/* 0x6A00 */ mswm_trkinf_t trkinf;
	/* 0x6A50 */ int nsu;      /* the sound units of the track */
	/* 0x6A54 */ int su_count; /* the sound units of a block */
	/* 0x6A58 */ tc_ms_file_t *file; /* the MSA file the track is written to */
	/* 0x6A5C */ u_char unk_6A5C[0x24];
	/* 0x6A80 */ char path[64]; /* the path of the MSA file */
	/* 0x6AC0 */ u_char unk_6AC0[0x3C0];
	/* 0x6E80 */ u_char key[8]; /* the key of the content, from lcm_mgr_checkout2 to lcm_mgr_checkout3 */
} /* size = 0x6E88 */ mswm_ms_t;

/* The state of a check-out to a Memory Stick Walkman. */
typedef struct {
	/* 0x0000 */ u_char mgid[16]; /* the MagicGate identifier of the stick */
	/* 0x0010 */ u_int cid[5];    /* the content identifier generated for the device */
	/* 0x0024 */ int mqt_fd;
	/* 0x0028 */ int track_size;
	/* 0x002C */ int block_count; /* the blocks of ATRAC3 data of the track */
	/* 0x0030 */ int unk_30;
	/* 0x0034 */ unsigned int converted; /* the bytes of the track converted so far */
	/* 0x0038 */ pd_at3_param_t at3_param;
	/* 0x0054 */ int unk_54;
	/* 0x0058 */ unsigned int remain; /* the bytes left on the stick, then the bytes of the track left to convert */
	/* 0x005C */ int fno; /* the number of the file of the track */
	/* 0x0060 */ u_char unk_60[0x20];
	/* 0x0080 */ mswm_ms_t ms;
	/* 0x6F08 */ DRMDataForLCM drm_data;
	/* 0x16FCC */ u_char unk_16FCC[0x34];
} /* size = 0x17000 */ mswm_co_data_t;

/* The name of the track on the device, as the caller passes it. */
typedef struct {
	/* 0x00 */ char *half_title; /* written to the MSA header, at most 255 bytes */
	/* 0x04 */ char *title; /* written to the MSA header, at most 510 bytes */
	/* 0x08 */ u_int unk_08[4];
} /* size = 0x18 */ mswm_track_name_t;

/* The check-out context of a Memory Stick Walkman. */
typedef struct {
	/* 0x00 */ struct tc_checkout_context common;
	/* 0x18 */ mswm_track_name_t track_name;
	/* 0x30 */ tc_icv_handle_t colist_handle;
	/* 0x34 */ tc_bool_t valid; /* set by each block written, cleared when a step of the check-out fails */
	/* 0x38 */ u_char unk_38[8];
	/* 0x40 */ mswm_co_data_t data;
} /* size = 0x17040 */ mswm_checkout_context_t;

/* What mswm_checkout_get_checkout_info returns about a check-out. */
typedef struct {
	/* 0x00 */ tc_pd_type_t pd_type;
	/* 0x04 */ u_int mgid[4];
	/* 0x14 */ u_int cid[5];
	/* 0x28 */ u_char unk_28[8];
	/* 0x30 */ int fno; /* the number of the file of the track on the memory stick */
} /* size = 0x34 */ mswm_checkout_info_t;

tc_result_t mswm_init(mswm_co_data_t *data, tc_pd_t *pd_p);
tc_result_t mswm_checkout_init_context(tc_mqt_context_t mqt_context, unsigned int track_no, char *ur_path,
    tc_pd_t *pd_p, void *track_name_p, tc_checkout_context_t *checkout_context_p, unsigned int *total_p);
tc_result_t mswm_checkout_get_checkout_info(tc_checkout_context_t checkout_context, void *checkout_info_p);
tc_result_t mswm_checkout_fin_context(tc_checkout_context_t checkout_context, void *checkout_info_p, void *id_p);

#endif /* MSWM_CO_CONTEXT_H */
