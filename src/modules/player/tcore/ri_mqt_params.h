/*
 * What ri_mqt_params.c takes from the MQT library: the security information of a track as its atoms, and the
 * EKB they carry.
 */
#ifndef RI_MQT_PARAMS_H
#define RI_MQT_PARAMS_H

#include <sys/types.h>

#include "qt/mqtparse_api.h"
#include "qt/utils/ekb.h"

/*
 * The ASN.1 tags of the values of an EKB. NOTE: bug: a definition of a variable where a typedef was meant, so every
 * unit that includes this header has a common asn_type_t.
 */
enum asn_type {
	ASN_TYPE_INTEGER = 2,
	ASN_TYPE_OCTET_STRING = 4,
	ASN_TYPE_ENUMERATED = 10,
	ASN_TYPE_SEQUENCE = 48
} asn_type_t;

#endif /* RI_MQT_PARAMS_H */
