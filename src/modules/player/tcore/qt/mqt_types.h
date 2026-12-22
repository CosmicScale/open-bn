/*
 * Basic types of the QT library: fixed-point and Pascal string fields, the result codes, the cipher of a block and
 * the atom types.
 */
#ifndef MQT_TYPES_H
#define MQT_TYPES_H

#include <sys/types.h>

typedef u_int32_t fixed_t;  /* 16.16 fixed point */
typedef u_int8_t str255_t; /* Pascal string: a length byte, then the characters */

typedef enum mqt_ret_kind {
	MQT_RET_OK = 1,
	MQT_RET_EOF = 2,
	MQT_RET_FILE_READ_ERR = 3,
	MQT_RET_FILE_READ_SHORT = 4,
	MQT_RET_FILE_WRITE_ERR = 5,
	MQT_RET_FILE_OPEN_ERR = 6,
	MQT_RET_FILE_SEEK_ERR = 7,
	MQT_RET_MALFORMED_INPUT = 8,
	MQT_RET_NOT_FOUND = 9,
	MQT_RET_MALFORMED_NUM_OF_ENTRIES = 10,
	MQT_RET_MALFORMED_ATOM_SIZE = 11,
	MQT_RET_MALFORMED_ATOM_TYPE = 12,
	MQT_RET_INVALID_AT3_PARAMS = 13,
	MQT_RET_NOT_SUPPORTED = 14,
	MQT_RET_ACCESS_INVALID_TIME = 15,
	MQT_RET_ACCESS_INVALID_CHUNK = 16,
	MQT_RET_ACCESS_INVALID_SAMPLE = 17,
	MQT_RET_END_OF_DATA = 18,
	MQT_RET_PROCEDURE_ERR = 19,
	MQT_RET_MALLOC_FAILED = 20,
	MQT_RET_INVALID_MEMORY_ACCESS = 21,
	MQT_RET_PARSE_ERR = 22
} mqt_ret_t;

enum enc_algo_id {
	DES_ECB = 0,
	DES_CBC = 1
};

typedef enum enc_algo_id enc_algo_id;

/* The atom types, as the four bytes of the file. */
#define MQT_TYPE_CATB 0x63617462 /* "catb" */
#define MQT_TYPE_CDUR 0x63647572 /* "cdur" */
#define MQT_TYPE_CERT 0x63657274 /* "cert" */
#define MQT_TYPE_CKDT 0x636b6474 /* "ckdt" */
#define MQT_TYPE_CRGN 0x6372676e /* "crgn" */
#define MQT_TYPE_CSIG 0x63736967 /* "csig" */
#define MQT_TYPE_CTAB 0x63746162 /* "ctab" */
#define MQT_TYPE_DINF 0x64696e66 /* "dinf" */
#define MQT_TYPE_DREF 0x64726566 /* "dref" */
#define MQT_TYPE_DSIG 0x64736967 /* "dsig" */
#define MQT_TYPE_EDTS 0x65647473 /* "edts" */
#define MQT_TYPE_EKBL 0x656b626c /* "ekbl" */
#define MQT_TYPE_ELST 0x656c7374 /* "elst" */
#define MQT_TYPE_EXTD 0x45585444 /* "EXTD" */
#define MQT_TYPE_FREE 0x66726565 /* "free" */
#define MQT_TYPE_FTYP 0x66747970 /* "ftyp" */
#define MQT_TYPE_GMHD 0x676d6864 /* "gmhd" */
#define MQT_TYPE_GMIN 0x676d696e /* "gmin" */
#define MQT_TYPE_HDLR 0x68646c72 /* "hdlr" */
#define MQT_TYPE_KMAT 0x6b6d6174 /* "kmat" */
#define MQT_TYPE_LOAD 0x6c6f6164 /* "load" */
#define MQT_TYPE_MDAT 0x6d646174 /* "mdat" */
#define MQT_TYPE_MDHD 0x6d646864 /* "mdhd" */
#define MQT_TYPE_MDIA 0x6d646961 /* "mdia" */
#define MQT_TYPE_MINF 0x6d696e66 /* "minf" */
#define MQT_TYPE_MOOV 0x6d6f6f76 /* "moov" */
#define MQT_TYPE_MQDS 0x6d716473 /* "mqds" */
#define MQT_TYPE_MVHD 0x6d766864 /* "mvhd" */
#define MQT_TYPE_ORIG 0x6f726967 /* "orig" */
#define MQT_TYPE_PRFL 0x7072666c /* "prfl" */
#define MQT_TYPE_ROOT 0x726f6f74 /* "root" */
#define MQT_TYPE_SCHI 0x73636869 /* "schi" */
#define MQT_TYPE_SCHM 0x7363686d /* "schm" */
#define MQT_TYPE_SCHP 0x73636870 /* "schp" */
#define MQT_TYPE_SDP 0x73647020 /* "sdp " */
#define MQT_TYPE_SGNR 0x73676e72 /* "sgnr" */
#define MQT_TYPE_SIGN 0x7369676e /* "sign" */
#define MQT_TYPE_SIGS 0x73696773 /* "sigs" */
#define MQT_TYPE_SMHD 0x736d6864 /* "smhd" */
#define MQT_TYPE_STBL 0x7374626c /* "stbl" */
#define MQT_TYPE_STCO 0x7374636f /* "stco" */
#define MQT_TYPE_STRD 0x73747264 /* "strd" */
#define MQT_TYPE_STSC 0x73747363 /* "stsc" */
#define MQT_TYPE_STSD 0x73747364 /* "stsd" */
#define MQT_TYPE_STSH 0x73747368 /* "stsh" */
#define MQT_TYPE_STSS 0x73747373 /* "stss" */
#define MQT_TYPE_STSZ 0x7374737a /* "stsz" */
#define MQT_TYPE_STTS 0x73747473 /* "stts" */
#define MQT_TYPE_STYP 0x73747970 /* "styp" */
#define MQT_TYPE_TKHD 0x746b6864 /* "tkhd" */
#define MQT_TYPE_TKPT 0x746b7074 /* "tkpt" */
#define MQT_TYPE_TRAK 0x7472616b /* "trak" */
#define MQT_TYPE_TRGT 0x74726774 /* "trgt" */
#define MQT_TYPE_UDTA 0x75647461 /* "udta" */
#define MQT_TYPE_VMHD 0x766d6864 /* "vmhd" */
#define MQT_TYPE_WIDE 0x77696465 /* "wide" */

/* The component types of a handler reference atom. */
#define MQT_TYPE_MHLR 0x6d686c72 /* "mhlr" */
#define MQT_TYPE_DHLR 0x64686c72 /* "dhlr" */

/* The handler types of a track. */
#define MQT_TYPE_SOUN 0x736f756e /* "soun" */
#define MQT_TYPE_VIDE 0x76696465 /* "vide" */
#define MQT_TYPE_TEXT 0x74657874 /* "text" */

/* The formats of the sample description of a track, and the original formats of a protected one. */
#define MQT_TYPE_AT3 0x61743320 /* "at3 " */
#define MQT_TYPE_ATR3 0x41545233 /* "ATR3" */
#define MQT_TYPE_DRMA 0x64726d61 /* "drma" */
#define MQT_TYPE_DRMV 0x64726d76 /* "drmv" */
#define MQT_TYPE_MP4V 0x6d703476 /* "mp4v" */
#define MQT_TYPE_JPEG 0x6a706567 /* "jpeg" */

/* The types of the data references. */
#define MQT_TYPE_ALIS 0x616c6973 /* "alis" */
#define MQT_TYPE_RSRC 0x72737263 /* "rsrc" */
#define MQT_TYPE_URL 0x75726c20 /* "url " */

/* The data formats of the sample descriptions besides those above. */
#define MQT_TYPE_EAT3 0x45415433 /* "EAT3" */
#define MQT_TYPE_MP4A 0x6d703461 /* "mp4a" */
#define MQT_TYPE_MP4V_UPPER 0x4d503456 /* "MP4V" */
#define MQT_TYPE_EM4V 0x454d3456 /* "EM4V" */
#define MQT_TYPE_RTP 0x72747020 /* "rtp " */

/* The extensions of the sample descriptions. */
#define MQT_TYPE_WAVE 0x77617665 /* "wave" */
#define MQT_TYPE_FRMA 0x66726d61 /* "frma" */
#define MQT_TYPE_ESDS 0x65736473 /* "esds" */
#define MQT_TYPE_SINF 0x73696e66 /* "sinf" */
#define MQT_TYPE_PASP 0x70617370 /* "pasp" */

#endif /* MQT_TYPES_H */
