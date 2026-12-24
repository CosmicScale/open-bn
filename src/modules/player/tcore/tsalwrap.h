/*
 * Types shared by the SAL wrappers (tsalwrap): SAL error codes, usage-rule parameters, usage
 * status records, the wrapper result codes and the DRM session and context, and the functions of
 * the DRM wrappers.
 */
#ifndef TSALWRAP_H
#define TSALWRAP_H

#include <sys/types.h>

enum tc_sal_error_code {
	EKB_TAG_DATA_ERROR = 2,
	EKB_REVOKED_ID = 3,
	EKB_KEY_DATA_ERROR = 4,
	EKB_BUFFER_OVER_FLOW = 5,
	EKB_INVALID_NUM_OF_KEY = 6,
	EKB_NOT_EXISTED_DEVKEY = 7,
	EKB_INVALID_EKB_VERSION = 8,
	EKB_NO_SIGNATURE = 9,
	EKB_NOT_SUPPORTED_SIGN = 10,
	EKB_VERIFY_FAILED = 11,
	EKB_VERSION_ERROR = 12,
	MGRCERT_VERIFY_FAILED = 13,
	INVALID_CONTENT_CERT = 14,
	INVALID_CONTENT_SECINFO = 15,
	INVALID_CONTENT_HEADER = 16,
	SALLCM_SUCCESS = 100,
	VMC_STATUS_BAD_RESPONSE = 101,
	VMC_STATUS_BAD_DRM_RESPONSE = 102,
	SALLCM_NOTFOUND_COSTAT = 103,
	TAMPERED_REQUEST = 104,
	CANNOT_CHECKOUT_BY_UR = 105,
	NETMD_STATUS_BAD_DRM_RESPONSE = 106,
	EKB_CAPABILITY_TABLE_BAD_MAC = 107,
	NETMD_CO_ERR_CID = 111,
	NETMD_CO_ERR_INVALID_KEK = 113,
	NETMD_CO_ERR_INVALID_CHECKOUT_COUNT = 114,
	NETMD_CI_ERR_MAC = 121,
	NETMD_CI_ERR_INVALID_KEK = 122,
	NETMD_CI_ERR_INVALID_CONT = 123,
	NETMD_CI_ERR_CHECKIN = 125,
	MGRMS_ERR_BASE = 130,
	MGRMS_ERR_ICV_CONT_STATUS = 131,
	MGRMS_ERR_INVALID_MGID = 132,
	MGRMS_ERR_INVALID_ICV_ENTRY_MAC = 133,
	MGRMS_ERR_INVALID_ICV = 134,
	MGRMS_ERR_INVALID_KEK_VER_OF_EMPTY_ICV = 135,
	MGRMS_ERR_INVALID_KEK_VERSION = 136,
	MGRMS_ERR_INVALID_KEK = 137,
	MGRMS_CO_ERR_BASE = 140,
	MGRMS_CO_ERR_HIDDEN_AREA_FULL = 142,
	MGRMS_CO_ERR_INVALID_KEK = 143,
	MGRMS_CO_ERR_INVALID_CID = 144,
	MGRMS_CI_ERR_BASE = 150,
	MGRMS_CI_ERR_INVALID_CONT_STATUS = 152,
	MGRMS_CI_ERR_INVALID_MAC = 153,
	MGRMS_CI_ERR_INVALID_CHECK_IN_SOURCE = 154,
	TUSAGE_CREATE_USTAT_ERROR = 202,
	TUSAGE_NO_USAGE_STATUS = 203,
	TUSAGE_NO_CID = 204,
	TUSAGE_NO_MARK = 205,
	TUSAGE_NO_DOMAIN_MAC = 206,
	TUSAGE_ALREADY_EXIST = 207,
	TUSAGE_INVALID_LIC = 208,
	TUSAGE_MISMATCH_CONTENT = 209,
	TUSAGE_MISMATCH_PLCOND = 210,
	TUSAGE_MISMATCH_COCOND = 211,
	TUSAGE_INVALID_DOMAIN_MAC = 212,
	TUSAGE_NO_DOMAIN_SPACE = 213,
	TUSAGE_NO_UPDATE_PARAMS = 214,
	TUSAGE_INCORRECT_TIME = 215,
	TUSAGE_INCORRECT_ICV = 216,
	TUSAGE_INCORRECT_STAT = 217,
	TUSAGE_INVALID_USAGERIGHT = 218,
	TUSAGE_NOT_FOUND_PARAMS = 219,
	TUSAGE_TYPE_MISMATCH_COND_PARAM = 220,
	TUSAGE_MISMATCH_COND = 221,
	TUSAGE_SMD_NO_SERV_ID_DATA = 222,
	TUSAGE_NOT_FOUND_CONTENT_ATOM = 223,
	TUSAGE_INVALID_DOMAIN_ID = 224,
	TUSAGE_URIGHT_PROFILE_UNSUPPORTED = 225,
	TUSAGE_MISMATCH_SP_ID = 226,
	TUSAGE_DNK_VERSION_ERROR = 227,
	TUSAGE_DNK_VERSION_INVALID = 228,
	TUSAGE_DNK_KEY_CAPABILITY_ERROR = 229,
	L3_REG_INVALID_OBJECT_ID = 250,
	L3_REG_FAILED_VERIFY_SIG = 251,
	L3_REG_INVALID_TIME_MAC = 252,
	L3_REG_INVALID_DNK_MAC = 253,
	RIP_WM_TRIGGER_SET = 300,
	RIP_WM_NO_MORE_COPY = 301,
	RIP_WM_ONE_COPY_ALLOWED = 302,
	REND_DECODE_REQUIRED = 400,
	REND_NOT_FRINGE_DATA = 401,
	REND_DECRYPT_ERROR = 402,
};

struct _rule_param_t {
	/* 0x00 */ u_int id;
	/* 0x04 */ u_char saltype;
	/* 0x05 */ char filler[3];
	/* 0x08 */ u_int size;
	/* 0x0C */ union {
		/* 0x00 */ char p_str[4];
		/* 0x00 */ u_int value;
	} /* size = 0x4 */ data;
} /* size = 0x10 */;

typedef struct _rule_param_t rule_param_t;

/* The size of a rule parameter before its data. */
#define RULE_PARAM_HEADER_SIZE ((size_t) & ((rule_param_t *)0)->data)

enum status_type {
	ALIVE = 0,
	MOVED_OUT = 1,
	EXPIRE = 2,
	TAMPERED = 3,
};

enum content_type {
	RIPPING = 0,
	T_NATIVE = 1,
	IMPORTED_FROM = 2,
	MOVED_IN = 3,
};

typedef struct {
	/* 0x00 */ char contentid[8];
	/* 0x08 */ int mtype;
	/* 0x0C */ int ctype;
	/* 0x10 */ int numofid;
	/* 0x14 */ int size;
	/* 0x18 */ char data[0];
} /* size = 0x18 */ native_mark_t;

typedef struct {
	/* 0x00 */ int size;
	/* 0x04 */ int condition;
	/* 0x08 */ char uniqueid[12];
	/* 0x14 */ int numofmark;
	/* 0x18 */ int numofid;
	/* 0x1C */ int mk_offset;
	/* 0x20 */ char data[0];
} /* size = 0x20 */ usage_status_t;

typedef struct {
	/* 0x00 */ int numofustat;
	/* 0x04 */ int size;
	/* 0x08 */ usage_status_t data[0];
} /* size = 0x8 */ status_output_t;

enum tsalwrap_ret_code_kind {
	TC_ERR_SAL_MALFORMED_INPUT = -300,
	TC_ERR_SAL_NOMEM = -299,
	TC_ERR_SAL_NOPROC = -298,
	TC_ERR_SAL_UNSUPPORTED = -297,
	TC_ERR_SAL_MODFORMAT = -296,
	TC_ERR_SAL_STRING = -295,
	TC_ERR_SAL_VECTOR = -294,
	TC_ERR_SAL_TYPE = -293,
	TC_ERR_SAL_DATASTACK = -292,
	TC_ERR_SAL_RSTACK = -291,
	TC_ERR_SAL_STACK = -290,
	TC_ERR_SAL_VERSION = -289,
	TC_ERR_SAL_NOAPP = -288,
	TC_ERR_SAL_CERT = -287,
	TC_ERR_SAL_EXTRINSICS = -286,
	TC_ERR_SAL_DETECT_DEBUGGER = -285,
	TC_ERR_AT3_ENC_INIT_INVALID_PARAM = -284,
	TC_ERR_AT3_ENC_INIT_ENCODING = -283,
	TC_ERR_AT3_DEC_INIT_INVALID_PARAM = -282,
	TC_ERR_AT3_DEC_INIT_DECODING = -281,
	TC_ERR_AT3_ENCODE = -280,
	TC_ERR_AT3_DECODE = -279,
	TC_ERR_AT3_MALLOC_FAILED = -278,
	TC_ERR_AT3_NO_MORE_HANDLE = -277,
	TC_ERR_AT3_INVALID_HANDLE = -276,
	TC_ERR_AT3_INVALID_DEFAULT_HANDLE = -275,
	TC_ERR_SAL = -200,
	TC_ERR_SAL_INVALID_RETURN = -199,
	TC_ERR_SAL_INVALID_DNKOCM = -198,
	TC_ERR_PARAM_FLAG = -100,
	TC_ERR_UNSUPPORTED = -99,
	TC_NG = -1,
	TC_SUCCESS = 1,
};

typedef enum tsalwrap_ret_code_kind tsalwrap_ret_code_t;

#include "drm_file_table.h"

struct drm_session {
	/* 0x00 */ u_char sp_id[4];
	/* 0x04 */ u_char domain_id[8];
	/* 0x0C */ u_char pd_id[16];
	/* 0x1C */ u_char seed_domain[8];
	/* 0x24 */ u_char seed_sp[8];
	/* 0x2C */ u_char enc_data[65536];
	/* 0x1002C */ u_int enc_size;
} /* size = 0x10030 */;

typedef struct drm_session drm_session_t;

struct drm_context {
	/* 0x00 */ u_char sp_id[4];
	/* 0x04 */ tsalwrap_ret_code_t (*get_encck)(int domain_id, drm_file_table_t *ftable, drm_session_t *session);
	/* 0x08 */ tsalwrap_ret_code_t (*complete)(int domain_id, drm_file_table_t *ftable, drm_session_t *session);
	/* 0x0C */ tsalwrap_ret_code_t (*get_ustat)(u_char *uid, u_char *buf, int *size_p, drm_file_table_t *ftable);
	/* 0x10 */ tsalwrap_ret_code_t (*cleanup_ustat)(drm_file_table_t *ftable);
	/* 0x14 */ tsalwrap_ret_code_t (
	    *icv_verify_test)(u_char *contentid, u_char *data, int size, drm_file_table_t *ftable);
	/* 0x18 */ tsalwrap_ret_code_t (*first_init)(drm_file_table_t *ftable);
} /* size = 0x1C */;

typedef struct drm_context drm_context_t;

/* tsalwrap_common.c */
extern int salerrno;    /* the status of the last SAL program that failed */
extern int dnk_procnum; /* the SAL procedure of the loaded DNK, 0 if none */
extern u_char *err4cc_data; /* if set, receives the error code of the first TUSAGE_MISMATCH_COND */
extern int err4cc_size;

void tsal_message(char *fmt, ...);
tsalwrap_ret_code_t tsal_init(u_char *ocm, size_t ocm_size);
tsalwrap_ret_code_t tsal_fin(void);

/* renderer.c */
tsalwrap_ret_code_t rend_init(u_char *ocm, size_t ocm_size);
tsalwrap_ret_code_t rend_fin(void);
tsalwrap_ret_code_t rend_mqt2pcm_init(int at3_bitrate, int at3_mode, void **decoder_p);
tsalwrap_ret_code_t rend_mqt2mp4_conv_blk(u_char *data, int size, drm_session_t *session);
tsalwrap_ret_code_t rend_mqt2pcm_fin(void *decoder);

/* ripper.c */
tsalwrap_ret_code_t rip_init(u_char *ocm, size_t ocm_size);
tsalwrap_ret_code_t rip_fin(void);
tsalwrap_ret_code_t rip_pcm2mqt_init(int track_size, int quality, int *encoder_id_p, int *wm_id_p);
tsalwrap_ret_code_t rip_pcm2mqt_fin(int wm_id, int encoder_id);
tsalwrap_ret_code_t rip_wm_reinit(int track_size, int quality, int *wm_id_p);

/* drm_icv.c */
extern u_char *ocm_icv_ptr; /* the OCM of the ICV program */
extern size_t ocm_icv_size;

tsalwrap_ret_code_t drm_icv_init(u_char *ocm, size_t ocm_size);
tsalwrap_ret_code_t drm_icv_fin(void);
tsalwrap_ret_code_t drm_icv_make(u_char *data, int data_size, int type, u_char *icv, int *icv_size);
tsalwrap_ret_code_t drm_icv_verify(u_char *data, int data_size, int type, u_char *icv, int *icv_size);

/* drm.c */
extern u_char *ocm_drm_ptr; /* the OCM of the DRM programs */
extern size_t ocm_drm_size;

tsalwrap_ret_code_t drm_fin(drm_context_t *drm_context);
tsalwrap_ret_code_t drm_get_encck_for_renderer(drm_file_table_t *ftable, drm_session_t *session);
tsalwrap_ret_code_t drm_get_encck_for_lcm(int type, drm_file_table_t *ftable, drm_session_t *session);
tsalwrap_ret_code_t drm_complete_common(drm_file_table_t *ftable, drm_session_t *session, int func);
tsalwrap_ret_code_t drm_complete_for_lcm(int type, drm_file_table_t *ftable, drm_session_t *session);
tsalwrap_ret_code_t drm_get_ustat_by_uid(u_char *buf, int *size_p, drm_file_table_t *ftable);
tsalwrap_ret_code_t drm_cleanup_ustat(drm_file_table_t *ftable);
tsalwrap_ret_code_t drm_icv_verify_test(u_char *contentid, u_char *data, int size, drm_file_table_t *ftable);
tsalwrap_ret_code_t drm_base_init(u_char *ocm, size_t ocm_size);
tsalwrap_ret_code_t drm_base_fin(void);
tsalwrap_ret_code_t drm_init(u_char *sp_id, drm_context_t *drm_context);
tsalwrap_ret_code_t drm_complete_for_renderer(drm_file_table_t *ftable, drm_session_t *session);
tsalwrap_ret_code_t drm_get_ustat(u_char *uid, u_char *buf, int *size_p, drm_file_table_t *ftable);

/* drm_ripping.c */
tsalwrap_ret_code_t drm_rip_init(drm_context_t *drm_context);
tsalwrap_ret_code_t drm_rip_fin(drm_context_t *drm_context);

/* drm_labelgate.c */
tsalwrap_ret_code_t drm_labelgate_init(drm_context_t *drm_context);
tsalwrap_ret_code_t drm_labelgate_fin(drm_context_t *drm_context);

/* drm_dnk.c */
tsalwrap_ret_code_t drm_dnk_check(drm_file_table_t *ftable);

#endif /* TSALWRAP_H */
