/*
 * The MagicGate memory stick in the reader (mgrms.c): its identifiers, the ICV that guards the contents of the stick,
 * the KEK the stick shares with the core and the EKB files kept on it.
 */
#ifndef MGRMS_H
#define MGRMS_H

#include <sys/types.h>

#include "tc_types.h"
#include "tc_mgekb_file.h"
#include "tsalwrap.h"
#include "pdlcm.h"
#include "mgpdcmd.h"

/* The MagicGate memory stick in the reader. */
typedef struct {
	/* 0x0000 */ mgpdcmd_t cmd;
	/* 0x10A4 */ u_char unk_10A4[0x20];
	/* 0x10C4 */ tc_bool_t writable; /* the stick is not write protected */
	/* 0x10C8 */ u_char mgid[16];    /* the MagicGate identifier of the stick */
	/* 0x10D8 */ u_char leaf_id[8];  /* the leaf of the stick in the EKB tree */
	/* 0x10E0 */ u_char unk_10E0[0x14];
	/* 0x10F4 */ u_int kek_version; /* the version of the EKB whose KEK the stick holds, 0 for none */
	/* 0x10F8 */ u_int icv_version; /* the version of the EKB the ICV of the stick was made with, 0 for none */
	/* 0x10FC */ u_int ekb_version; /* the version of the EKB of the track being written */
	/* 0x1100 */ u_char icv[0x1400];
	/* 0x2500 */ u_char session_data[0x400]; /* of a check-out, from lcm_mgr_checkout1() */
	/* 0x2900 */ int icv_size; /* the bytes of icv */
	/* 0x2904 */ int session_size; /* the bytes of session_data */
	/* 0x2908 */ int unk_2908;
	/* 0x290C */ int unit;
	/* 0x2910 */ tc_mgms_ekb_t ekb;
	/* 0x2918 */ u_char unk_2918[0x28];
} /* size = 0x2940 */ MGRMS;

/* The track information of an MSA file, written at MSWM_MSA_TRKINF_OFFSET when the check-out ends. */
typedef struct {
	/* 0x00 */ u_char unk_00[4];
	/* 0x04 */ u_char ekb_version[4]; /* the EKB of the content key, big-endian */
	/* 0x08 */ u_char ck_kstm[8]; /* the content key encrypted with the storage key of the stick */
	/* 0x10 */ u_char ck_kek[8];  /* the content key encrypted with the KEK of the EKB */
	/* 0x18 */ u_char unk_18[8];
	/* 0x20 */ u_char unk_20[0xD];
	/* 0x2D */ u_char unk_2D; /* the content key is migrated only when bits 0-5 are clear */
	/* 0x2E */ u_char fno[2]; /* the number of the file of the track, big-endian */
	/* 0x30 */ u_char cid[0x20]; /* the content ID of the track, in the first 20 bytes */
} /* size = 0x50 */ mswm_trkinf_t;

u_char *MGRMS_GetMemoryStickMGID(MGRMS *mgrms);
tc_result_t MGRMS_Init(MGRMS *mgrms);
tc_result_t MGRMS_DeleteFiles(MGRMS *mgrms, int *fnos, int count);
tc_bool_t MGRMS_Format(MGRMS *mgrms);
tc_result_t MGRMS_GarbageCollection(MGRMS *mgrms, u_short *fnos);
tc_result_t MGRMS_CheckICV(MGRMS *mgrms);
tc_bool_t MGRMS_InitializeDevice(MGRMS *mgrms);
tc_result_t MGRMS_CheckICV_Ver_Zero(MGRMS *mgrms);
tc_result_t MGRMS_CheckICV_Ver_Unknown(MGRMS *mgrms);
tc_result_t MGRMS_CheckICV_Ver_Known(MGRMS *mgrms);
tc_result_t MGRMS_AttemptCheckICV(MGRMS *mgrms, u_char *icv, int size);
tc_result_t MGRMS_CompleteCheckICV(MGRMS *mgrms, u_char *icv, int size);
tc_result_t MGRMS_CheckFormatICV(MGRMS *mgrms, u_char *icv, int size, u_int ekb_version);
tc_result_t MGRMS_FormatICVEntry0(MGRMS *mgrms);
tc_result_t MGRMS_UpdateICV(MGRMS *mgrms);
tc_result_t MGRMS_MigrateContentKey(MGRMS *mgrms, mswm_trkinf_t *trkinf);
tc_result_t MGRMS_ShareKEK(MGRMS *mgrms, u_int ekb_version);
void MGRMS_StoreEKBVersion(MGRMS *mgrms, mswm_trkinf_t *trkinf);
tc_result_t MGRMS_IncrementEKBVersion(MGRMS *mgrms);
tc_result_t MGRMS_ReleaseEKB(MGRMS *mgrms, u_int ekb_version);

#endif /* MGRMS_H */
