/*
 * The EKB of the QT library: decoded from its MQT atom, from the form of the memory stick or from ASN.1, and encoded
 * again in each of the first two forms.
 */
#ifndef EKB_H
#define EKB_H

#include <sys/types.h>

#include "../mqtparse_api.h"

/* A signature of the EKB in its ASN.1 form. */
typedef struct _asn_ekb_sig {
	/* 0x00 */ u_int32_t seq_size;
	/* 0x04 */ u_int32_t algo_id;
	/* 0x08 */ u_int8_t *sigdata;
} /* size = 0xC */ asn_ekb_sig;

/* The signatures of the EKB in its ASN.1 form. */
typedef struct _asn_ekb_siglist {
	/* 0x00 */ u_int32_t seq_size;
	/* 0x04 */ u_int32_t n_sig;
	/* 0x08 */ asn_ekb_sig *siglist;
} /* size = 0xC */ asn_ekb_siglist;

/* The version check value of the EKB in its ASN.1 form, with its signatures. */
typedef struct _asn_ekb_ver_chck_val {
	/* 0x00 */ u_int32_t seq_size;
	/* 0x04 */ u_int8_t ver_chck_val[24];
	/* 0x1C */ asn_ekb_siglist sig;
} /* size = 0x28 */ asn_ekb_ver_chck_val;

/* The EKB in its ASN.1 form. */
typedef struct _asn_ekb {
	/* 0x00 */ u_int32_t version;
	/* 0x04 */ asn_ekb_ver_chck_val vcv;
	/* 0x2C */ u_int32_t tag_size;
	/* 0x30 */ u_int8_t *tag;
	/* 0x34 */ u_int8_t *key;
} /* size = 0x38 */ asn_ekb;

/* One signature of an EKB. */
typedef struct _EKBSigCore {
	/* 0x00 */ u_int32_t algo_id;
	/* 0x04 */ u_int32_t sig_size;
	/* 0x08 */ u_int8_t *sig;
} /* size = 0xC */ EKBSigCore;

/* The EKB whatever its form: the parts are in memory of their own, which freeEKBCore() releases. */
typedef struct _EKBCore {
	/* 0x00 */ u_int32_t version;
	/* 0x04 */ u_int8_t ver_chck_val[24];
	/* 0x1C */ u_int32_t tag_size;
	/* 0x20 */ u_int32_t key_size;
	/* 0x24 */ u_int8_t *tag;
	/* 0x28 */ u_int8_t *key;
	/* 0x2C */ u_int32_t n_sig;
	/* 0x30 */ EKBSigCore *siglist;
} /* size = 0x34 */ EKBCore;

void freeEKBCore(EKBCore *ekb);
void printEKBCore(EKBCore *ekb);
u_int32_t getMsaEKBSize(EKBCore *ekb);
u_int32_t getMqtEKBSize(EKBCore *ekb);
void getMsaEKB(EKBCore *ekb, u_int8_t *dest);
void getMqtEKB(EKBCore *ekb, u_int8_t *dest);
mqt_ret_t setMqtEKB(u_int8_t *atom, EKBCore *ekb);
mqt_ret_t setMsaEKB(u_int8_t *data, EKBCore *ekb);
mqt_ret_t setAsnEKB(u_int8_t *data, EKBCore *ekb);
mqt_ret_t getMqtEKBAtom(EKBCore *ekb, MqtEKBAtom *atom);
void freeEKBAtom(MqtEKBAtom *atom);

#endif /* EKB_H */
