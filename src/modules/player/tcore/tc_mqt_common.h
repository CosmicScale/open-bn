/*
 * The sample description (stsd) of an ATRAC3 track of an MQT file as the core builds it: the format of the track,
 * its protection scheme and the keys, certificate and signature of the protection.
 */
#ifndef TC_MQT_COMMON_H
#define TC_MQT_COMMON_H

#include <sys/types.h>

#include "tc_types.h"
#include "qt/mqtinf.h"

/* The type of a data atom of the sample description. */
typedef struct {
	/* 0x00 */ u_int32_t id;
	/* 0x04 */ u_int32_t flags;
} /* size = 0x8 */ mqt_stsd_atom_type_t;

/* One entry of a data atom: its data, padded to a multiple of 4 bytes. */
typedef struct {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t count;
	/* 0x08 */ u_char *data;
} /* size = 0xC */ mqt_stsd_entry_t;

/* A data atom of the sample description (the certificate, the signature). */
typedef struct {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ mqt_stsd_atom_type_t type;
	/* 0x0C */ u_int32_t num_entries;
	/* 0x10 */ mqt_stsd_entry_t *entries;
} /* size = 0x14 */ mqt_stsd_atom_t;

typedef struct {
	/* 0x00 */ u_int32_t format;
	/* 0x04 */ u_char at3_mode;
	/* 0x08 */ u_int32_t bitrate;
	/* 0x0C */ u_int32_t scheme;
	/* 0x10 */ u_short version;
	/* 0x14 */ char *location; /* of the protection component, or NULL */
	/* 0x18 */ u_int32_t data_enc_algo;
	/* 0x1C */ u_int32_t key_enc_algo;
	/* 0x20 */ u_char *eck;
	/* 0x24 */ u_char *iv;
	/* 0x28 */ u_char *ekb;
	/* 0x2C */ u_char *msa_ekb;
	/* 0x30 */ u_int32_t reserved;
	/* 0x34 */ MqtAttributeAtom catb;
	/* 0x44 */ u_int32_t num_cert;
	/* 0x48 */ mqt_stsd_atom_t *cert;
	/* 0x4C */ u_int32_t num_sig;
	/* 0x50 */ mqt_stsd_atom_t *sig;
	/* 0x54 */ u_int32_t pasp_h_spacing; /* the pixel aspect ratio of a video track */
	/* 0x58 */ u_int32_t pasp_v_spacing;
} /* size = 0x5C */ mqt_stsd_t;

tc_result_t mqt_stsd_set_cert(mqt_stsd_t *stsd, u_char *cert, int cert_size);
void mqt_stsd_free(mqt_stsd_t *stsd);
tc_result_t mqt_stsd_set1(mqt_stsd_t *stsd, int bitrate, u_char *msa_ekb, int msa_ekb_size, u_char *cert,
    int cert_size);
tc_result_t mqt_stsd_set2(mqt_stsd_t *stsd, u_char *eck, int eck_size, u_char *iv, int iv_size, u_char *sig,
    int sig_size);
tc_result_t mqt_stsd_set(mqt_stsd_t *stsd, int bitrate, u_char *msa_ekb, int msa_ekb_size, u_char *cert, int cert_size,
    u_char *eck, int eck_size, u_char *iv, int iv_size, u_char *sig, int sig_size);

#endif /* TC_MQT_COMMON_H */
