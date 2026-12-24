/*
 * Check-in of tracks from a Memory Card (VMC) or a Falcon device (vmc_ci.c).
 */
#ifndef VMC_CI_H
#define VMC_CI_H

#include "tc_types.h"
#include "tc_mqt.h"
#include "tc_cid.h"
#include "tc_pd.h"
#include "pdlcm.h"
#include "falcon_utils.h"
#include "vmc_utils.h"

/*
 * The usage rule of a track: the check-in compares its service with the content of the track and, on a memory
 * stick, its device and file with those of the check-out list (mswm_ci.c).
 */
typedef struct {
	/* 0x00 */ u_char unk_00[4];
	/* 0x04 */ u_char pd_id[16];      /* the MagicGate identifier of the device the track was checked out to */
	/* 0x14 */ u_char
	    content_id[0xC]; /* the content identifier of the check-out list: 20 bytes, up to service_id */
	/* 0x20 */ tc_cid_t service_id;
	/* 0x28 */ u_int hash_id[2]; /* the hash a Net MD recorder answers to the check-in of the track */
	/* 0x30 */ int fno; /* the number of the file of the track on the memory stick */
} vmc_ci_ur_t;

/* A track to check in, as the caller passes it in the array tracks of vmc_ci. */
typedef struct {
	/* 0x00 */ tc_mqt_context_t mqt_context;
	/* 0x04 */ unsigned int track_no;
	/* 0x08 */ char *ur_path;
	/* 0x0C */ vmc_ci_ur_t *ur;
	/* 0x10 */ unsigned int netmd_track_no; /* the number of the track on a Net MD recorder */
	/* 0x14 */ tc_result_t result; /* the result of the check-in of this track */
} /* size = 0x18 */ vmc_ci_track_t;

tc_result_t vmc_ci(tc_pd_t *pd_p, int ntracks, void *tracks);

#endif /* VMC_CI_H */
