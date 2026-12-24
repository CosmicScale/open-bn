/*
 * The DRM file table: the security files of a service provider (usage right, usage status, ICV, DNK, certificates,
 * EKB) as the DRM SAL takes them.
 */
#ifndef DRM_FILE_TABLE_H
#define DRM_FILE_TABLE_H

#include <sys/types.h>

struct _drm_file_table {
	/* 0x00 */ u_char sp_id[4];
	/* 0x04 */ int32_t flag;
	/* 0x08 */ u_char *uright_p;
	/* 0x0C */ int uright_size;
	/* 0x10 */ u_char *mqt_sec_info_p;
	/* 0x14 */ int mqt_sec_info_size;
	/* 0x18 */ u_char *ustat_p;
	/* 0x1C */ int ustat_size;
	/* 0x20 */ u_char *smd_p;
	/* 0x24 */ int smd_size;
	/* 0x28 */ u_char *icv_p;
	/* 0x2C */ int icv_size;
	/* 0x30 */ u_char *seed_icv_p;
	/* 0x34 */ int seed_icv_size;
	/* 0x38 */ u_char *seed_new_icv_p;
	/* 0x3C */ int seed_new_icv_size;
	/* 0x40 */ u_char *dnk_p;
	/* 0x44 */ int dnk_size;
	/* 0x48 */ u_char *cert_ecdsa_p;
	/* 0x4C */ int cert_ecdsa_size;
	/* 0x50 */ u_char *cert_sp_ecdsa_p;
	/* 0x54 */ int cert_sp_ecdsa_size;
	/* 0x58 */ u_char *ekb_p;
	/* 0x5C */ int ekb_size;
} /* size = 0x60 */;

typedef struct _drm_file_table drm_file_table_t;

/* The bits of drm_file_table_t.flag: which files of the table are loaded. */
#define DRM_FTABLE_URIGHT 0x1
#define DRM_FTABLE_MQT_SEC_INFO 0x2
#define DRM_FTABLE_USTAT 0x4
#define DRM_FTABLE_SMD 0x8
#define DRM_FTABLE_ICV 0x10
#define DRM_FTABLE_SEED_ICV 0x20
#define DRM_FTABLE_SEED_NEW_ICV 0x40
#define DRM_FTABLE_DNK 0x80
#define DRM_FTABLE_CERT_ECDSA 0x200
#define DRM_FTABLE_CERT_SP_ECDSA 0x800
#define DRM_FTABLE_EKB 0x1000

#endif /* DRM_FILE_TABLE_H */
