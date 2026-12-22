/*
 * The data the LCM programs of pdlcm.c work on: the content being checked out or in, the VMC
 * check-out and check-in contents and the information of a portable device.
 */
#ifndef PDLCM_TYPES_H
#define PDLCM_TYPES_H

#include "tsalwrap.h"

/* What the LCM programs of pdlcm.c work on: the content being checked out or in and its DRM session. */
typedef struct {
	/* 0x00 */ int ur_size;
	/* 0x04 */ int sinfo_size;
	/* 0x08 */ int enccont_size;
	/* 0x0C */ u_char *ur_data;
	/* 0x10 */ u_char *sinfo;
	/* 0x14 */ u_char *enccont;
	/* 0x18 */ drm_context_t drm_context;
	/* 0x34 */ drm_file_table_t ftable;
	/* 0x94 */ drm_session_t drm_session;
} /* size = 0x100C4 */ DRMDataForLCM;

struct lcm_vmc_co_cont {
	/* 0x00 */ u_char cont[24];
	/* 0x18 */ u_char random[16];
	/* 0x28 */ u_char response[8];
	/* 0x30 */ u_char seed[16];
	/* 0x40 */ u_char cid_ckey[32];
	/* 0x60 */ char *pd_id_p;
	/* 0x64 */ u_char generation;
} /* size = 0x68 */;

typedef struct lcm_vmc_co_cont lcm_vmc_co_cont_t;

struct lcm_vmc_ci_cont {
	/* 0x00 */ u_char cont[24];
	/* 0x18 */ u_char random[16];
	/* 0x28 */ u_char response[8];
	/* 0x30 */ char *pd_id_p;
	/* 0x34 */ u_char *content_id_p;
	/* 0x38 */ u_char *vmc_id_p;
	/* 0x3C */ u_char generation;
} /* size = 0x40 */;

typedef struct lcm_vmc_ci_cont lcm_vmc_ci_cont_t;

struct PdInfo_t {
	/* 0x00 */ u_char mgid[16];
	/* 0x10 */ u_int fno;
	/* 0x14 */ u_char mac[8];
} /* size = 0x1C */;

typedef struct PdInfo_t PdInfo;

#endif /* PDLCM_TYPES_H */
