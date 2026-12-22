/*
 * The atom functions of the QT library's composer. The mqtAbstract* functions read an atom with the readers of
 * mqtinf_p.c, mqtShow* print it, mqtCalcSize* set the size of the atom of a package from its contents, mqtWrite*
 * write it with the writers of mqt_common.c (to the file fd, or to *buf_p) and mqtDel* free it.
 */
#include <sys/types.h>
#include <stdlib.h>
#include <unistd.h>

#include "mqtinf_c.h"
#include "mqtext_comp/mqtext_c.h"
#include "common/mqt_common.h"
#include "common/mqt_sys.h"

/* The most bytes copied at a time. */
#define MQT_COPY_UNIT 1024

mqt_ret_t mqtAbstractMovieHeaderAtom(int fd, u_int64_t offset, void *data)
{
	return mqtFGetMovieHeaderAtom(fd, data);
}

void mqtShowMovieHeaderAtom(void *data)
{
	mqtPrintMovieHeaderAtom(data);
}

void mqtCalcSizeMovieHeaderAtom(MqtAtomPackage *ap)
{
	ap->atom->size = 108;
}

mqt_ret_t mqtWriteMovieHeaderAtom(int fd, u_char **buf_p, void *data)
{
	MqtMovieHeaderAtom *atom = data;
	MqtMovieHeader *mvhd = &atom->MovieHeader;
	u_int32_t i, j;

	mqtWriteUInt32(fd, buf_p, atom->AtomSize);
	mqtWriteUInt32(fd, buf_p, atom->AtomType);
	mqtWriteUInt8(fd, buf_p, mvhd->Version);
	mqtWriteNBytes(fd, buf_p, mvhd->Flags, 3);
	mqtWriteUInt32(fd, buf_p, mvhd->CreationTime);
	mqtWriteUInt32(fd, buf_p, mvhd->ModificationTime);
	mqtWriteUInt32(fd, buf_p, mvhd->TimeScale);
	mqtWriteUInt32(fd, buf_p, mvhd->Duration);
	mqtWriteFixed(fd, buf_p, mvhd->PreferedRate);
	mqtWriteUInt16(fd, buf_p, mvhd->PreferedVolume);
	mqtWriteNBytes(fd, buf_p, mvhd->Reserved, 10);
	for (i = 0; i < 3; i++) {
		for (j = 0; j < 3; j++) {
			mqtWriteFixed(fd, buf_p, mvhd->Matrix[i][j]);
		}
	}
	mqtWriteUInt32(fd, buf_p, mvhd->PreviewTime);
	mqtWriteUInt32(fd, buf_p, mvhd->PreviewDuration);
	mqtWriteUInt32(fd, buf_p, mvhd->PosterTime);
	mqtWriteUInt32(fd, buf_p, mvhd->SelectionTime);
	mqtWriteUInt32(fd, buf_p, mvhd->SelectionDuration);
	mqtWriteUInt32(fd, buf_p, mvhd->CurrentTime);
	mqtWriteUInt32(fd, buf_p, mvhd->NextTrackID);
	return MQT_RET_OK;
}

void mqtDelMovieHeaderAtom(void *data)
{
	free(data);
}

mqt_ret_t mqtAbstractUdtaTxtEnt(int fd, u_int64_t offset, void *data)
{
	return mqtExtractUdtaTxtEnt0(fd, data);
}

void mqtShowUdtaTxtEnt(void *data)
{
	mqtPrintUdtaTxtEnt(data);
}

/* Each string has a length and a language before it. */
void mqtCalcSizeUdtaTxtEnt(MqtAtomPackage *ap)
{
	MqtUdtaTxtEnt *ent = (MqtUdtaTxtEnt *)ap->atom;
	u_int32_t i;

	ent->size = 8;
	for (i = 0; i < ent->NumberOfEntries; i++) {
		ent->size += 4 + ent->unit[i].len;
	}
}

mqt_ret_t mqtWriteUdtaTxtEnt(int fd, u_char **buf_p, void *data)
{
	MqtUdtaTxtEnt *ent = data;
	u_int32_t i;

	mqtWriteUInt32(fd, buf_p, ent->size);
	mqtWriteUInt32(fd, buf_p, ent->type);
	for (i = 0; i < ent->NumberOfEntries; i++) {
		mqtWriteUInt16(fd, buf_p, ent->unit[i].len);
		mqtWriteUInt16(fd, buf_p, ent->unit[i].lang);
		mqtWriteNBytes(fd, buf_p, ent->unit[i].data, ent->unit[i].len);
	}
	return MQT_RET_OK;
}

void mqtDelUdtaTxtEnt(void *data)
{
	mqtFreeUdtaTxtEnt(data);
	free(data);
}

mqt_ret_t mqtAbstractUdtaContDurEnt(int fd, u_int64_t offset, void *data)
{
	return mqtExtractUdtaContDurEnt(fd, offset, 0, data);
}

void mqtShowUdtaContDurEnt(void *data)
{
	mqtPrintUdtaContDurEnt(data);
}

void mqtCalcSizeUdtaContDurEnt(MqtAtomPackage *ap)
{
	ap->atom->size = 10;
}

mqt_ret_t mqtWriteUdtaContDurEnt(int fd, u_char **buf_p, void *data)
{
	MqtUdtaContDurEnt *ent = data;

	mqtWriteUInt32(fd, buf_p, ent->size);
	mqtWriteUInt32(fd, buf_p, ent->type);
	mqtWriteUInt16(fd, buf_p, ent->ContentDuration);
	return MQT_RET_OK;
}

void mqtDelUdtaContDurEnt(void *data)
{
	free(data);
}

mqt_ret_t mqtAbstractSigSchmAtom(int fd, u_int64_t offset, void *data)
{
	return mqtReadSigSchmAtom(fd, data);
}

void mqtShowSigSchmAtom(void *data)
{
	mqtPrintSigSchmAtom(data);
}

void mqtCalcSizeSigSchmAtom(MqtAtomPackage *ap)
{
	ap->atom->size = 16;
}

mqt_ret_t mqtWriteSigSchmAtom(int fd, u_char **buf_p, void *data)
{
	MqtSigSchmAtom *atom = data;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt32(fd, buf_p, atom->SigSchmType);
	return MQT_RET_OK;
}

void mqtDelSigSchmAtom(void *data)
{
	free(data);
}

mqt_ret_t mqtAbstractSigTargetAtom(int fd, u_int64_t offset, void *data)
{
	return mqtReadSigTargetAtom(fd, data);
}

void mqtShowSigTargetAtom(void *data)
{
	mqtPrintSigTargetAtom(data);
}

/* The size is the one the atom was given. */
void mqtCalcSizeSigTargetAtom(MqtAtomPackage *ap)
{}

mqt_ret_t mqtWriteSigTargetAtom(int fd, u_char **buf_p, void *data)
{
	MqtSigTargetAtom *atom = data;
	u_int32_t i;
	u_int32_t n;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt32(fd, buf_p, atom->TargetSubtype);
	n = (atom->size - 16) / 4;
	for (i = 0; i < n; i++) {
		mqtWriteUInt32(fd, buf_p, atom->TargetEntryList[i]);
	}
	return MQT_RET_OK;
}

void mqtDelSigTargetAtom(void *data)
{
	mqtFreeSigTargetAtom(data);
	free(data);
}

mqt_ret_t mqtAbstractSignerAtom(int fd, u_int64_t offset, void *data)
{
	return mqtReadSignerAtom(fd, data);
}

void mqtShowSignerAtom(void *data)
{
	mqtPrintSignerAtom(data);
}

/* The size is the one the atom was given. */
void mqtCalcSizeSignerAtom(MqtAtomPackage *ap)
{}

mqt_ret_t mqtWriteSignerAtom(int fd, u_char **buf_p, void *data)
{
	MqtSignerAtom *atom = data;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteNBytes(fd, buf_p, atom->Data, 8);
	return MQT_RET_OK;
}

void mqtDelSignerAtom(void *data)
{
	free(data);
}

mqt_ret_t mqtAbstractDigitSigAtom(int fd, u_int64_t offset, void *data)
{
	return mqtReadDigitSigAtom(fd, data);
}

void mqtShowDigitSigAtom(void *data)
{
	mqtPrintDigitSigAtom(data);
}

/* The size is the one the atom was given. */
void mqtCalcSizeDigitSigAtom(MqtAtomPackage *ap)
{}

mqt_ret_t mqtWriteDigitSigAtom(int fd, u_char **buf_p, void *data)
{
	MqtDigitSigAtom *atom = data;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt32(fd, buf_p, atom->AlgorithmID);
	mqtWriteNBytes(fd, buf_p, atom->SigData, atom->size - 16);
	return MQT_RET_OK;
}

void mqtDelDigitSigAtom(void *data)
{
	mqtFreeDigitSigAtom(data);
	free(data);
}

mqt_ret_t mqtAbstractTrackPropertyAtom(int fd, u_int64_t offset, void *data)
{
	return mqtExtractTrackPropertyAtom(fd, offset, data);
}

void mqtShowTrackPropertyAtom(void *data)
{
	mqtPrintTrackPropertyAtom(data);
}

void mqtCalcSizeTrackPropertyAtom(MqtAtomPackage *ap)
{
	ap->atom->size = 20;
}

mqt_ret_t mqtWriteTrackPropertyAtom(int fd, u_char **buf_p, void *data)
{
	MqtTrackPropertyAtom *atom = data;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt32(fd, buf_p, atom->PresentationType);
	mqtWriteUInt32(fd, buf_p, atom->Priority);
	return MQT_RET_OK;
}

void mqtDelTrackPropertyAtom(void *data)
{
	free(data);
}

mqt_ret_t mqtAbstractTrackHeaderAtom(int fd, u_int64_t offset, void *data)
{
	return mqtFGetTrackHeaderAtom(fd, offset, data);
}

void mqtShowTrackHeaderAtom(void *data)
{
	mqtPrintTrackHeaderAtom(data);
}

void mqtCalcSizeTrackHeaderAtom(MqtAtomPackage *ap)
{
	ap->atom->size = 92;
}

mqt_ret_t mqtWriteTrackHeaderAtom(int fd, u_char **buf_p, void *data)
{
	MqtTrackHeaderAtom *atom = data;
	u_int32_t i, j;

	mqtWriteUInt32(fd, buf_p, atom->AtomSize);
	mqtWriteUInt32(fd, buf_p, atom->AtomType);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt32(fd, buf_p, atom->CreationTime);
	mqtWriteUInt32(fd, buf_p, atom->ModificationTime);
	mqtWriteUInt32(fd, buf_p, atom->TrackID);
	mqtWriteNBytes(fd, buf_p, atom->Reserved1, 4);
	mqtWriteUInt32(fd, buf_p, atom->Duration);
	mqtWriteNBytes(fd, buf_p, atom->Reserved2, 8);
	mqtWriteUInt16(fd, buf_p, atom->Layer);
	mqtWriteUInt16(fd, buf_p, atom->AlternateGroup);
	mqtWriteUInt16(fd, buf_p, atom->Volume);
	mqtWriteNBytes(fd, buf_p, atom->Reserved3, 2);
	for (i = 0; i < 3; i++) {
		for (j = 0; j < 3; j++) {
			mqtWriteFixed(fd, buf_p, atom->Matrix[i][j]);
		}
	}
	mqtWriteFixed(fd, buf_p, atom->TrackWidth);
	mqtWriteFixed(fd, buf_p, atom->TrackHeight);
	return MQT_RET_OK;
}

void mqtDelTrackHeaderAtom(void *data)
{
	free(data);
}

mqt_ret_t mqtAbstractEditListAtom(int fd, u_int64_t offset, void *data)
{
	MqtEditListAtom *atom = data;
	u_int32_t count;
	mqt_ret_t ret;

	ret = mqtFGetEditListCount(fd, offset, &count);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	atom->EditListTable = malloc(count * sizeof(MqtEditListTable));
	if (atom->EditListTable == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	return mqtFGetEditListAtom(fd, offset, atom);
}

void mqtShowEditListAtom(void *data)
{
	mqtPrintEditListAtom(data);
}

void mqtCalcSizeEditListAtom(MqtAtomPackage *ap)
{
	MqtEditListAtom *atom = (MqtEditListAtom *)ap->atom;

	atom->AtomSize = atom->NumberOfEntries * 12 + 16;
}

mqt_ret_t mqtWriteEditListAtom(int fd, u_char **buf_p, void *data)
{
	MqtEditListAtom *atom = data;
	u_int32_t i;

	mqtWriteUInt32(fd, buf_p, atom->AtomSize);
	mqtWriteUInt32(fd, buf_p, atom->AtomType);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt32(fd, buf_p, atom->NumberOfEntries);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		mqtWriteUInt32(fd, buf_p, atom->EditListTable[i].TrackDuration);
		mqtWriteUInt32(fd, buf_p, atom->EditListTable[i].MediaTime);
		mqtWriteUInt32(fd, buf_p, atom->EditListTable[i].MediaRate);
	}
	return MQT_RET_OK;
}

void mqtDelEditListAtom(void *data)
{
	mqtFreeEditListAtom(data);
	free(data);
}

mqt_ret_t mqtAbstractMediaHeaderAtom(int fd, u_int64_t offset, void *data)
{
	return mqtFGetMediaHeaderAtom(fd, offset, data);
}

void mqtShowMediaHeaderAtom(void *data)
{
	mqtPrintMediaHeaderAtom(data);
}

void mqtCalcSizeMediaHeaderAtom(MqtAtomPackage *ap)
{
	ap->atom->size = 32;
}

mqt_ret_t mqtWriteMediaHeaderAtom(int fd, u_char **buf_p, void *data)
{
	MqtMediaHeaderAtom *atom = data;

	mqtWriteUInt32(fd, buf_p, atom->AtomSize);
	mqtWriteUInt32(fd, buf_p, atom->AtomType);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt32(fd, buf_p, atom->CreationTime);
	mqtWriteUInt32(fd, buf_p, atom->ModificationTime);
	mqtWriteUInt32(fd, buf_p, atom->TimeScale);
	mqtWriteUInt32(fd, buf_p, atom->Duration);
	mqtWriteUInt16(fd, buf_p, atom->Language);
	mqtWriteUInt16(fd, buf_p, atom->Quality);
	return MQT_RET_OK;
}

void mqtDelMediaHeaderAtom(void *data)
{
	free(data);
}

mqt_ret_t mqtAbstractMediaHandlerReferenceAtom(int fd, u_int64_t offset, void *data)
{
	return mqtFGetHandlerReferenceAtom(fd, offset, data, MQT_HDLR_MEDIA);
}

mqt_ret_t mqtAbstractDataHandlerReferenceAtom(int fd, u_int64_t offset, void *data)
{
	return mqtFGetHandlerReferenceAtom(fd, offset, data, MQT_HDLR_DATA);
}

void mqtShowHandlerReferenceAtom(void *data)
{
	mqtPrintHandlerReferenceAtom(data);
}

/* The component name is written as a Pascal string. */
void mqtCalcSizeHandlerReferenceAtom(MqtAtomPackage *ap)
{
	MqtHandlerReferenceAtom *atom = (MqtHandlerReferenceAtom *)ap->atom;

	atom->AtomSize = atom->ComponentName[0] + 33;
}

mqt_ret_t mqtWriteHandlerReferenceAtom(int fd, u_char **buf_p, void *data)
{
	MqtHandlerReferenceAtom *atom = data;

	mqtWriteUInt32(fd, buf_p, atom->AtomSize);
	mqtWriteUInt32(fd, buf_p, atom->AtomType);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteNBytes(fd, buf_p, atom->ComponentType, 4);
	mqtWriteNBytes(fd, buf_p, atom->ComponentSubType, 4);
	mqtWriteNBytes(fd, buf_p, atom->ComponentManufacturer, 4);
	mqtWriteUInt32(fd, buf_p, atom->ComponentFlags);
	mqtWriteUInt32(fd, buf_p, atom->ComponentFlagsMask);
	mqtWriteStr255(fd, buf_p, atom->ComponentName);
	return MQT_RET_OK;
}

void mqtDelHandlerReferenceAtom(void *data)
{
	free(data);
}

mqt_ret_t mqtAbstractVideoMediaInformationHeaderAtom(int fd, u_int64_t offset, void *data)
{
	return mqtFGetVideoMediaInformationHeaderAtom(fd, offset, data);
}

void mqtShowVideoMediaInformationHeaderAtom(void *data)
{
	mqtPrintVideoMediaInformationHeaderAtom(data);
}

void mqtCalcSizeVideoMediaInformationHeaderAtom(MqtAtomPackage *ap)
{
	ap->atom->size = 20;
}

mqt_ret_t mqtWriteVideoMediaInformationHeaderAtom(int fd, u_char **buf_p, void *data)
{
	MqtVideoMediaInformationHeaderAtom *atom = data;

	mqtWriteUInt32(fd, buf_p, atom->AtomSize);
	mqtWriteUInt32(fd, buf_p, atom->AtomType);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt16(fd, buf_p, atom->GraphicsMode);
	mqtWriteUInt16(fd, buf_p, atom->Opcolor.r);
	mqtWriteUInt16(fd, buf_p, atom->Opcolor.g);
	mqtWriteUInt16(fd, buf_p, atom->Opcolor.b);
	return MQT_RET_OK;
}

void mqtDelVideoMediaInformationHeaderAtom(void *data)
{
	free(data);
}

mqt_ret_t mqtAbstractSoundMediaInformationHeaderAtom(int fd, u_int64_t offset, void *data)
{
	return mqtFGetSoundMediaInformationHeaderAtom(fd, offset, data);
}

void mqtShowSoundMediaInformationHeaderAtom(void *data)
{
	mqtPrintSoundMediaInformationHeaderAtom(data);
}

void mqtCalcSizeSoundMediaInformationHeaderAtom(MqtAtomPackage *ap)
{
	ap->atom->size = 16;
}

mqt_ret_t mqtWriteSoundMediaInformationHeaderAtom(int fd, u_char **buf_p, void *data)
{
	MqtSoundMediaInformationHeaderAtom *atom = data;

	mqtWriteUInt32(fd, buf_p, atom->AtomSize);
	mqtWriteUInt32(fd, buf_p, atom->AtomType);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt16(fd, buf_p, atom->Balance);
	mqtWriteNBytes(fd, buf_p, atom->Reserved, 2);
	return MQT_RET_OK;
}

void mqtDelSoundMediaInformationHeaderAtom(void *data)
{
	free(data);
}

mqt_ret_t mqtAbstractBaseMediaInfoAtom(int fd, u_int64_t offset, void *data)
{
	return mqtFGetBaseMediaInfoAtom(fd, offset, data);
}

void mqtShowBaseMediaInfoAtom(void *data)
{
	mqtPrintBaseMediaInfoAtom(data);
}

void mqtCalcSizeBaseMediaInfoAtom(MqtAtomPackage *ap)
{
	ap->atom->size = 24;
}

mqt_ret_t mqtWriteBaseMediaInfoAtom(int fd, u_char **buf_p, void *data)
{
	MqtBaseMediaInfoAtom *atom = data;

	mqtWriteUInt32(fd, buf_p, atom->AtomSize);
	mqtWriteUInt32(fd, buf_p, atom->AtomType);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt16(fd, buf_p, atom->GraphicsMode);
	mqtWriteUInt16(fd, buf_p, atom->Opcolor.r);
	mqtWriteUInt16(fd, buf_p, atom->Opcolor.g);
	mqtWriteUInt16(fd, buf_p, atom->Opcolor.b);
	mqtWriteUInt16(fd, buf_p, atom->Balance);
	mqtWriteNBytes(fd, buf_p, atom->Reserved, 2);
	return MQT_RET_OK;
}

void mqtDelBaseMediaInfoAtom(void *data)
{
	free(data);
}

mqt_ret_t mqtAbstractTextAtom(int fd, u_int64_t offset, void *data)
{
	return mqtFGetTextAtom(fd, offset, data);
}

void mqtShowTextAtom(void *data)
{
	mqtPrintTextAtom(data);
}

void mqtCalcSizeTextAtom(MqtAtomPackage *ap)
{
	ap->atom->size = 44;
}

mqt_ret_t mqtWriteTextAtom(int fd, u_char **buf_p, void *data)
{
	MqtTextAtom *atom = data;
	u_int32_t i, j;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	for (i = 0; i < 3; i++) {
		for (j = 0; j < 3; j++) {
			mqtWriteFixed(fd, buf_p, atom->Matrix[i][j]);
		}
	}
	return MQT_RET_OK;
}

void mqtDelTextAtom(void *data)
{
	free(data);
}

/* Reads each entry after a look at its header, from where the one before it ends. */
mqt_ret_t mqtAbstractDataReferenceAtom(int fd, u_int64_t offset, void *data)
{
	MqtDataReferenceAtom *atom = data;
	MqtDataReferenceHeader drh;
	u_int64_t pos;
	u_int32_t i;
	mqt_ret_t ret;

	ret = mqtFGetDataReferenceAtomHeader(fd, offset, atom);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	atom->DataReference = malloc(atom->NumberOfEntries * sizeof(MqtDataReference));
	if (atom->DataReference == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	for (i = 0; i < atom->NumberOfEntries; i++) {
		pos = lseek(fd, 0, SEEK_CUR);
		mqtFGetDataReferenceHeader(fd, &drh);
		lseek(fd, pos, SEEK_SET);
		ret = mqtFGetDataReferenceBody(fd, &atom->DataReference[i], drh.Type);
		if (ret != MQT_RET_OK) {
			return ret;
		}
	}
	return MQT_RET_OK;
}

void mqtShowDataReferenceAtom(void *data)
{
	mqtPrintDataReferenceAtom(data);
}

void mqtCalcSizeDataReferenceAtom(MqtAtomPackage *ap)
{
	MqtDataReferenceAtom *atom = (MqtDataReferenceAtom *)ap->atom;
	u_int32_t i;

	atom->AtomSize = 16;
	for (i = 0; i < atom->NumberOfEntries; i++) {
		atom->AtomSize += atom->DataReference[i].drh.Size;
	}
}

mqt_ret_t mqtWriteDataReferenceAtom(int fd, u_char **buf_p, void *data)
{
	MqtDataReferenceAtom *atom = data;
	MqtDataReference *dr;
	u_int32_t i;

	mqtWriteUInt32(fd, buf_p, atom->AtomSize);
	mqtWriteUInt32(fd, buf_p, atom->AtomType);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt32(fd, buf_p, atom->NumberOfEntries);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		dr = &atom->DataReference[i];
		mqtWriteUInt32(fd, buf_p, dr->drh.Size);
		mqtWriteUInt32(fd, buf_p, dr->drh.Type);
		mqtWriteUInt8(fd, buf_p, dr->drh.Version);
		mqtWriteNBytes(fd, buf_p, dr->drh.Flags, 3);
		if (dr->drh.Type != MQT_TYPE_ALIS && dr->drh.Type != MQT_TYPE_RSRC && dr->drh.Type != MQT_TYPE_URL) {
			dmsg("ERROR:mqtWriteDataReferenceAtom():invalid or not supported data reference type\n");
			return MQT_RET_MALFORMED_ATOM_TYPE;
		}
	}
	return MQT_RET_OK;
}

void mqtDelDataReferenceAtom(void *data)
{
	mqtFreeDataReferenceAtom(data);
	free(data);
}

/* Reads each entry after a look at its header, from where the one before it ends. */
mqt_ret_t mqtAbstractSampleDescriptionAtom(int fd, u_int64_t offset, void *data)
{
	MqtSampleDescriptionAtom *atom = data;
	MqtSampleDescriptionHeader sdh;
	u_int64_t pos;
	u_int32_t i;
	mqt_ret_t ret;

	ret = mqtFGetSampleDescriptionAtomHeader(fd, offset, atom);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	atom->SampleDescriptionTable = malloc(atom->NumberOfEntries * sizeof(MqtSampleDescriptionTable));
	if (atom->SampleDescriptionTable == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	for (i = 0; i < atom->NumberOfEntries; i++) {
		pos = lseek(fd, 0, SEEK_CUR);
		mqtFGetSampleDescriptionHeader(fd, &sdh);
		lseek(fd, pos, SEEK_SET);
		ret = mqtFGetSampleDescriptionBody(fd, &atom->SampleDescriptionTable[i], sdh.DataFormat);
		if (ret != MQT_RET_OK) {
			return ret;
		}
	}
	return MQT_RET_OK;
}

void mqtShowSampleDescriptionAtom(void *data)
{
	mqtPrintSampleDescriptionAtom(data);
}

void mqtCalcSizeSampleDescriptionAtom(MqtAtomPackage *ap)
{
	MqtSampleDescriptionAtom *atom = (MqtSampleDescriptionAtom *)ap->atom;
	u_int32_t i;

	atom->AtomSize = 16;
	for (i = 0; i < atom->NumberOfEntries; i++) {
		atom->AtomSize += atom->SampleDescriptionTable[i].sdh.DescSize;
	}
}

mqt_ret_t mqtWritePixAspRatioAtom(int fd, u_char **buf_p, void *data)
{
	MqtPixAspRatioAtom *atom = data;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	mqtWriteUInt32(fd, buf_p, atom->hSpacing);
	mqtWriteUInt32(fd, buf_p, atom->vSpacing);
	return MQT_RET_OK;
}

static void mqtWriteColor(int fd, u_char **buf_p, MqtOpColor *color)
{
	mqtWriteUInt16(fd, buf_p, color->r);
	mqtWriteUInt16(fd, buf_p, color->g);
	mqtWriteUInt16(fd, buf_p, color->b);
}

static void mqtWriteRect(int fd, u_char **buf_p, MqtRect *rect)
{
	mqtWriteUInt16(fd, buf_p, rect->top);
	mqtWriteUInt16(fd, buf_p, rect->left);
	mqtWriteUInt16(fd, buf_p, rect->bottom);
	mqtWriteUInt16(fd, buf_p, rect->right);
}

static void mqtWriteScrpSTElement(int fd, u_char **buf_p, MqtScrpSTElement *style)
{
	mqtWriteUInt32(fd, buf_p, style->ScrpStartChar);
	mqtWriteUInt16(fd, buf_p, style->ScrpHeight);
	mqtWriteUInt16(fd, buf_p, style->ScrpAscent);
	mqtWriteUInt16(fd, buf_p, style->ScrpFont);
	mqtWriteUInt8(fd, buf_p, style->ScrpFace);
	mqtWriteUInt8(fd, buf_p, style->TxFlags);
	mqtWriteUInt16(fd, buf_p, style->ScrpSize);
	mqtWriteColor(fd, buf_p, &style->ScrpColor);
}

/*
 * Writes each sample description by the kind of media its data format says, with the extensions of a sound or video
 * description; any other format is an error.
 */
mqt_ret_t mqtWriteSampleDescriptionAtom(int fd, u_char **buf_p, void *data)
{
	MqtSampleDescriptionAtom *atom = data;
	MqtSampleDescriptionTable *sd;
	u_int32_t format;
	u_int32_t i, j;
	mqt_ret_t ret;

	mqtWriteUInt32(fd, buf_p, atom->AtomSize);
	mqtWriteUInt32(fd, buf_p, atom->AtomType);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt32(fd, buf_p, atom->NumberOfEntries);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		sd = &atom->SampleDescriptionTable[i];
		mqtWriteUInt32(fd, buf_p, sd->sdh.DescSize);
		mqtWriteUInt32(fd, buf_p, sd->sdh.DataFormat);
		mqtWriteUInt32(fd, buf_p, sd->sdh.Reserved1);
		mqtWriteUInt16(fd, buf_p, sd->sdh.Reserved2);
		mqtWriteUInt16(fd, buf_p, sd->sdh.DataRefIndex);
		format = sd->sdh.DataFormat;
		if (format == MQT_TYPE_ATR3 || format == MQT_TYPE_EAT3 || format == MQT_TYPE_DRMA
		    || format == MQT_TYPE_MP4A || format == MQT_TYPE_AT3) {
			mqtWriteUInt16(fd, buf_p, sd->sdv1.desc.version);
			mqtWriteUInt16(fd, buf_p, sd->sdv1.desc.revlevel);
			mqtWriteUInt32(fd, buf_p, sd->sdv1.desc.vendor);
			mqtWriteUInt16(fd, buf_p, sd->sdv1.desc.numChannels);
			mqtWriteUInt16(fd, buf_p, sd->sdv1.desc.sampleSize);
			mqtWriteUInt16(fd, buf_p, sd->sdv1.desc.compressionID);
			mqtWriteUInt16(fd, buf_p, sd->sdv1.desc.packetSize);
			mqtWriteFixed(fd, buf_p, sd->sdv1.desc.sampleRate);
			mqtWriteUInt32(fd, buf_p, sd->sdv1.samplesPerPacket);
			mqtWriteUInt32(fd, buf_p, sd->sdv1.bytesPerPacket);
			mqtWriteUInt32(fd, buf_p, sd->sdv1.bytesPerFrame);
			mqtWriteUInt32(fd, buf_p, sd->sdv1.bytesPerSample);
			for (j = 0; j < sd->sdv1.NumberOfExtEntries; j++) {
				if (sd->sdv1.sdex[j].base.type == MQT_TYPE_WAVE) {
					ret = mqtWriteDecompParamsAtom(fd, buf_p, &sd->sdv1.sdex[j],
					    sd->sdh.DataFormat == MQT_TYPE_DRMA);
				} else {
					ret = MQT_RET_OK;
				}
				if (ret != MQT_RET_OK) {
					return ret;
				}
			}
		} else if (format == MQT_TYPE_MP4V_UPPER || format == MQT_TYPE_EM4V || format == MQT_TYPE_JPEG
		    || format == MQT_TYPE_DRMV || format == MQT_TYPE_MP4V) {
			mqtWriteUInt16(fd, buf_p, sd->vide.Version);
			mqtWriteUInt16(fd, buf_p, sd->vide.RevisionLevel);
			mqtWriteUInt32(fd, buf_p, sd->vide.Vendor);
			mqtWriteUInt32(fd, buf_p, sd->vide.TemporalQuality);
			mqtWriteUInt32(fd, buf_p, sd->vide.SpatialQuality);
			mqtWriteUInt16(fd, buf_p, sd->vide.Width);
			mqtWriteUInt16(fd, buf_p, sd->vide.Height);
			mqtWriteFixed(fd, buf_p, sd->vide.HorizontalResolution);
			mqtWriteFixed(fd, buf_p, sd->vide.VerticalResolution);
			mqtWriteUInt32(fd, buf_p, sd->vide.DataSize);
			mqtWriteUInt16(fd, buf_p, sd->vide.FrameCount);
			mqtWriteNBytes(fd, buf_p, sd->vide.CompressorName, 32);
			mqtWriteUInt16(fd, buf_p, sd->vide.Depth);
			mqtWriteUInt16(fd, buf_p, sd->vide.ColorTableID);
			for (j = 0; j < sd->vide.NumberOfExtEntries; j++) {
				if (sd->vide.sdex[j].base.type == MQT_TYPE_FRMA) {
					ret = mqtWriteAudioFormatAtom(fd, buf_p, &sd->vide.sdex[j]);
				} else if (sd->vide.sdex[j].base.type == MQT_TYPE_ESDS) {
					ret = mqtWriteESDescAtom(fd, buf_p, &sd->vide.sdex[j]);
				} else if (sd->vide.sdex[j].base.type == MQT_TYPE_SINF) {
					ret = mqtWriteSecInfoDescAtom(fd, buf_p, &sd->vide.sdex[j]);
				} else if (sd->vide.sdex[j].base.type == MQT_TYPE_PASP) {
					ret = mqtWritePixAspRatioAtom(fd, buf_p, &sd->vide.sdex[j]);
				} else {
					ret = MQT_RET_OK;
				}
				if (ret != MQT_RET_OK) {
					return ret;
				}
			}
		} else if (format == MQT_TYPE_TEXT) {
			mqtWriteUInt32(fd, buf_p, sd->text.DisplayFlags);
			mqtWriteUInt32(fd, buf_p, sd->text.TextJustification);
			mqtWriteColor(fd, buf_p, &sd->text.BGColor);
			mqtWriteRect(fd, buf_p, &sd->text.DefaultTextBox);
			mqtWriteScrpSTElement(fd, buf_p, &sd->text.DefaultStyle);
			mqtWriteStr255(fd, buf_p, sd->text.DefaultFontName);
		} else if (format == MQT_TYPE_RTP) {
			mqtWriteUInt16(fd, buf_p, sd->hint.Version);
			mqtWriteUInt16(fd, buf_p, sd->hint.LastCompatiVersion);
			mqtWriteUInt32(fd, buf_p, sd->hint.MaxPacketSize);
			mqtWriteNBytes(fd, buf_p, sd->hint.AddDataTable, sd->hint.AddDataSize);
		} else {
			dmsg("ERROR:mqtWriteSampleDescriptionAtom():invalid or not supported data format\n");
			return MQT_RET_MALFORMED_ATOM_TYPE;
		}
	}
	return MQT_RET_OK;
}

void mqtDelSampleDescriptionAtom(void *data)
{
	mqtFreeSampleDescriptionAtom(data);
	free(data);
}

mqt_ret_t mqtAbstractTimeToSampleAtom(int fd, u_int64_t offset, void *data)
{
	MqtTimeToSampleAtom *atom = data;
	u_int32_t count;
	mqt_ret_t ret;

	ret = mqtFGetTimeToSampleCount(fd, offset, &count);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	atom->TimeToSampleTable = malloc(count * sizeof(MqtTimeToSampleTable));
	if (atom->TimeToSampleTable == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	return mqtFGetTimeToSampleAtom(fd, offset, atom);
}

void mqtShowTimeToSampleAtom(void *data)
{
	mqtPrintTimeToSampleAtom(data);
}

void mqtCalcSizeTimeToSampleAtom(MqtAtomPackage *ap)
{
	MqtTimeToSampleAtom *atom = (MqtTimeToSampleAtom *)ap->atom;

	atom->AtomSize = atom->NumberOfEntries * 8 + 16;
}

mqt_ret_t mqtWriteTimeToSampleAtom(int fd, u_char **buf_p, void *data)
{
	MqtTimeToSampleAtom *atom = data;
	MqtTimeToSampleTable *ent;
	u_int32_t i;

	mqtWriteUInt32(fd, buf_p, atom->AtomSize);
	mqtWriteUInt32(fd, buf_p, atom->AtomType);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt32(fd, buf_p, atom->NumberOfEntries);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		ent = &atom->TimeToSampleTable[i];
		mqtWriteUInt32(fd, buf_p, ent->SampleCount);
		mqtWriteUInt32(fd, buf_p, ent->SampleDuration);
	}
	return MQT_RET_OK;
}

void mqtDelTimeToSampleAtom(void *data)
{
	mqtFreeTimeToSampleAtom(data);
	free(data);
}

mqt_ret_t mqtAbstractSyncSampleAtom(int fd, u_int64_t offset, void *data)
{
	MqtSyncSampleAtom *atom = data;
	u_int32_t count;
	mqt_ret_t ret;

	ret = mqtFGetSyncSampleCount(fd, offset, &count);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	atom->SyncSampleTable = malloc(count * sizeof(u_int32_t));
	if (atom->SyncSampleTable == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	return mqtFGetSyncSampleAtom(fd, offset, atom);
}

void mqtShowSyncSampleAtom(void *data)
{
	mqtPrintSyncSampleAtom(data);
}

void mqtCalcSizeSyncSampleAtom(MqtAtomPackage *ap)
{
	MqtSyncSampleAtom *atom = (MqtSyncSampleAtom *)ap->atom;

	atom->AtomSize = atom->NumberOfEntries * 4 + 16;
}

mqt_ret_t mqtWriteSyncSampleAtom(int fd, u_char **buf_p, void *data)
{
	MqtSyncSampleAtom *atom = data;
	u_int32_t i;

	mqtWriteUInt32(fd, buf_p, atom->AtomSize);
	mqtWriteUInt32(fd, buf_p, atom->AtomType);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt32(fd, buf_p, atom->NumberOfEntries);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		mqtWriteUInt32(fd, buf_p, atom->SyncSampleTable[i]);
	}
	return MQT_RET_OK;
}

void mqtDelSyncSampleAtom(void *data)
{
	mqtFreeSyncSampleAtom(data);
	free(data);
}

mqt_ret_t mqtAbstractSampleToChunkAtom(int fd, u_int64_t offset, void *data)
{
	MqtSampleToChunkAtom *atom = data;
	u_int32_t count;
	mqt_ret_t ret;

	ret = mqtFGetSampleToChunkCount(fd, offset, &count);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	atom->SampleToChunkTable = malloc(count * sizeof(MqtSampleToChunkTable));
	if (atom->SampleToChunkTable == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	return mqtFGetSampleToChunkAtom(fd, offset, atom);
}

void mqtShowSampleToChunkAtom(void *data)
{
	mqtPrintSampleToChunkAtom(data);
}

void mqtCalcSizeSampleToChunkAtom(MqtAtomPackage *ap)
{
	MqtSampleToChunkAtom *atom = (MqtSampleToChunkAtom *)ap->atom;

	atom->AtomSize = atom->NumberOfEntries * 12 + 16;
}

mqt_ret_t mqtWriteSampleToChunkAtom(int fd, u_char **buf_p, void *data)
{
	MqtSampleToChunkAtom *atom = data;
	MqtSampleToChunkTable *ent;
	u_int32_t i;

	mqtWriteUInt32(fd, buf_p, atom->AtomSize);
	mqtWriteUInt32(fd, buf_p, atom->AtomType);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt32(fd, buf_p, atom->NumberOfEntries);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		ent = &atom->SampleToChunkTable[i];
		mqtWriteUInt32(fd, buf_p, ent->FirstChunk);
		mqtWriteUInt32(fd, buf_p, ent->SamplePerChunk);
		mqtWriteUInt32(fd, buf_p, ent->SampleDescriptionID);
	}
	return MQT_RET_OK;
}

void mqtDelSampleToChunkAtom(void *data)
{
	mqtFreeSampleToChunkAtom(data);
	free(data);
}

mqt_ret_t mqtAbstractSampleSizeAtom(int fd, u_int64_t offset, void *data)
{
	MqtSampleSizeAtom *atom = data;
	u_int32_t count;
	mqt_ret_t ret;

	ret = mqtFGetSampleSizeCount(fd, offset, &count);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	atom->SampleSizeTable = malloc(count * sizeof(u_int32_t));
	if (atom->SampleSizeTable == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	return mqtFGetSampleSizeAtom(fd, offset, atom);
}

void mqtShowSampleSizeAtom(void *data)
{
	mqtPrintSampleSizeAtom(data);
}

/* The table of sizes is written only if the samples do not all have the same size. */
void mqtCalcSizeSampleSizeAtom(MqtAtomPackage *ap)
{
	MqtSampleSizeAtom *atom = (MqtSampleSizeAtom *)ap->atom;

	atom->AtomSize = 20;
	if (atom->SampleSize == 0) {
		atom->AtomSize = atom->NumberOfEntries * 4 + 20;
	}
}

mqt_ret_t mqtWriteSampleSizeAtom(int fd, u_char **buf_p, void *data)
{
	MqtSampleSizeAtom *atom = data;
	u_int32_t i;

	mqtWriteUInt32(fd, buf_p, atom->AtomSize);
	mqtWriteUInt32(fd, buf_p, atom->AtomType);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt32(fd, buf_p, atom->SampleSize);
	mqtWriteUInt32(fd, buf_p, atom->NumberOfEntries);
	if (atom->SampleSize == 0) {
		for (i = 0; i < atom->NumberOfEntries; i++) {
			mqtWriteUInt32(fd, buf_p, atom->SampleSizeTable[i]);
		}
	}
	return MQT_RET_OK;
}

void mqtDelSampleSizeAtom(void *data)
{
	mqtFreeSampleSizeAtom(data);
	free(data);
}

mqt_ret_t mqtAbstractChunkOffsetAtom(int fd, u_int64_t offset, void *data)
{
	MqtChunkOffsetAtom *atom = data;
	u_int32_t count;
	mqt_ret_t ret;

	ret = mqtFGetChunkOffsetCount(fd, offset, &count);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	atom->ChunkOffsetTable = malloc(count * sizeof(u_int32_t));
	if (atom->ChunkOffsetTable == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	return mqtFGetChunkOffsetAtom(fd, offset, atom);
}

void mqtShowChunkOffsetAtom(void *data)
{
	mqtPrintChunkOffsetAtom(data);
}

void mqtCalcSizeChunkOffsetAtom(MqtAtomPackage *ap)
{
	MqtChunkOffsetAtom *atom = (MqtChunkOffsetAtom *)ap->atom;

	atom->AtomSize = atom->NumberOfEntries * 4 + 16;
}

mqt_ret_t mqtWriteChunkOffsetAtom(int fd, u_char **buf_p, void *data)
{
	MqtChunkOffsetAtom *atom = data;
	u_int32_t i;

	mqtWriteUInt32(fd, buf_p, atom->AtomSize);
	mqtWriteUInt32(fd, buf_p, atom->AtomType);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt32(fd, buf_p, atom->NumberOfEntries);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		mqtWriteUInt32(fd, buf_p, atom->ChunkOffsetTable[i]);
	}
	return MQT_RET_OK;
}

void mqtDelChunkOffsetAtom(void *data)
{
	mqtFreeChunkOffsetAtom(data);
	free(data);
}

mqt_ret_t mqtAbstractSDPAtom(int fd, u_int64_t offset, void *data)
{
	MqtSDPAtom *atom = data;
	u_int32_t size;
	mqt_ret_t ret;

	ret = mqtFGetSDPSize(fd, offset, &size);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	atom->data = malloc(size);
	if (atom->data == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	return mqtFGetSDPAtom(fd, offset, atom);
}

void mqtShowSDPAtom(void *data)
{
	mqtPrintSDPAtom(data);
}

/* The size is the one the atom was read with. */
void mqtCalcSizeSDPAtom(MqtAtomPackage *ap)
{}

mqt_ret_t mqtWriteSDPAtom(int fd, u_char **buf_p, void *data)
{
	MqtSDPAtom *atom = data;
	u_int8_t *p, *end;
	int n = 0;

	mqtWriteUInt32(fd, buf_p, atom->AtomSize);
	mqtWriteUInt32(fd, buf_p, atom->AtomType);
	end = atom->data + atom->AtomSize - 8;
	for (p = atom->data; p < end && n >= 0; p += n) {
		if (fd != 0) {
			n = write(fd, p, end - p > MQT_COPY_UNIT ? MQT_COPY_UNIT : end - p);
		} else {
			/* NOTE: bug: n stays 0, so a text that is not empty is copied again and again */
			bytencpy(*buf_p, p, end - p > MQT_COPY_UNIT ? MQT_COPY_UNIT : end - p);
			*buf_p += end - p > MQT_COPY_UNIT ? MQT_COPY_UNIT : end - p;
		}
	}
	if (n < 0) {
		return MQT_RET_FILE_WRITE_ERR;
	}
	return MQT_RET_OK;
}

void mqtDelSDPAtom(void *data)
{
	MqtSDPAtom *atom = data;

	if (atom != NULL) {
		free(atom->data);
	}
	free(atom);
}

mqt_ret_t mqtAbstractProfileAtom(int fd, u_int64_t offset, void *data)
{
	return mqtExtractProfileAtom(fd, data);
}

void mqtShowProfileAtom(void *data)
{
	mqtPrintProfileAtom(data);
}

void mqtCalcSizeProfileAtom(MqtAtomPackage *ap)
{
	MqtProfileAtom *atom = (MqtProfileAtom *)ap->atom;

	atom->size = atom->FeatureRecordCount * 16 + 16;
}

mqt_ret_t mqtWriteProfileAtom(int fd, u_char **buf_p, void *data)
{
	MqtProfileAtom *atom = data;
	u_int32_t i;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	mqtWriteUInt8(fd, buf_p, atom->Version);
	mqtWriteNBytes(fd, buf_p, atom->Flags, 3);
	mqtWriteUInt32(fd, buf_p, atom->FeatureRecordCount);
	for (i = 0; i < atom->FeatureRecordCount; i++) {
		mqtWriteUInt32(fd, buf_p, atom->FeatureRecordList[i].TrackID);
		mqtWriteUInt32(fd, buf_p, atom->FeatureRecordList[i].SubPartID);
		mqtWriteUInt32(fd, buf_p, atom->FeatureRecordList[i].Feature);
		mqtWriteUInt32(fd, buf_p, atom->FeatureRecordList[i].Value);
	}
	return MQT_RET_OK;
}

void mqtDelProfileAtom(void *data)
{
	mqtFreeProfileAtom(data);
	free(data);
}

mqt_ret_t mqtAbstractFileTypeCompAtom(int fd, u_int64_t offset, void *data)
{
	return mqtExtractFileTypeCompAtom(fd, data);
}

void mqtShowFileTypeCompAtom(void *data)
{
	mqtPrintFileTypeCompAtom(data);
}

void mqtCalcSizeFileTypeCompAtom(MqtAtomPackage *ap)
{
	ap->atom->size = 24;
}

mqt_ret_t mqtWriteFileTypeCompAtom(int fd, u_char **buf_p, void *data)
{
	MqtFileTypeCompAtom *atom = data;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	mqtWriteUInt32(fd, buf_p, atom->MajorBrand);
	mqtWriteUInt32(fd, buf_p, atom->MinorVersion);
	mqtWriteUInt32(fd, buf_p, atom->CompatibleBrand1);
	mqtWriteUInt32(fd, buf_p, atom->CompatibleBrand2);
	return MQT_RET_OK;
}

void mqtDelFileTypeCompAtom(void *data)
{
	free(data);
}

mqt_ret_t mqtAbstractDefaultAtom(int fd, u_int64_t offset, void *data)
{
	return mqtFGetDefaultAtom(fd, data);
}

void mqtShowDefaultAtom(void *data)
{
	mqtPrintDefaultAtom(data);
}

/* The size is the one the atom was read with. */
void mqtCalcSizeDefaultAtom(MqtAtomPackage *ap)
{}

mqt_ret_t mqtWriteDefaultAtom(int fd, u_char **buf_p, void *data)
{
	MqtDefaultAtom *atom = data;
	u_int8_t *p, *end;
	int n = 0;

	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	end = atom->data + atom->data_size;
	for (p = atom->data; p < end && n >= 0; p += n) {
		if (fd != 0) {
			n = write(fd, p, end - p > MQT_COPY_UNIT ? MQT_COPY_UNIT : end - p);
		} else {
			n = end - p > MQT_COPY_UNIT ? MQT_COPY_UNIT : end - p;
			bytencpy(*buf_p, p, n);
			*buf_p += n;
		}
	}
	if (n < 0) {
		return MQT_RET_FILE_WRITE_ERR;
	}
	return MQT_RET_OK;
}

void mqtDelDefaultAtom(void *data)
{
	MqtDefaultAtom *atom = data;

	if (atom != NULL) {
		free(atom->data);
	}
	free(atom);
}

mqt_ret_t mqtAbstractContainerAtom(int fd, u_int64_t offset, void *data)
{
	return mqtFGetContainerAtom(fd, data);
}

void mqtShowContainerAtom(void *data)
{
	mqtPrintContainerAtom(data);
}

/* The children have their sizes already. */
void mqtCalcSizeContainerAtom(MqtAtomPackage *ap)
{
	u_int32_t size;
	u_int32_t i;

	size = 8;
	for (i = 0; i < ap->n_ent; i++) {
		size += ap->ent[i]->atom->size;
	}
	ap->atom->size = size;
}

/* The root of the tree has no header. */
mqt_ret_t mqtWriteContainerAtom(int fd, u_char **buf_p, void *data)
{
	MqtBaseAtom *atom = data;

	if (atom->type == MQT_TYPE_ROOT) {
		return MQT_RET_OK;
	}
	mqtWriteUInt32(fd, buf_p, atom->size);
	mqtWriteUInt32(fd, buf_p, atom->type);
	return MQT_RET_OK;
}

void mqtDelContainerAtom(void *data)
{
	free(data);
}

mqt_ret_t mqtAbstractMediaDataAtom(int fd, u_int64_t offset, void *data)
{
	return mqtFGetMediaDataAtom(fd, data);
}

void mqtShowMediaDataAtom(void *data)
{
	mqtPrintMediaDataAtom(data);
}

/* The size is the one the atom was read with. */
void mqtCalcSizeMediaDataAtom(MqtAtomPackage *ap)
{}

/* Copies the whole atom from the file it was read from to fd; buf_p is not used. */
mqt_ret_t mqtWriteMediaDataAtom(int fd, u_char **buf_p, void *data)
{
	MqtMediaDataAtom *atom = data;
	u_char buf[MQT_COPY_UNIT];
	int src = atom->infd;
	u_int64_t rest;
	int n, written;

	dmsg("mdat->offset:%d\n", (u_int32_t)atom->offset);
	if (lseek(src, atom->offset, SEEK_SET) < 0) {
		dmsg("WARNING:mqtWriteMediaDataAtom():file access failed\n");
		return MQT_RET_OK;
	}
	if (atom->size == 1) {
		rest = ((u_int64_t)atom->atom_size_ext_upper << 32) + atom->atom_size_ext_lower;
	} else {
		rest = atom->size;
	}
	for (;;) {
		n = mqtRead(src, buf, rest < MQT_COPY_UNIT ? rest : MQT_COPY_UNIT);
		if (n == 0) {
			return MQT_RET_OK;
		}
		if (n < 0) {
			return MQT_RET_FILE_READ_ERR;
		}
		written = write(fd, buf, n);
		if (written != n) {
			return MQT_RET_FILE_WRITE_ERR;
		}
		if (rest != 0) {
			rest -= written;
		}
	}
}

void mqtDelMediaDataAtom(void *data)
{
	free(data);
}
