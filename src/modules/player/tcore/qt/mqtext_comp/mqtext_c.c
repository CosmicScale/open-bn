/*
 * The composer of the MQT extension atoms of the QT library. The mqtWrite* functions write an atom with the writers
 * of mqt_common.c (to the file fd, or to *buf_p); the mqtSet* functions fill one from the sample description of the
 * core (mqt_stsd_t), allocating the certificate, signature and attribute entries.
 */
#include <sys/types.h>
#include <stdlib.h>
#include <string.h>

#include "mqtext_c.h"
#include "../common/mqt_common.h"

/* The attribute entry type that holds an URL instead of data. */
#define MQT_ATTR_TYPE_RURL 0x5255524c /* "RURL" */

/* The forms of an EKB given to mqtSetEKBAtom. */
#define MQT_EKB_FORM_ASN 1
#define MQT_EKB_FORM_MSA 2

mqt_ret_t mqtWriteStreamDescAtom(int fd, u_char **buf_p, void *data)
{
	MqtStreamDescAtom *atom = data;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt8(fd, buf_p, atom->AtracMode);
	mqtWriteNBytes(fd, buf_p, atom->Reserved, 3);
	mqtWriteUInt32(fd, buf_p, atom->BitRate);
	return MQT_RET_OK;
}

mqt_ret_t mqtWriteESDescAtom(int fd, u_char **buf_p, void *data)
{
	MqtESDescAtom *atom = data;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	return MQT_RET_OK;
}

mqt_ret_t mqtWriteSchemeTypeAtom(int fd, u_char **buf_p, void *data)
{
	MqtSchemeTypeAtom *atom = data;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt32(fd, buf_p, atom->SchemeType);
	mqtWriteUInt16(fd, buf_p, atom->SchemeVersion);
	if (mqtCheckFlags(atom->Flags, MQT_SCHM_FLAG_LOCATION)) {
		mqtWriteNBytes(fd, buf_p, atom->ComponentLocation, strlen(atom->ComponentLocation) + 1);
	}
	return MQT_RET_OK;
}

mqt_ret_t mqtWriteKeyDataAtom(int fd, u_char **buf_p, void *data)
{
	MqtKeyDataAtom *atom = data;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt32(fd, buf_p, atom->DataEncAlgoID);
	mqtWriteUInt32(fd, buf_p, atom->KeyEncAlgoID);
	if (atom->DataEncAlgoID == DATA_ENC_ALGO_ID_DES_CBC_56 || atom->DataEncAlgoID == DATA_ENC_ALGO_ID_DES_ECB_56) {
		mqtWriteNBytes(fd, buf_p, atom->EncContKey, 16);
	} else {
		dmsg("ERROR:mqtWriteKeyDataAtom: unsupported data encryption algorithm.\n");
		return MQT_RET_NOT_SUPPORTED;
	}
	if (atom->DataEncAlgoID == DATA_ENC_ALGO_ID_DES_CBC_56) {
		mqtWriteNBytes(fd, buf_p, atom->iv, 8);
	} else if (atom->DataEncAlgoID != DATA_ENC_ALGO_ID_DES_ECB_56
	    && atom->DataEncAlgoID != DATA_ENC_ALGO_ID_AES_ECB_128) {
		dmsg("ERROR:mqtWriteKeyDataAtom: unsupported data encryption algorithm.\n");
		return MQT_RET_NOT_SUPPORTED;
	}
	return MQT_RET_OK;
}

mqt_ret_t mqtWriteEKBAtom(int fd, u_char **buf_p, void *data)
{
	MqtEKBAtom *atom = data;
	u_int32_t i;
	u_int32_t len;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt32(fd, buf_p, atom->EKBVersion);
	mqtWriteUInt32(fd, buf_p, atom->TagSize);
	mqtWriteUInt32(fd, buf_p, atom->KeySize);
	mqtWriteUInt32(fd, buf_p, atom->SigSize);
	mqtWriteNBytes(fd, buf_p, atom->VersionCheckValue, 24);
	mqtWriteNBytes(fd, buf_p, atom->tag, MQT_ALIGN4(atom->TagSize));
	mqtWriteNBytes(fd, buf_p, atom->key, MQT_ALIGN4(atom->KeySize));
	mqtWriteUInt32(fd, buf_p, atom->NumberOfSigEnt);
	for (i = 0; i < atom->NumberOfSigEnt; i++) {
		mqtWriteUInt32(fd, buf_p, atom->SigEntList[i].EntrySize);
		mqtWriteUInt32(fd, buf_p, atom->SigEntList[i].AlgoID);
		len = atom->SigEntList[i].EntrySize - 8;
		len = len % 4 == 0 ? len : len + (4 - len % 4);
		mqtWriteNBytes(fd, buf_p, atom->SigEntList[i].SigData, len);
	}
	return MQT_RET_OK;
}

mqt_ret_t mqtWriteAttributeAtom(int fd, u_char **buf_p, void *data)
{
	MqtAttributeAtom *atom = data;
	u_int32_t i;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		if (atom->AttrList[i].base.type != MQT_ATTR_TYPE_RURL) {
			mqtWriteUInt32(fd, buf_p, atom->AttrList[i].base.size);
			mqtWriteUInt32(fd, buf_p, atom->AttrList[i].base.type);
			mqtWriteNBytes(fd, buf_p, atom->AttrList[i].base.data, atom->AttrList[i].base.size - 8);
		} else {
			mqtWriteUInt32(fd, buf_p, atom->AttrList[i].turl.size);
			mqtWriteUInt32(fd, buf_p, atom->AttrList[i].turl.type);
			mqtWriteNBytes(fd, buf_p, atom->AttrList[i].turl.url, atom->AttrList[i].turl.size - 8);
		}
	}
	return MQT_RET_OK;
}

mqt_ret_t mqtWriteCertAtom(int fd, u_char **buf_p, void *data)
{
	MqtCertAtom *atom = data;
	u_int32_t i, j;
	u_int32_t len;
	MqtEntityCert *ent;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt32(fd, buf_p, atom->NumberOfEntries);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		ent = &atom->MqtEntityCertList[i];
		mqtWriteUInt32(fd, buf_p, ent->size);
		mqtWriteNBytes(fd, buf_p, ent->EntityId, 8);
		mqtWriteUInt32(fd, buf_p, ent->NumberOfEntries);
		for (j = 0; j < ent->NumberOfEntries; j++) {
			/* The entity's index, not the entry's: every entry is written as the i-th. */
			mqtWriteUInt32(fd, buf_p, ent->MqtCertEntList[i].size);
			mqtWriteUInt32(fd, buf_p, ent->MqtCertEntList[i].AlgorithmID);
			len = ent->MqtCertEntList[i].size - 8;
			if (len % 4) {
				len += 4 - len % 4;
			}
			mqtWriteNBytes(fd, buf_p, ent->MqtCertEntList[i].data, len);
		}
	}
	return MQT_RET_OK;
}

mqt_ret_t mqtWriteSigAtom(int fd, u_char **buf_p, void *data)
{
	MqtSigAtom *atom = data;
	u_int32_t i, j;
	u_int32_t len;
	MqtEntitySig *ent;
	MqtSigEnt *alg;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt32(fd, buf_p, atom->NumberOfEntries);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		ent = &atom->MqtEntitySigList[i];
		mqtWriteUInt32(fd, buf_p, ent->size);
		mqtWriteNBytes(fd, buf_p, ent->EntityId, 8);
		mqtWriteUInt32(fd, buf_p, ent->NumberOfEntries);
		for (j = 0; j < ent->NumberOfEntries; j++) {
			alg = &ent->MqtSigEntList[j];
			mqtWriteUInt32(fd, buf_p, alg->size);
			mqtWriteUInt32(fd, buf_p, alg->AlgorithmID);
			len = alg->size - 8;
			len = MQT_ALIGN4(len);
			mqtWriteNBytes(fd, buf_p, alg->data, len);
		}
	}
	return MQT_RET_OK;
}

mqt_ret_t mqtWriteSecSchmInfoAtom(int fd, u_char **buf_p, void *data)
{
	MqtSecSchmInfoAtom *atom = data;

	mqt_ret_t ret;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	ret = mqtWriteKeyDataAtom(fd, buf_p, &atom->ckdt);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtWriteEKBAtom(fd, buf_p, &atom->tekb);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtWriteAttributeAtom(fd, buf_p, &atom->catb);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtWriteCertAtom(fd, buf_p, &atom->cert);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtWriteSigAtom(fd, buf_p, &atom->csig);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return MQT_RET_OK;
}

mqt_ret_t mqtWriteSecInfoDescAtom(int fd, u_char **buf_p, void *data)
{
	MqtSecInfoDescAtom *atom = data;

	mqt_ret_t ret;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	ret = mqtWriteSchemeTypeAtom(fd, buf_p, &atom->schm);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtWriteSecSchmInfoAtom(fd, buf_p, &atom->schi);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return MQT_RET_OK;
}

mqt_ret_t mqtWriteAudioFormatAtom(int fd, u_char **buf_p, void *data)
{
	MqtAudioFormatAtom *atom = data;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	mqtWriteUInt32(fd, buf_p, atom->format);
	return MQT_RET_OK;
}

mqt_ret_t mqtWriteAudioTerminatorAtom(int fd, u_char **buf_p, void *data)
{
	MqtAudioTerminatorAtom *atom = data;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	return MQT_RET_OK;
}

mqt_ret_t mqtWriteDecompParamsAtom(int fd, u_char **buf_p, void *data, int secure)
{
	MqtDecompParamsAtom *atom = data;

	mqt_ret_t ret;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	ret = mqtWriteAudioFormatAtom(fd, buf_p, &atom->frma);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtWriteStreamDescAtom(fd, buf_p, &atom->strd);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if (secure) {
		ret = mqtWriteSecInfoDescAtom(fd, buf_p, atom->sinf);
		if (ret != MQT_RET_OK) {
			return ret;
		}
	}
	ret = mqtWriteAudioTerminatorAtom(fd, buf_p, &atom->aterm);
	return ret;
}

void mqtSetAudioFormatAtom(MqtAudioFormatAtom *atom, u_int32_t format)
{
	atom->size = sizeof(MqtAudioFormatAtom);
	atom->type = MQT_TYPE_FRMA;
	atom->format = format;
}

static void mqtSetStreamDescAtom(MqtStreamDescAtom *atom, u_char mode, u_int32_t bitrate)
{
	atom->size = sizeof(MqtStreamDescAtom);
	atom->type = MQT_TYPE_STRD;
	atom->Version = 0;
	mqtSetFlags(atom->Flags, 0, 0, 0);
	atom->AtracMode = mode;
	mqtSetFlags(atom->Reserved, 0, 0, 0);
	atom->BitRate = bitrate;
}

void mqtSetESDescAtom(MqtESDescAtom *atom)
{
	atom->size = sizeof(MqtESDescAtom);
	atom->type = MQT_TYPE_ESDS;
}

static mqt_ret_t mqtSetSchemeTypeAtom(MqtSchemeTypeAtom *atom, u_int32_t type, u_short version, char *location)
{
	u_int32_t len;

	atom->size = 18;
	atom->type = MQT_TYPE_SCHM;
	atom->Version = 0;
	if (location == NULL) {
		mqtSetFlags(atom->Flags, 0, 0, 0);
	} else {
		mqtSetFlags(atom->Flags, 0, 0, MQT_SCHM_FLAG_LOCATION);
	}
	atom->SchemeType = type;
	atom->SchemeVersion = version;
	memset(atom->ComponentLocation, 0, sizeof(atom->ComponentLocation));
	if (mqtCheckFlags(atom->Flags, MQT_SCHM_FLAG_LOCATION)) {
		len = strlen(location) + 1;
		if (len >= sizeof(atom->ComponentLocation)) {
			return MQT_RET_NOT_SUPPORTED;
		}
		bytencpy((u_char *)atom->ComponentLocation, (u_char *)location, len);
		atom->size += len;
	}
	return MQT_RET_OK;
}

/* The sizes of the content key and of the initialization vector the data encryption algorithm id needs. */
static mqt_ret_t mqtGetDataEncAlgoInfo(u_int32_t id, u_int32_t *key_size, u_int32_t *iv_size)
{
	switch (id) {
	case DATA_ENC_ALGO_ID_NO_ENC:
		*key_size = *iv_size = 0;
		break;
	case DATA_ENC_ALGO_ID_DES_CBC_56:
		*key_size = 16;
		*iv_size = 8;
		break;
	case DATA_ENC_ALGO_ID_DES_ECB_56:
		*key_size = 16;
		*iv_size = 0;
		break;
	default:
		dmsg("Data Encryption Algorithm ID[%d] is not supported.\n", id);
		return MQT_RET_NOT_SUPPORTED;
	}
	return MQT_RET_OK;
}

static mqt_ret_t mqtSetKeyDataAtom(MqtKeyDataAtom *atom, u_int32_t data_enc_algo, u_int32_t key_enc_algo, u_char *key,
    u_char *iv)
{
	mqt_ret_t ret;
	u_int32_t key_size, iv_size;

	ret = mqtGetDataEncAlgoInfo(data_enc_algo, &key_size, &iv_size);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	atom->size = key_size + iv_size + 20;
	atom->type = MQT_TYPE_CKDT;
	atom->Version = 0;
	mqtSetFlags(atom->Flags, 0, 0, 0);
	atom->DataEncAlgoID = data_enc_algo;
	atom->KeyEncAlgoID = key_enc_algo;
	bytencpy(atom->EncContKey, key, key_size);
	bytencpy(atom->iv, iv, iv_size);
	return MQT_RET_OK;
}

static mqt_ret_t mqtSetEKBAtom(MqtEKBAtom *atom, u_char *data, int form)
{
	mqt_ret_t ret;
	EKBCore ekb;

	if (form == MQT_EKB_FORM_ASN) {
		ret = setAsnEKB(data, &ekb);
	} else if (form == MQT_EKB_FORM_MSA) {
		ret = setMsaEKB(data, &ekb);
	} else {
		return MQT_RET_NOT_SUPPORTED;
	}
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = getMqtEKBAtom(&ekb, atom);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	freeEKBCore(&ekb);
	return MQT_RET_OK;
}

static mqt_ret_t mqtSetAttributeAtom(MqtAttributeAtom *atom, MqtAttributeAtom *src)
{
	u_int32_t i;
	u_int32_t len;
	MqtAttrEnt *s, *d;

	atom->size = src->size;
	atom->type = MQT_TYPE_CATB;
	atom->NumberOfEntries = src->NumberOfEntries;
	atom->AttrList = malloc(atom->NumberOfEntries * sizeof(MqtAttrEnt));
	if (atom->AttrList == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	for (i = 0; i < atom->NumberOfEntries; i++) {
		s = &src->AttrList[i];
		d = &atom->AttrList[i];
		if (s->base.type != MQT_ATTR_TYPE_RURL) {
			d->base.size = s->base.size;
			len = d->base.size - 8;
			d->base.type = s->base.type;
			if (len % 8) {
				dmsg("MqtBaseAttrEnt->data must be 8 bytes aligned.\n");
				return MQT_RET_MALFORMED_INPUT;
			}
			if (len > sizeof(d->base.data)) {
				dmsg("Reserved area for MqtBaseAttrEnt->data is short.\n");
				return MQT_RET_NOT_SUPPORTED;
			}
			bytencpy(d->base.data, s->base.data, len);
		} else {
			d->turl.size = s->turl.size;
			len = d->turl.size - 8;
			d->turl.type = s->turl.type;
			d->turl.url = malloc(len);
			if (d->turl.url == NULL) {
				return MQT_RET_MALLOC_FAILED;
			}
			bytencpy(d->turl.url, s->turl.url, len);
		}
	}
	return MQT_RET_OK;
}

static mqt_ret_t mqtSetCertAtom(MqtCertAtom *atom, u_int32_t n, mqt_stsd_atom_t *src)
{
	u_int32_t i, j;
	u_int32_t len;
	MqtEntityCert *ent;
	mqt_stsd_atom_t *s;

	atom->size = 16;
	atom->type = MQT_TYPE_CERT;
	atom->Version = 0;
	mqtSetFlags(atom->Flags, 0, 0, 0);
	atom->NumberOfEntries = n;
	atom->MqtEntityCertList = malloc(n * sizeof(MqtEntityCert));
	if (atom->MqtEntityCertList == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	for (i = 0; i < atom->NumberOfEntries; i++) {
		ent = &atom->MqtEntityCertList[i];
		s = &src[i];
		ent->size = s->size;
		bytencpy(ent->EntityId, (u_char *)&s->type, 8);
		ent->NumberOfEntries = s->num_entries;
		ent->MqtCertEntList = malloc(ent->NumberOfEntries * sizeof(MqtCertEnt));
		if (ent->MqtCertEntList == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
		for (j = 0; j < ent->NumberOfEntries; j++) {
			ent->MqtCertEntList[j].size = s->entries[j].size;
			ent->MqtCertEntList[j].AlgorithmID = s->entries[j].count;
			len = ent->MqtCertEntList[j].size - 8;
			len = MQT_ALIGN4(len);
			ent->MqtCertEntList[j].data = malloc(len);
			if (ent->MqtCertEntList[j].data == NULL) {
				return MQT_RET_MALLOC_FAILED;
			}
			bytencpy(ent->MqtCertEntList[j].data, s->entries[j].data, len);
		}
		atom->size += ent->size;
	}
	return MQT_RET_OK;
}

static mqt_ret_t mqtSetSigAtom(MqtSigAtom *atom, u_int32_t n, mqt_stsd_atom_t *src)
{
	u_int32_t i, j;
	u_int32_t len;
	MqtEntitySig *ent;
	MqtSigEnt *alg;

	atom->size = 16;
	atom->type = MQT_TYPE_CSIG;
	atom->Version = 0;
	mqtSetFlags(atom->Flags, 0, 0, 0);
	atom->NumberOfEntries = n;
	atom->MqtEntitySigList = malloc(n * sizeof(MqtEntitySig));
	if (atom->MqtEntitySigList == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	for (i = 0; i < atom->NumberOfEntries; i++) {
		ent = &atom->MqtEntitySigList[i];
		ent->size = 16;
		bytencpy(ent->EntityId, (u_char *)&src[i].type, 8);
		ent->NumberOfEntries = src[i].num_entries;
		ent->MqtSigEntList = malloc(ent->NumberOfEntries * sizeof(MqtSigEnt));
		if (ent->MqtSigEntList == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
		for (j = 0; j < ent->NumberOfEntries; j++) {
			alg = &ent->MqtSigEntList[j];
			alg->size = src[i].entries[j].size;
			alg->AlgorithmID = src[i].entries[j].count;
			len = alg->size - 8;
			len = MQT_ALIGN4(len);
			alg->data = malloc(len);
			if (alg->data == NULL) {
				return MQT_RET_MALLOC_FAILED;
			}
			bytencpy(alg->data, src[i].entries[j].data, len);
			ent->size += alg->size;
		}
		atom->size += ent->size;
	}
	return MQT_RET_OK;
}

static mqt_ret_t mqtSetSecSchmInfoAtom(MqtSecSchmInfoAtom *atom, mqt_stsd_t *stsd)
{
	mqt_ret_t ret;

	atom->size = 8;
	atom->type = MQT_TYPE_SCHI;
	ret = mqtSetKeyDataAtom(&atom->ckdt, stsd->data_enc_algo, stsd->key_enc_algo, stsd->eck, stsd->iv);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if (stsd->ekb != NULL) {
		ret = mqtSetEKBAtom(&atom->tekb, stsd->ekb, MQT_EKB_FORM_ASN);
	} else if (stsd->msa_ekb != NULL) {
		ret = mqtSetEKBAtom(&atom->tekb, stsd->msa_ekb, MQT_EKB_FORM_MSA);
	} else {
		return MQT_RET_NOT_SUPPORTED;
	}
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtSetAttributeAtom(&atom->catb, &stsd->catb);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtSetCertAtom(&atom->cert, stsd->num_cert, stsd->cert);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtSetSigAtom(&atom->csig, stsd->num_sig, stsd->sig);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	atom->size += atom->ckdt.size + atom->tekb.size + atom->catb.size + atom->cert.size + atom->csig.size;
	return MQT_RET_OK;
}

mqt_ret_t mqtSetSecInfoDescAtom(MqtSecInfoDescAtom *atom, mqt_stsd_t *stsd)
{
	mqt_ret_t ret;

	atom->size = 8;
	atom->type = MQT_TYPE_SINF;
	ret = mqtSetSchemeTypeAtom(&atom->schm, stsd->scheme, stsd->version, stsd->location);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtSetSecSchmInfoAtom(&atom->schi, stsd);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	atom->size += atom->schm.size + atom->schi.size;
	return MQT_RET_OK;
}

mqt_ret_t mqtSetDecompParamsAtom(MqtDecompParamsAtom *atom, mqt_stsd_t *stsd, int secure)
{
	mqt_ret_t ret;

	atom->size = 8;
	atom->type = MQT_TYPE_WAVE;
	atom->frma.size = sizeof(MqtAudioFormatAtom);
	atom->frma.type = MQT_TYPE_FRMA;
	atom->frma.format = stsd->format;
	atom->size += atom->frma.size;
	mqtSetStreamDescAtom(&atom->strd, stsd->at3_mode, stsd->bitrate);
	atom->size += atom->strd.size;
	if (secure) {
		atom->sinf = malloc(sizeof(MqtSecInfoDescAtom));
		if (atom->sinf == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
		ret = mqtSetSecInfoDescAtom(atom->sinf, stsd);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		atom->size += atom->sinf->size;
	} else {
		atom->sinf = NULL;
	}
	atom->aterm.size = sizeof(MqtAudioTerminatorAtom);
	atom->aterm.type = 0;
	atom->size += atom->aterm.size;
	return MQT_RET_OK;
}
