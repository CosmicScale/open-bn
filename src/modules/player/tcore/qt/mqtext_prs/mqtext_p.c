/*
 * The parser of the MQT extension atoms of the QT library. The mqtGet* functions read an atom from *buf_p and move
 * it past the atom, allocating the variable parts; the mqtPrint* functions dump an atom and the mqtFree* functions
 * release what the getters allocated.
 */
#include <sys/types.h>
#include <stdio.h>
#include <stdlib.h>

#include "mqtext_p.h"
#include "../mqt_parse.h"
#include "../common/mqt_common.h"

/* The attribute entry type that holds an URL instead of data, from the four characters of its name. */
#define MQT_ATTR_TYPE_RURL MQT_GET_UINT32("RURL")

void mqtGetESDescAtom(MqtESDescAtom *atom, u_int8_t **buf_p)
{
	u_int8_t *p = *buf_p;

	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	*buf_p = p;
}

void mqtGetStreamDescAtom(MqtStreamDescAtom *atom, u_int8_t **buf_p)
{
	u_int8_t *p = *buf_p;

	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->AtracMode = *p;
	p++;
	bytencpy(atom->Reserved, p, 3);
	p += 3;
	atom->BitRate = MQT_GET_UINT32(p);
	p += 4;
	*buf_p = p;
}

void mqtGetAudioFormatAtom(MqtAudioFormatAtom *atom, u_int8_t **buf_p)
{
	u_int8_t *p = *buf_p;

	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	atom->format = MQT_GET_UINT32(p);
	p += 4;
	*buf_p = p;
}

void mqtGetAudioTerminatorAtom(MqtAudioTerminatorAtom *atom, u_int8_t **buf_p)
{
	u_int8_t *p = *buf_p;

	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	*buf_p = p;
}

mqt_ret_t mqtGetSchemeTypeAtom(MqtSchemeTypeAtom *atom, u_int8_t **buf_p)
{
	u_int8_t *p = *buf_p;
	u_int32_t len;

	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->SchemeType = MQT_GET_UINT32(p);
	p += 4;
	atom->SchemeVersion = MQT_GET_UINT16(p);
	p += 2;
	if (mqtCheckFlags(atom->Flags, MQT_SCHM_FLAG_LOCATION)) {
		len = atom->size - 18;
		if (len > sizeof(atom->ComponentLocation)) {
			return MQT_RET_NOT_SUPPORTED;
		}
		bytencpy(atom->ComponentLocation, p, len);
		p += len;
	}
	*buf_p = p;
	return MQT_RET_OK;
}

mqt_ret_t mqtGetKeyDataAtom(MqtKeyDataAtom *atom, u_int8_t **buf_p)
{
	u_int8_t *p = *buf_p;

	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->DataEncAlgoID = MQT_GET_UINT32(p);
	p += 4;
	atom->KeyEncAlgoID = MQT_GET_UINT32(p);
	p += 4;
	if (atom->DataEncAlgoID == DATA_ENC_ALGO_ID_DES_CBC_56 || atom->DataEncAlgoID == DATA_ENC_ALGO_ID_DES_ECB_56) {
		bytencpy(atom->EncContKey, p, 16);
		p += 16;
	} else {
		dmsg("ERROR:mqtGetKeyDataAtom: unsupported data encryption algorithm.\n");
		return MQT_RET_NOT_SUPPORTED;
	}
	if (atom->DataEncAlgoID == DATA_ENC_ALGO_ID_DES_CBC_56) {
		bytencpy(atom->iv, p, 8);
		p += 8;
	} else if (atom->DataEncAlgoID != DATA_ENC_ALGO_ID_DES_ECB_56
	    && atom->DataEncAlgoID != DATA_ENC_ALGO_ID_AES_ECB_128) {
		dmsg("ERROR:mqtGetKeyDataAtom: unsupported data encryption algorithm.\n");
	}
	*buf_p = p;
	return MQT_RET_OK;
}

mqt_ret_t mqtGetEKBAtom(MqtEKBAtom *atom, u_int8_t **buf_p)
{
	u_int8_t *p = *buf_p;
	u_int32_t i;
	u_int32_t size;
	u_int32_t len;

	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->EKBVersion = MQT_GET_UINT32(p);
	p += 4;
	atom->TagSize = MQT_GET_UINT32(p);
	p += 4;
	atom->KeySize = MQT_GET_UINT32(p);
	p += 4;
	atom->SigSize = MQT_GET_UINT32(p);
	p += 4;
	bytencpy(atom->VersionCheckValue, p, 24);
	p += 24;
	len = MQT_ALIGN4(atom->TagSize);
	atom->tag = malloc(len);
	if (atom->tag == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	bytencpy(atom->tag, p, len);
	p += len;
	len = MQT_ALIGN4(atom->KeySize);
	atom->key = malloc(len);
	if (atom->key == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	bytencpy(atom->key, p, len);
	p += len;
	atom->NumberOfSigEnt = MQT_GET_UINT32(p);
	p += 4;
	atom->SigEntList = malloc(atom->NumberOfSigEnt * sizeof(EKBSigEnt));
	if (atom->SigEntList == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	for (i = 0; i < atom->NumberOfSigEnt; i++) {
		atom->SigEntList[i].EntrySize = MQT_GET_UINT32(p);
		p += 4;
		atom->SigEntList[i].AlgoID = MQT_GET_UINT32(p);
		p += 4;
		size = atom->SigEntList[i].EntrySize - 8;
		len = MQT_ALIGN4(size);
		atom->SigEntList[i].SigData = malloc(len);
		if (atom->SigEntList[i].SigData == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
		bytencpy(atom->SigEntList[i].SigData, p, len);
		p += len;
	}
	*buf_p = p;
	return MQT_RET_OK;
}

mqt_ret_t mqtGetAttributeAtom(MqtAttributeAtom *atom, u_int8_t **buf_p)
{
	u_int8_t *p = *buf_p;
	u_int8_t *q;
	u_int8_t *end;
	u_int32_t i;
	u_int32_t size;
	u_int32_t type;
	u_int32_t len;

	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	atom->NumberOfEntries = 0;
	end = p + atom->size - 8;
	q = p;
	while (q < end) {
		size = MQT_GET_UINT32(q);
		q += size;
		atom->NumberOfEntries++;
	}
	atom->AttrList = malloc(atom->NumberOfEntries * sizeof(MqtAttrEnt));
	if (atom->AttrList == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	for (i = 0; i < atom->NumberOfEntries; i++) {
		size = MQT_GET_UINT32(p);
		p += 4;
		type = MQT_GET_UINT32(p);
		p += 4;
		if (type != MQT_ATTR_TYPE_RURL) {
			atom->AttrList[i].base.size = size;
			atom->AttrList[i].base.type = type;
			len = size - 8;
			if (len > sizeof(atom->AttrList[i].base.data)) {
				return MQT_RET_NOT_SUPPORTED;
			}
			bytencpy(atom->AttrList[i].base.data, p, len);
			p += len;
		} else {
			atom->AttrList[i].turl.size = size;
			atom->AttrList[i].turl.type = type;
			len = size - 8;
			atom->AttrList[i].turl.url = malloc(len);
			if (atom->AttrList[i].turl.url == NULL) {
				return MQT_RET_MALLOC_FAILED;
			}
			bytencpy(atom->AttrList[i].turl.url, p, len);
			p += len;
		}
	}
	*buf_p = p;
	return MQT_RET_OK;
}

void mqtFreeAttributeAtom(MqtAttributeAtom *atom)
{
	u_int32_t i;

	if (atom != NULL) {
		if (atom->AttrList != NULL) {
			for (i = 0; i < atom->NumberOfEntries; i++) {
				if (atom->AttrList[i].turl.type == MQT_ATTR_TYPE_RURL) {
					free(atom->AttrList[i].turl.url);
					/* NOTE: bug: the getter allocates the URL of every URL entry, only the first is freed. */
					break;
				}
			}
		}
		free(atom->AttrList);
	}
}

mqt_ret_t mqtGetCertAtom(MqtCertAtom *atom, u_int8_t **buf_p)
{
	u_int8_t *p = *buf_p;
	u_int32_t i, j;
	u_int32_t len;
	MqtEntityCert *ent;

	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->NumberOfEntries = MQT_GET_UINT32(p);
	p += 4;
	atom->MqtEntityCertList = malloc(atom->NumberOfEntries * sizeof(MqtEntityCert));
	if (atom->MqtEntityCertList == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	for (i = 0; i < atom->NumberOfEntries; i++) {
		ent = &atom->MqtEntityCertList[i];
		ent->size = MQT_GET_UINT32(p);
		p += 4;
		bytencpy(ent->EntityId, p, 8);
		p += 8;
		ent->NumberOfEntries = MQT_GET_UINT32(p);
		p += 4;
		ent->MqtCertEntList = malloc(ent->NumberOfEntries * sizeof(MqtCertEnt));
		if (ent->MqtCertEntList == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
		for (j = 0; j < ent->NumberOfEntries; j++) {
			ent->MqtCertEntList[j].size = MQT_GET_UINT32(p);
			p += 4;
			ent->MqtCertEntList[j].AlgorithmID = MQT_GET_UINT32(p);
			p += 4;
			len = ent->MqtCertEntList[j].size - 8;
			len = MQT_ALIGN4(len);
			ent->MqtCertEntList[j].data = malloc(len);
			if (ent->MqtCertEntList[j].data == NULL) {
				return MQT_RET_MALLOC_FAILED;
			}
			bytencpy(ent->MqtCertEntList[j].data, p, len);
			p += len;
		}
	}
	*buf_p = p;
	return MQT_RET_OK;
}

mqt_ret_t mqtGetSigAtom(MqtSigAtom *atom, u_int8_t **buf_p)
{
	u_int8_t *p = *buf_p;
	u_int32_t i, j;
	u_int32_t len;
	MqtEntitySig *ent;
	MqtSigEnt *alg;

	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->NumberOfEntries = MQT_GET_UINT32(p);
	p += 4;
	atom->MqtEntitySigList = malloc(atom->NumberOfEntries * sizeof(MqtEntitySig));
	if (atom->MqtEntitySigList == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	for (i = 0; i < atom->NumberOfEntries; i++) {
		ent = &atom->MqtEntitySigList[i];
		ent->size = MQT_GET_UINT32(p);
		p += 4;
		bytencpy(ent->EntityId, p, 8);
		p += 8;
		ent->NumberOfEntries = MQT_GET_UINT32(p);
		p += 4;
		ent->MqtSigEntList = malloc(ent->NumberOfEntries * sizeof(MqtSigEnt));
		if (ent->MqtSigEntList == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
		for (j = 0; j < ent->NumberOfEntries; j++) {
			alg = &ent->MqtSigEntList[j];
			alg->size = MQT_GET_UINT32(p);
			p += 4;
			alg->AlgorithmID = MQT_GET_UINT32(p);
			p += 4;
			len = alg->size - 8;
			len = MQT_ALIGN4(len);
			alg->data = malloc(len);
			if (alg->data == NULL) {
				return MQT_RET_MALLOC_FAILED;
			}
			bytencpy(alg->data, p, len);
			p += len;
		}
	}
	*buf_p = p;
	return MQT_RET_OK;
}

mqt_ret_t mqtGetSecSchmInfoAtom(MqtSecSchmInfoAtom *atom, u_int8_t **buf_p)
{
	u_int8_t *p = *buf_p;
	mqt_ret_t ret;

	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	*buf_p = p;
	ret = mqtGetKeyDataAtom(&atom->ckdt, buf_p);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtGetEKBAtom(&atom->tekb, buf_p);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtGetAttributeAtom(&atom->catb, buf_p);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtGetCertAtom(&atom->cert, buf_p);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtGetSigAtom(&atom->csig, buf_p);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return MQT_RET_OK;
}

mqt_ret_t mqtGetSecInfoDescAtom(MqtSecInfoDescAtom *atom, u_int8_t **buf_p)
{
	u_int8_t *p = *buf_p;
	mqt_ret_t ret;

	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	*buf_p = p;
	ret = mqtGetSchemeTypeAtom(&atom->schm, buf_p);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtGetSecSchmInfoAtom(&atom->schi, buf_p);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return MQT_RET_OK;
}

mqt_ret_t mqtGetDecompParamsAtom(MqtDecompParamsAtom *atom, u_int8_t **buf_p, u_int32_t data_format)
{
	u_int8_t *p = *buf_p;
	mqt_ret_t ret;

	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	*buf_p = p;
	mqtGetAudioFormatAtom(&atom->frma, buf_p);
	mqtGetStreamDescAtom(&atom->strd, buf_p);
	if (data_format == MQT_TYPE_DRMA) {
		atom->sinf = malloc(sizeof(MqtSecInfoDescAtom));
		if (atom->sinf == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
		ret = mqtGetSecInfoDescAtom(atom->sinf, buf_p);
		if (ret != MQT_RET_OK) {
			return ret;
		}
	} else {
		dmsg("ERROR:mqtGetDecompParamsAtom:not supported.\n");
		return MQT_RET_NOT_SUPPORTED;
	}
	mqtGetAudioTerminatorAtom(&atom->aterm, buf_p);
	return MQT_RET_OK;
}

void mqtPrintESDescAtom(MqtESDescAtom *atom)
{
	printf("size:%d", atom->size);
	printf("type:%d[", atom->type);
	MQT_PRINT_TYPE(atom->type);
	printf("]\n");
}

void mqtPrintStreamDescAtom(MqtStreamDescAtom *atom)
{
	printf("size:%d", atom->size);
	printf("type:%d[", atom->type);
	MQT_PRINT_TYPE(atom->type);
	printf("]\n");
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("AtracMode:0x%02x\n", atom->AtracMode);
	printf("Reserved:");
	bytendump(atom->Reserved, 3);
	printf("BitRate:%d\n", atom->BitRate);
}

void mqtPrintAudioFormatAtom(MqtAudioFormatAtom *atom)
{
	printf("size:%d", atom->size);
	printf("type:%d[", atom->type);
	MQT_PRINT_TYPE(atom->type);
	printf("]\n");
	printf("format:%d[", atom->format);
	MQT_PRINT_TYPE(atom->format);
	printf("]\n");
}

void mqtPrintAudioTerminatorAtom(MqtAudioTerminatorAtom *atom)
{
	printf("size:%d", atom->size);
	printf("type:0x%08x\n", atom->type);
}

void mqtPrintSchemeTypeAtom(MqtSchemeTypeAtom *atom)
{
	u_int32_t len;

	printf("size:%d", atom->size);
	printf("type:%d[", atom->type);
	MQT_PRINT_TYPE(atom->type);
	printf("]\n");
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("SchemeType:%d[", atom->SchemeType);
	MQT_PRINT_TYPE(atom->SchemeType);
	printf("]\n");
	printf("SchemeVersion:%d\n", atom->SchemeVersion);
	len = atom->size - 18;
	if (mqtCheckFlags(atom->Flags, MQT_SCHM_FLAG_LOCATION)) {
		printf("ComponentLocation:[%s]\n", atom->ComponentLocation);
		printf(">>");
		bytendump(atom->ComponentLocation, len);
	}
}

void mqtPrintKeyDataAtom(MqtKeyDataAtom *atom)
{
	printf("size:%d ", atom->size);
	printf("type:%d[", atom->type);
	MQT_PRINT_TYPE(atom->type);
	printf("]\n");
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("DataEncAlgoID:%d\n", atom->DataEncAlgoID);
	printf("KeyEncAlgoID:%d\n", atom->KeyEncAlgoID);
	printf("EncContKey:");
	bytendump(atom->EncContKey, 16);
	printf("iv:");
	bytendump(atom->iv, 8);
}

void mqtPrintEKBAtom(MqtEKBAtom *atom)
{
	u_int32_t i;

	printf("size:%d type:[", atom->size);
	MQT_PRINT_TYPE(atom->type);
	printf("]\n");
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("EKBVersion:%d\n", atom->EKBVersion);
	printf("TagSize:%d\n", atom->TagSize);
	printf("KeySize:%d\n", atom->KeySize);
	printf("SigSize:%d\n", atom->SigSize);
	printf("VersionCheckValue:");
	bytendump(atom->VersionCheckValue, 24);
	printf("tag:");
	bytendump(atom->tag, atom->TagSize);
	printf("key:");
	bytendump(atom->key, atom->KeySize);
	printf("NumberOfSigEnt:%d\n", atom->NumberOfSigEnt);
	for (i = 0; i < atom->NumberOfSigEnt; i++) {
		printf("\t EntrySize:%d\n", atom->SigEntList[i].EntrySize);
		printf("\t AlgoID:%d\n", atom->SigEntList[i].AlgoID);
		printf("\t SigData:");
		/* NOTE: bug: EntrySize counts the two fields before the signature, so the dump runs 8 bytes past it. */
		bytendump(atom->SigEntList[i].SigData, atom->SigEntList[i].EntrySize);
		printf("\n");
	}
}

void mqtPrintAttributeAtom(MqtAttributeAtom *atom)
{
	u_int32_t i;

	printf("- Attribute -\n");
	printf("size:%d", atom->size);
	printf("type:%d[", atom->type);
	MQT_PRINT_TYPE(atom->type);
	printf("]\n");
	printf("[ NumberOfEntries:%d ]\n", atom->NumberOfEntries);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		if (atom->AttrList[i].base.type != MQT_ATTR_TYPE_RURL) {
			printf("\t size:%d\n", atom->AttrList[i].base.size);
			printf("\t type:%d[", atom->AttrList[i].base.type);
			MQT_PRINT_TYPE(atom->AttrList[i].base.type);
			printf("]\n");
			printf("\t data:");
			bytendump(atom->AttrList[i].base.data, atom->AttrList[i].base.size - 8);
		} else {
			printf("\t size:%d\n", atom->AttrList[i].turl.size);
			printf("\t type:%d[", atom->AttrList[i].turl.type);
			MQT_PRINT_TYPE(atom->AttrList[i].turl.type);
			printf("]\n");
			printf("\t url:%s\n", atom->AttrList[i].turl.url);
			printf("\t >>");
			bytendump(atom->AttrList[i].turl.url, atom->AttrList[i].turl.size - 8);
		}
	}
}

void mqtPrintCertAtom(MqtCertAtom *atom)
{
	u_int32_t i, j;
	u_int32_t len;
	MqtEntityCert *ent;

	printf("- Certificate -\n");
	printf("size:%d", atom->size);
	printf("type:%d[", atom->type);
	MQT_PRINT_TYPE(atom->type);
	printf("]\n");
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("NumberOfEntries;%d\n", atom->NumberOfEntries);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		ent = &atom->MqtEntityCertList[i];
		printf("\t size:%d EntityID:\n", ent->size);
		bytendump(ent->EntityId, 8);
		printf("\t NumberOfEntries:%d\n", ent->NumberOfEntries);
		for (j = 0; j < ent->NumberOfEntries; j++) {
			printf("\t\t size:%d AlgorithmID:0x%08x\n", ent->MqtCertEntList[j].size,
			    ent->MqtCertEntList[j].AlgorithmID);
			len = ent->MqtCertEntList[j].size - 8;
			len = MQT_ALIGN4(len);
			printf("\t\t data:");
			bytendump(ent->MqtCertEntList[j].data, len);
		}
	}
}

void mqtPrintSigAtom(MqtSigAtom *atom)
{
	u_int32_t i, j;
	u_int32_t len;

	printf("- Signature -\n");
	printf("size:%d", atom->size);
	printf("type:%d[", atom->type);
	MQT_PRINT_TYPE(atom->type);
	printf("]\n");
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("NumberOfEntries;%d\n", atom->NumberOfEntries);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		printf("\t size:%d EntityID:\n", atom->MqtEntitySigList[i].size);
		bytendump(atom->MqtEntitySigList[i].EntityId, 8);
		printf("\t NumberOfEntries:%d\n", atom->MqtEntitySigList[i].NumberOfEntries);
		for (j = 0; j < atom->MqtEntitySigList[i].NumberOfEntries; j++) {
			printf("\t\t size:%d AlgorithmID:%d\n", atom->MqtEntitySigList[i].MqtSigEntList[j].size,
			    atom->MqtEntitySigList[i].MqtSigEntList[j].AlgorithmID);
			printf("\t\t data:");
			len = atom->MqtEntitySigList[i].MqtSigEntList[j].size - 8;
			len = MQT_ALIGN4(len);
			bytendump(atom->MqtEntitySigList[i].MqtSigEntList[j].data, len);
		}
	}
}

void mqtPrintSecSchmInfoAtom(MqtSecSchmInfoAtom *atom)
{
	printf("size:%d", atom->size);
	printf("type:%d[", atom->type);
	MQT_PRINT_TYPE(atom->type);
	printf("]\n");
	mqtPrintKeyDataAtom(&atom->ckdt);
	mqtPrintEKBAtom(&atom->tekb);
	mqtPrintAttributeAtom(&atom->catb);
	mqtPrintCertAtom(&atom->cert);
	mqtPrintSigAtom(&atom->csig);
}

void mqtPrintSecInfoDescAtom(MqtSecInfoDescAtom *atom)
{
	printf("size:%d", atom->size);
	printf("type:%d[", atom->type);
	MQT_PRINT_TYPE(atom->type);
	printf("]\n");
	mqtPrintSchemeTypeAtom(&atom->schm);
	mqtPrintSecSchmInfoAtom(&atom->schi);
}

void mqtPrintDecompParamsAtom(MqtDecompParamsAtom *atom, u_int32_t data_format)
{
	printf("size:%d", atom->size);
	printf("type:%d[", atom->type);
	MQT_PRINT_TYPE(atom->type);
	printf("]\n");
	mqtPrintAudioFormatAtom(&atom->frma);
	mqtPrintStreamDescAtom(&atom->strd);
	if (data_format == MQT_TYPE_DRMA) {
		mqtPrintSecInfoDescAtom(atom->sinf);
	}
	mqtPrintAudioTerminatorAtom(&atom->aterm);
}

/* Releases the parts of the security information that the getters allocated, but not the atom itself. */
void mqtFreeSecInfoDescAtom(MqtSecInfoDescAtom *atom)
{
	u_int32_t i, j;
	MqtEKBAtom *ekb;
	MqtAttributeAtom *attr;
	MqtCertAtom *cert;
	MqtSigAtom *sig;
	MqtEntityCert *cert_ent;
	MqtEntitySig *sig_ent;

	if (atom != NULL) {
		ekb = &atom->schi.tekb;
		attr = &atom->schi.catb;
		cert = &atom->schi.cert;
		sig = &atom->schi.csig;
		if (ekb != NULL) {
			free(ekb->tag);
			free(ekb->key);
			if (ekb->SigEntList != NULL) {
				for (i = 0; i < ekb->NumberOfSigEnt; i++) {
					free(ekb->SigEntList[i].SigData);
				}
			}
			free(ekb->SigEntList);
		}
		mqtFreeAttributeAtom(attr);
		if (cert != NULL && cert->MqtEntityCertList != NULL) {
			for (i = 0; i < cert->NumberOfEntries; i++) {
				cert_ent = &cert->MqtEntityCertList[i];
				if (cert_ent->MqtCertEntList != NULL) {
					for (j = 0; j < cert_ent->NumberOfEntries; j++) {
						/* NOTE: bug: the entity's index, not the entry's: the i-th entry is freed every time. */
						free(cert_ent->MqtCertEntList[i].data);
					}
					free(cert_ent->MqtCertEntList);
				}
			}
			free(cert->MqtEntityCertList);
		}
		if (sig != NULL && sig->MqtEntitySigList != NULL) {
			for (i = 0; i < sig->NumberOfEntries; i++) {
				sig_ent = &sig->MqtEntitySigList[i];
				if (sig_ent->MqtSigEntList != NULL) {
					for (j = 0; j < sig_ent->NumberOfEntries; j++) {
						free(sig_ent->MqtSigEntList[j].data);
					}
					free(sig_ent->MqtSigEntList);
				}
			}
			free(sig->MqtEntitySigList);
		}
	}
}

void mqtFreeDecompParamsAtom(MqtDecompParamsAtom *atom)
{
	if (atom != NULL) {
		mqtFreeSecInfoDescAtom(atom->sinf);
		free(atom->sinf);
	}
}
