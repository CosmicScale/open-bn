/*
 * The EKB of the QT library. Three forms of it are read into an EKBCore: the "ekbl" atom of an MQT file
 * (setMqtEKB), the form of the memory stick (setMsaEKB) and ASN.1 (setAsnEKB); the first two are written back from
 * it (getMqtEKB, getMsaEKB), and getMqtEKBAtom builds the atom in memory. Every integer is big-endian.
 */
#include <sys/types.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ekb.h"
#include "../common/mqt_common.h"

/* The header of the form of the memory stick, before the tag. */
#define MSA_EKB_HEADER_SIZE 44

/* The ASN.1 tags the EKB is made of. */
#define ASN_INTEGER 0x02
#define ASN_OCTET_STRING 0x04
#define ASN_ENUMERATED 0x0a
#define ASN_SEQUENCE 0x30

/* Copies n bytes to *pp and advances it. */
static void advmemmove(u_char **pp, const void *src, size_t n)
{
	if (n != 0) {
		memmove(*pp, src, n);
		*pp += n;
	}
}

/* Sets n bytes at *pp to c and advances it. */
static void advmemset(u_char **pp, int c, size_t n)
{
	if (n != 0) {
		memset(*pp, c, n);
		*pp += n;
	}
}

static void advset32(u_char **pp, u_int32_t value)
{
	mqtSetUInt32(value, *pp);
	*pp += 4;
}

static void advset16(u_char **pp, u_int16_t value)
{
	mqtSetUInt16(value, *pp);
	*pp += 2;
}

static void advset8(u_char **pp, u_int8_t value)
{
	**pp = value;
	*pp += 1;
}

static u_int32_t advget32(u_char **pp)
{
	u_int32_t value;

	value = ((*pp)[0] << 24) | ((*pp)[1] << 16) | ((*pp)[2] << 8) | (*pp)[3];
	*pp += 4;
	return value;
}

static u_int16_t advget16(u_char **pp)
{
	u_int16_t value;

	value = ((*pp)[0] << 8) | (*pp)[1];
	*pp += 2;
	return value;
}

static u_int8_t advget8(u_char **pp)
{
	u_int8_t value;

	value = **pp;
	*pp += 1;
	return value;
}

/* The unsigned big-endian integer of n bytes at p. */
static u_int32_t getAsnInt(u_char *p, u_int32_t n)
{
	u_int32_t i;
	u_int32_t value;

	value = 0;
	for (i = 0; i < n; i++) {
		value <<= 8;
		value += p[i];
	}
	return value;
}

/* Reads the tag and the length of an ASN.1 element at *pp; returns the size of both, or -1 for an unknown tag. */
static int advgetAsnTypeAndSize(u_char **pp, u_char *type, u_int32_t *size)
{
	u_char buf[128];
	u_int32_t n;

	*type = advget8(pp);
	n = 0;
	switch (*type) {
	case ASN_INTEGER:
	case ASN_OCTET_STRING:
	case ASN_ENUMERATED:
	case ASN_SEQUENCE:
		break;
	default:
		dmsg("ERROR:advgetAsnTypeAndSize:unsupported type:0x%02x\n", *type);
		return -1;
	}
	*size = advget8(pp);
	if (*size & 0x80) {
		n = *size & 0x7f;
		memmove(buf, *pp, n);
		*pp += n;
		*size = getAsnInt(buf, n);
	}
	dmsg("type:0x%02x size:%d\n", *type, *size);
	return n + 2;
}

void freeEKBCore(EKBCore *ekb)
{
	u_int32_t i;

	free(ekb->tag);
	free(ekb->key);
	for (i = 0; i < ekb->n_sig; i++) {
		free(ekb->siglist[i].sig);
	}
	free(ekb->siglist);
}

void printEKBCore(EKBCore *ekb)
{
	u_int32_t i;

	printf("---------- EKB Core ----------\n");
	printf("version:0x%08x\n", ekb->version);
	printf("version check value:\n");
	bytendump(ekb->ver_chck_val, 24);
	printf("tag_size:%d\n", ekb->tag_size);
	printf("key_size:%d\n", ekb->key_size);
	printf("tag:\n");
	bytendump(ekb->tag, ekb->tag_size);
	printf("key:\n");
	bytendump(ekb->key, ekb->key_size);
	printf("n_sig:%d\n", ekb->n_sig);
	for (i = 0; i < ekb->n_sig; i++) {
		printf("algo_id:%d ", ekb->siglist[i].algo_id);
		printf("sig_size:%d\n", ekb->siglist[i].sig_size);
		printf("sig:\n");
		bytendump(ekb->siglist[i].sig, ekb->siglist[i].sig_size);
	}
	printf("------------------------------\n");
}

/* The size of the EKB in the form of the memory stick. */
u_int32_t getMsaEKBSize(EKBCore *ekb)
{
	u_int32_t i;
	u_int32_t size;
	u_int32_t end;

	size = (MSA_EKB_HEADER_SIZE + ekb->tag_size + 7) / 8 * 8;
	size += ekb->key_size;
	size += 8;
	/* Each signature: algorithm, a reserved byte and the length, then the signature padded to four bytes. */
	for (i = 0; i < ekb->n_sig; i++) {
		size += 4;
		end = ekb->siglist[i].sig_size;
		end += size;
		size = (end + 3) / 4 * 4;
	}
	return size;
}

/* The size of the "ekbl" atom of the EKB. */
u_int32_t getMqtEKBSize(EKBCore *ekb)
{
	u_int32_t i;
	u_int32_t size;

	size = (ekb->tag_size + 3) / 4 * 4;
	size += (ekb->key_size + 3) / 4 * 4;
	size += 56;
	for (i = 0; i < ekb->n_sig; i++) {
		size += 8;
		size += (ekb->siglist[i].sig_size + 3) / 4 * 4;
	}
	return size;
}

/* Writes the EKB in the form of the memory stick to dest. */
void getMsaEKB(EKBCore *ekb, u_int8_t *dest)
{
	u_int8_t *top;
	u_int32_t i;
	EKBSigCore *sig;
	u_int32_t sig_size;
	u_int32_t end;
	u_int32_t pad;
	int len;

	top = dest;
	advset32(&dest, ekb->version);
	advmemset(&dest, 0, 4);
	advmemmove(&dest, ekb->ver_chck_val, 24);
	advset32(&dest, (MSA_EKB_HEADER_SIZE + ekb->tag_size + 7) / 8 * 8 - MSA_EKB_HEADER_SIZE);
	advset32(&dest, ekb->key_size);
	sig_size = 8;
	for (i = 0; i < ekb->n_sig; i++) {
		sig_size += 4;
		sig = &ekb->siglist[i];
		end = sig->sig_size;
		end = sig_size + sig->sig_size;
		sig_size = (end + 3) / 4 * 4;
	}
	advset32(&dest, sig_size);
	advmemmove(&dest, ekb->tag, ekb->tag_size);
	pad = (MSA_EKB_HEADER_SIZE + ekb->tag_size) % 8;
	advmemset(&dest, 0, pad ? 8 - pad : 0);
	advmemmove(&dest, ekb->key, ekb->key_size);
	advset32(&dest, ekb->tag_size);
	advset8(&dest, ekb->n_sig);
	advmemset(&dest, 0, 3);
	for (i = 0; i < ekb->n_sig; i++) {
		advset8(&dest, ekb->siglist[i].algo_id);
		advset8(&dest, 0);
		advset16(&dest, ekb->siglist[i].sig_size);
		advmemmove(&dest, ekb->siglist[i].sig, ekb->siglist[i].sig_size);
		len = dest - top;
		advmemset(&dest, 0, len % 4 ? 4 - len % 4 : 0);
	}
}

/* Writes the "ekbl" atom of the EKB to dest. */
void getMqtEKB(EKBCore *ekb, u_int8_t *dest)
{
	u_int32_t i;
	u_int32_t sig_size;
	u_int32_t pad;

	advset32(&dest, getMqtEKBSize(ekb));
	advset32(&dest, MQT_TYPE_EKBL);
	advset8(&dest, 0);
	advmemset(&dest, 0, 3);
	advset32(&dest, ekb->version);
	advset32(&dest, ekb->tag_size);
	advset32(&dest, ekb->key_size);
	sig_size = 0;
	for (i = 0; i < ekb->n_sig; i++) {
		sig_size += 8;
		sig_size += (ekb->siglist[i].sig_size + 3) / 4 * 4;
	}
	advset32(&dest, sig_size);
	advmemmove(&dest, ekb->ver_chck_val, 24);
	advmemmove(&dest, ekb->tag, ekb->tag_size);
	advmemset(&dest, 0, ekb->tag_size % 4 ? 4 - ekb->tag_size % 4 : 0);
	advmemmove(&dest, ekb->key, ekb->key_size);
	advmemset(&dest, 0, ekb->key_size % 4 ? 4 - ekb->key_size % 4 : 0);
	advset32(&dest, ekb->n_sig);
	for (i = 0; i < ekb->n_sig; i++) {
		advset32(&dest, ekb->siglist[i].sig_size + 8);
		advset32(&dest, ekb->siglist[i].algo_id);
		advmemmove(&dest, ekb->siglist[i].sig, ekb->siglist[i].sig_size);
		pad = ekb->siglist[i].sig_size % 4;
		pad = pad ? 4 - pad : 0;
		if (pad != 0) {
			advmemset(&dest, 0, pad);
		}
	}
}

/* Reads the EKB from its "ekbl" atom. */
mqt_ret_t setMqtEKB(u_int8_t *atom, EKBCore *ekb)
{
	u_int32_t i;

	atom += 12;
	ekb->version = advget32(&atom);
	ekb->tag_size = advget32(&atom);
	ekb->key_size = advget32(&atom);
	atom += 4;
	memmove(ekb->ver_chck_val, atom, 24);
	atom += 24;
	ekb->tag = malloc(ekb->tag_size);
	if (ekb->tag == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	memmove(ekb->tag, atom, ekb->tag_size);
	atom += (ekb->tag_size + 3) / 4 * 4;
	ekb->key = malloc(ekb->key_size);
	if (ekb->key == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	memmove(ekb->key, atom, ekb->key_size);
	atom += (ekb->key_size + 3) / 4 * 4;
	ekb->n_sig = advget32(&atom);
	ekb->siglist = malloc(ekb->n_sig * sizeof(EKBSigCore));
	if (ekb->siglist == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	for (i = 0; i < ekb->n_sig; i++) {
		ekb->siglist[i].sig_size = advget32(&atom) - 8;
		ekb->siglist[i].algo_id = advget32(&atom);
		ekb->siglist[i].sig = malloc(ekb->siglist[i].sig_size);
		if (ekb->siglist[i].sig == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
		memmove(ekb->siglist[i].sig, atom, ekb->siglist[i].sig_size);
		atom += (ekb->siglist[i].sig_size + 3) / 4 * 4;
	}
	return MQT_RET_OK;
}

/* Reads the EKB from the form of the memory stick. */
mqt_ret_t setMsaEKB(u_int8_t *data, EKBCore *ekb)
{
	u_int32_t i;
	u_int32_t tag_size;
	u_int8_t *tag;

	ekb->version = advget32(&data);
	data += 4;
	memmove(ekb->ver_chck_val, data, 24);
	data += 24;
	tag_size = advget32(&data);
	ekb->key_size = advget32(&data);
	data += 4;
	ekb->tag = malloc(tag_size);
	if (ekb->tag == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	memmove(ekb->tag, data, tag_size);
	data += tag_size;
	ekb->key = malloc(ekb->key_size);
	if (ekb->key == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	memmove(ekb->key, data, ekb->key_size);
	data += ekb->key_size;
	/* The tag was read with its padding: only its real size is kept. */
	ekb->tag_size = advget32(&data);
	tag = ekb->tag;
	ekb->tag = realloc(tag, ekb->tag_size);
	if (ekb->tag == NULL) {
		free(tag);
		return MQT_RET_MALLOC_FAILED;
	}
	ekb->n_sig = advget8(&data);
	data += 3;
	ekb->siglist = malloc(ekb->n_sig * sizeof(EKBSigCore));
	if (ekb->siglist == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	for (i = 0; i < ekb->n_sig; i++) {
		ekb->siglist[i].algo_id = advget8(&data);
		data += 1;
		ekb->siglist[i].sig_size = advget16(&data);
		ekb->siglist[i].sig = malloc(ekb->siglist[i].sig_size);
		if (ekb->siglist[i].sig == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
		memmove(ekb->siglist[i].sig, data, ekb->siglist[i].sig_size);
		data += (ekb->siglist[i].sig_size + 3) / 4 * 4;
	}
	return MQT_RET_OK;
}

/* Reads the EKB from ASN.1, from its version on. */
mqt_ret_t setAsnEKB(u_int8_t *data, EKBCore *ekb)
{
	u_char type;
	u_int32_t size;
	u_int32_t remain;
	u_int32_t n;
	EKBSigCore *siglist;

	advgetAsnTypeAndSize(&data, &type, &size);
	ekb->version = getAsnInt(data, size);
	data += size;

	/* The version check value and the signatures. */
	advgetAsnTypeAndSize(&data, &type, &size);
	remain = size;
	remain -= advgetAsnTypeAndSize(&data, &type, &size);
	if (size != 24) {
		return MQT_RET_MALFORMED_INPUT;
	}
	bytencpy(ekb->ver_chck_val, data, 24);
	ekb->siglist = NULL;
	remain -= size;
	data += size;
	remain -= advgetAsnTypeAndSize(&data, &type, &size);
	n = 0;
	while (remain != 0) {
		remain -= advgetAsnTypeAndSize(&data, &type, &size);
		siglist = ekb->siglist;
		ekb->siglist = realloc(siglist, (n + 1) * sizeof(EKBSigCore));
		if (ekb->siglist == NULL) {
			free(siglist);
			return MQT_RET_MALLOC_FAILED;
		}
		remain -= advgetAsnTypeAndSize(&data, &type, &size);
		ekb->siglist[n].algo_id = getAsnInt(data, size);
		remain -= size;
		data += size;
		remain -= advgetAsnTypeAndSize(&data, &type, &size);
		ekb->siglist[n].sig_size = size;
		ekb->siglist[n].sig = malloc(size);
		if (ekb->siglist[n].sig == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
		memmove(ekb->siglist[n].sig, data, size);
		remain -= size;
		data += size;
		n++;
	}
	ekb->n_sig = n;

	/* The size of the tag, then the tag and the key. */
	advgetAsnTypeAndSize(&data, &type, &size);
	data += size;
	advgetAsnTypeAndSize(&data, &type, &size);
	ekb->tag_size = size;
	ekb->tag = malloc(ekb->tag_size);
	if (ekb->tag == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	memmove(ekb->tag, data, ekb->tag_size);
	data += ekb->tag_size;
	advgetAsnTypeAndSize(&data, &type, &size);
	ekb->key_size = size;
	ekb->key = malloc(ekb->key_size);
	if (ekb->key == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	memmove(ekb->key, data, ekb->key_size);
	data += ekb->key_size;
	return MQT_RET_OK;
}

/* Builds the "ekbl" atom of the EKB in memory; its parts are allocated, freeEKBAtom() releases them. */
mqt_ret_t getMqtEKBAtom(EKBCore *ekb, MqtEKBAtom *atom)
{
	u_int32_t i;
	u_int32_t sig_size;
	u_int32_t pad;

	atom->size = getMqtEKBSize(ekb);
	atom->type = MQT_TYPE_EKBL;
	atom->Version = 0;
	mqtSetFlags(atom->Flags, 0, 0, 0);
	atom->EKBVersion = ekb->version;
	atom->TagSize = ekb->tag_size;
	atom->KeySize = ekb->key_size;
	sig_size = 0;
	for (i = 0; i < ekb->n_sig; i++) {
		sig_size += 8;
		sig_size += (ekb->siglist[i].sig_size + 3) / 4 * 4;
	}
	atom->SigSize = sig_size;
	memmove(atom->VersionCheckValue, ekb->ver_chck_val, 24);
	atom->tag = malloc((atom->TagSize + 3) / 4 * 4);
	if (atom->tag == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	memmove(atom->tag, ekb->tag, atom->TagSize);
	pad = atom->TagSize % 4 ? 4 - atom->TagSize % 4 : 0;
	if (pad != 0) {
		memset(atom->tag + atom->TagSize, 0, pad);
	}
	atom->key = malloc((atom->KeySize + 3) / 4 * 4);
	if (atom->key == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	memmove(atom->key, ekb->key, atom->KeySize);
	pad = atom->KeySize % 4 ? 4 - atom->KeySize % 4 : 0;
	if (pad != 0) {
		memset(atom->key + atom->KeySize, 0, pad);
	}
	atom->NumberOfSigEnt = ekb->n_sig;
	atom->SigEntList = malloc(atom->NumberOfSigEnt * sizeof(EKBSigEnt));
	if (atom->SigEntList == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	for (i = 0; i < atom->NumberOfSigEnt; i++) {
		atom->SigEntList[i].EntrySize = ekb->siglist[i].sig_size + 8;
		atom->SigEntList[i].AlgoID = ekb->siglist[i].algo_id;
		atom->SigEntList[i].SigData = malloc((ekb->siglist[i].sig_size + 3) / 4 * 4);
		if (atom->SigEntList[i].SigData == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
		memmove(atom->SigEntList[i].SigData, ekb->siglist[i].sig, ekb->siglist[i].sig_size);
		pad = ekb->siglist[i].sig_size % 4 ? 4 - ekb->siglist[i].sig_size % 4 : 0;
		if (pad != 0) {
			memset(atom->SigEntList[i].SigData + ekb->siglist[i].sig_size, 0, pad);
		}
	}
	return MQT_RET_OK;
}

void freeEKBAtom(MqtEKBAtom *atom)
{
	u_int32_t i;

	free(atom->tag);
	free(atom->key);
	for (i = 0; i < atom->NumberOfSigEnt; i++) {
		free(atom->SigEntList[i].SigData);
	}
	free(atom->SigEntList);
}
