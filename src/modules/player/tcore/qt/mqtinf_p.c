/*
 * The atom functions of the QT library's parser. For each atom type, the mqtFGet*, mqtRead* and mqtExtract*
 * functions read the atom from the file into its structure (allocating the tables, which mqtFree* release), the
 * mqtFGet*Count functions read the number of entries of a table first, and the mqtPrint* functions dump the atom.
 */
#include <sys/types.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "mqtinf_p.h"
#include "mqtext_prs/mqtext_p.h"
#include "common/mqt_common.h"
#include "common/mqt_sys.h"

/* Prints a 16.16 fixed point value. */
#define MQT_PRINT_FIXED(f) printf("%d.%d", ((f) & 0xffff000) >> 16, (f) & 0xffff)

mqt_ret_t mqtFGetMovieHeaderAtom(int fd, MqtMovieHeaderAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t buf[108];
	u_int64_t atom_offset;
	u_int8_t *p = buf;
	mqt_ret_t ret;
	int n;
	int i, j;

	ret = mqtFGetOffsetByPath(fd, "/moov/mvhd;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, atom_offset, SEEK_SET);
	if (st.atom_size != 108) {
		dmsg("The size of Movie Header Atom is malformed.\n");
		return MQT_RET_MALFORMED_ATOM_SIZE;
	}
	if ((n = mqtRead(fd, p, 108)) != st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	atom->AtomSize = st.atom_size;
	atom->AtomType = MQT_GET_UINT32(st.atom_type);
	p += 8;
	atom->MovieHeader.Version = *p;
	p++;
	bytencpy(atom->MovieHeader.Flags, p, 3);
	p += 3;
	atom->MovieHeader.CreationTime = MQT_GET_UINT32(p);
	p += 4;
	atom->MovieHeader.ModificationTime = MQT_GET_UINT32(p);
	p += 4;
	atom->MovieHeader.TimeScale = MQT_GET_UINT32(p);
	p += 4;
	atom->MovieHeader.Duration = MQT_GET_UINT32(p);
	p += 4;
	atom->MovieHeader.PreferedRate = MQT_GET_UINT32(p);
	p += 4;
	atom->MovieHeader.PreferedVolume = MQT_GET_UINT16(p);
	p += 2;
	bytencpy(atom->MovieHeader.Reserved, p, 10);
	p += 10;
	for (i = 0; i < 3; i++) {
		for (j = 0; j < 3; j++) {
			atom->MovieHeader.Matrix[i][j] = MQT_GET_UINT32(p);
			p += 4;
		}
	}
	atom->MovieHeader.PreviewTime = MQT_GET_UINT32(p);
	p += 4;
	atom->MovieHeader.PreviewDuration = MQT_GET_UINT32(p);
	p += 4;
	atom->MovieHeader.PosterTime = MQT_GET_UINT32(p);
	p += 4;
	atom->MovieHeader.SelectionTime = MQT_GET_UINT32(p);
	p += 4;
	atom->MovieHeader.SelectionDuration = MQT_GET_UINT32(p);
	p += 4;
	atom->MovieHeader.CurrentTime = MQT_GET_UINT32(p);
	p += 4;
	atom->MovieHeader.NextTrackID = MQT_GET_UINT32(p);
	return MQT_RET_OK;
}

void mqtPrintMovieHeaderAtom(MqtMovieHeaderAtom *atom)
{
	int i, j;

	printf("[Movie Header Atom \"mvhd\"]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->AtomType);
	printf(" size:%ld\n", atom->AtomSize);
	printf("Version:%d\n", atom->MovieHeader.Version);
	printf("Flags:");
	bytendump(atom->MovieHeader.Flags, 3);
	printf("CreationTime:%d\n", atom->MovieHeader.CreationTime);
	printf("ModificationTime:%d\n", atom->MovieHeader.ModificationTime);
	printf("TimeScale:%d\n", atom->MovieHeader.TimeScale);
	printf("Duration:%d\n", atom->MovieHeader.Duration);
	printf("PreferedRate:");
	MQT_PRINT_FIXED(atom->MovieHeader.PreferedRate);
	printf("\n");
	printf("PreferedVolume:%d\n", atom->MovieHeader.PreferedVolume);
	printf("Reserved:");
	bytendump(atom->MovieHeader.Reserved, 10);
	printf("Matrix:\n");
	for (i = 0; i < 3; i++) {
		for (j = 0; j < 3; j++) {
			MQT_PRINT_FIXED(atom->MovieHeader.Matrix[i][j]);
			printf(" ");
		}
		printf("\n");
	}
	printf("PreviewTime:%d\n", atom->MovieHeader.PreviewTime);
	printf("PreviewDuration:%d\n", atom->MovieHeader.PreviewDuration);
	printf("PosterTime:%d\n", atom->MovieHeader.PosterTime);
	printf("SelectionTime:%d\n", atom->MovieHeader.SelectionTime);
	printf("SelectionDuration:%d\n", atom->MovieHeader.SelectionDuration);
	printf("CurrentTime:%d\n", atom->MovieHeader.CurrentTime);
	printf("NextTrackID:%d\n", atom->MovieHeader.NextTrackID);
}

mqt_ret_t mqtExtractMovieHeaderAtom(int fd, MqtMovieHeaderAtom *atom)
{
	return mqtFGetMovieHeaderAtom(fd, atom);
}

/* Reads the index-th text user data entry of the given type of the track at offset. */
mqt_ret_t mqtExtractUdtaTxtEnt(int fd, u_int64_t offset, u_int32_t type, int index, MqtUdtaTxtEnt *ent)
{
	AtomSizeAndType st;
	char base[6] = "udta/";
	char path[16];
	char indexed[27];
	u_int64_t atom_offset;
	mqt_ret_t ret;

	memmove(path, base, 5);
	mqtAType2Str(type, &path[5]);
	path[9] = ';';
	path[10] = '\0';
	ret = mqtSetIndexToPath(path, index, indexed, sizeof(indexed));
	if (ret == MQT_RET_OK) {
		lseek(fd, offset + 8, SEEK_SET);
		ret = mqtFGetOffsetByPath(fd, indexed, &atom_offset, &st);
		if (ret == MQT_RET_OK) {
			lseek(fd, atom_offset, SEEK_SET);
			ret = mqtExtractUdtaTxtEnt0(fd, ent);
		}
	}
	return ret;
}

/* Reads the text user data entry at the file position. */
mqt_ret_t mqtExtractUdtaTxtEnt0(int fd, MqtUdtaTxtEnt *ent)
{
	AtomSizeAndType st;
	u_int8_t *buf;
	u_int8_t *p;
	u_int8_t *start;
	u_int8_t *end;
	mqt_ret_t ret;
	int n;
	u_int32_t i;
	u_int16_t len;

	ret = mqtFGlanceAtomSizeAndType(fd, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	buf = malloc(st.atom_size);
	if (buf == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	if ((n = mqtRead(fd, buf, st.atom_size)) != st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	p = buf;
	ent->size = MQT_GET_UINT32(p);
	p += 4;
	ent->type = MQT_GET_UINT32(p);
	p += 4;
	ent->NumberOfEntries = 0;
	end = buf + n;
	start = p;
	while (p < end) {
		len = MQT_GET_UINT16(p);
		p += len + 4;
		ent->NumberOfEntries++;
	}
	ent->unit = malloc(ent->NumberOfEntries * sizeof(MqtUdtaTxtEntUnit));
	if (ent->unit == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	p = start;
	for (i = 0; i < ent->NumberOfEntries; i++) {
		ent->unit[i].len = MQT_GET_UINT16(p);
		p += 2;
		ent->unit[i].lang = MQT_GET_UINT16(p);
		p += 2;
		ent->unit[i].data = malloc(ent->unit[i].len);
		if (ent->unit[i].data == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
		bytencpy(ent->unit[i].data, p, ent->unit[i].len);
		p += ent->unit[i].len;
	}
	free(buf);
	return MQT_RET_OK;
}

void mqtPrintUdtaTxtEnt(MqtUdtaTxtEnt *ent)
{
	u_int32_t i;

	printf("size:%d type:0x%08x[", ent->size, ent->type);
	MQT_PRINT_TYPE(ent->type);
	printf("]\n");
	for (i = 0; i < ent->NumberOfEntries; i++) {
		printf("len:%d lang:0x%x\n", ent->unit[i].len, ent->unit[i].lang);
		printf("data:");
		bytendump(ent->unit[i].data, ent->unit[i].len);
	}
}

void mqtFreeUdtaTxtEnt(MqtUdtaTxtEnt *ent)
{
	u_int32_t i;

	if (ent != NULL) {
		for (i = 0; i < ent->NumberOfEntries; i++) {
			free(ent->unit[i].data);
		}
		free(ent->unit);
	}
}

/* Reads the index-th content duration user data entry of the track at offset. */
mqt_ret_t mqtExtractUdtaContDurEnt(int fd, u_int64_t offset, int index, MqtUdtaContDurEnt *ent)
{
	AtomSizeAndType st;
	char path[11] = "udta/cdur;";
	char indexed[27];
	u_int8_t buf[10];
	u_int64_t atom_offset;
	u_int8_t *p;
	mqt_ret_t ret;
	int n;

	ret = mqtSetIndexToPath(path, index, indexed, sizeof(indexed));
	if (ret != MQT_RET_OK) {
		dmsg("Error:mqtExtractUdtaContDurEnt:mqtSetIndexToPath failed(%d).\n", ret);
		return ret;
	}
	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, indexed, &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if ((n = mqtRead(fd, buf, st.atom_size)) != st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	p = buf;
	ent->size = MQT_GET_UINT32(p);
	p += 4;
	ent->type = MQT_GET_UINT32(p);
	p += 4;
	ent->ContentDuration = MQT_GET_UINT16(p);
	return MQT_RET_OK;
}

void mqtPrintUdtaContDurEnt(MqtUdtaContDurEnt *ent)
{
	printf("size:%d type:0x%08x[", ent->size, ent->type);
	MQT_PRINT_TYPE(ent->type);
	printf("]\n");
	printf("ContentDuration:%d\n", ent->ContentDuration);
}

/* Reads the signature scheme atom at the file position. */
mqt_ret_t mqtReadSigSchmAtom(int fd, MqtSigSchmAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t buf[16];
	u_int8_t *p;
	mqt_ret_t ret;
	int n;

	ret = mqtFGlanceAtomSizeAndType(fd, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if ((n = mqtRead(fd, buf, st.atom_size)) != st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	p = buf;
	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->SigSchmType = MQT_GET_UINT32(p);
	return MQT_RET_OK;
}

/* Reads the signature scheme atom of the index-th signature of the track at offset; the file position is kept. */
mqt_ret_t mqtExtractSigSchmAtom(int fd, u_int64_t offset, int index, MqtSigSchmAtom *atom)
{
	AtomSizeAndType st;
	char path[11] = "udta/schp;";
	char indexed[27];
	u_int64_t atom_offset;
	off_t pos;
	mqt_ret_t ret;

	pos = lseek(fd, 0, SEEK_CUR);
	ret = mqtSetIndexToPath(path, index, indexed, sizeof(indexed));
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, indexed, &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, atom_offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "styp;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, atom_offset, SEEK_SET);
	ret = mqtReadSigSchmAtom(fd, atom);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, pos, SEEK_SET);
	return MQT_RET_OK;
}

void mqtPrintSigSchmAtom(MqtSigSchmAtom *atom)
{
	printf("size:%d", atom->size);
	printf("type:%d[", atom->type);
	MQT_PRINT_TYPE(atom->type);
	printf("]\n");
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("SignatureSchemeType:%d[", atom->SigSchmType);
	MQT_PRINT_TYPE(atom->SigSchmType);
	printf("]\n");
}

/* Reads the signature target atom at the file position. */
mqt_ret_t mqtReadSigTargetAtom(int fd, MqtSigTargetAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t *buf;
	u_int8_t *p;
	mqt_ret_t ret;
	int n;
	u_int32_t i;
	u_int32_t count;

	ret = mqtFGlanceAtomSizeAndType(fd, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	buf = malloc(st.atom_size);
	if (buf == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	if ((n = mqtRead(fd, buf, st.atom_size)) != st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	p = buf;
	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->TargetSubtype = MQT_GET_UINT32(p);
	p += 4;
	count = (atom->size - 16) / 4;
	atom->TargetEntryList = malloc(count * sizeof(u_int32_t));
	if (atom->TargetEntryList == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	for (i = 0; i < count; i++) {
		atom->TargetEntryList[i] = MQT_GET_UINT32(p);
		p += 4;
	}
	free(buf);
	return MQT_RET_OK;
}

/* Reads the signature target atom of the index-th signature of the track at offset; the file position is kept. */
mqt_ret_t mqtExtractSigTargetAtom(int fd, u_int64_t offset, int index, MqtSigTargetAtom *atom)
{
	AtomSizeAndType st;
	char path[11] = "udta/schp;";
	char indexed[27];
	u_int64_t atom_offset;
	off_t pos;
	mqt_ret_t ret;

	pos = lseek(fd, 0, SEEK_CUR);
	ret = mqtSetIndexToPath(path, index, indexed, sizeof(indexed));
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, indexed, &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, atom_offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "trgt;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, atom_offset, SEEK_SET);
	ret = mqtReadSigTargetAtom(fd, atom);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, pos, SEEK_SET);
	return MQT_RET_OK;
}

void mqtPrintSigTargetAtom(MqtSigTargetAtom *atom)
{
	u_int32_t i;
	u_int32_t count = (atom->size - 16) / 4;

	printf("size:%d", atom->size);
	printf("type:%d[", atom->type);
	MQT_PRINT_TYPE(atom->type);
	printf("]\n");
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	for (i = 0; i < count; i++) {
		MQT_PRINT_TYPE(atom->TargetEntryList[i]);
		printf("%c", i == count - 1 ? '\n' : ',');
	}
}

void mqtFreeSigTargetAtom(MqtSigTargetAtom *atom)
{
	if (atom != NULL) {
		free(atom->TargetEntryList);
	}
}

/* Reads the signer atom at the file position. */
mqt_ret_t mqtReadSignerAtom(int fd, MqtSignerAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t buf[20];
	u_int8_t *p;
	mqt_ret_t ret;
	int n;

	ret = mqtFGlanceAtomSizeAndType(fd, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if ((n = mqtRead(fd, buf, st.atom_size)) != st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	p = buf;
	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	bytencpy(atom->Data, p, 8);
	return MQT_RET_OK;
}

/* Reads the signer atom of the index-th signature of the track at offset; the file position is kept. */
mqt_ret_t mqtExtractSignerAtom(int fd, u_int64_t offset, int index, MqtSignerAtom *atom)
{
	AtomSizeAndType st;
	char path[11] = "udta/schp;";
	char indexed[27];
	u_int64_t atom_offset;
	off_t pos;
	mqt_ret_t ret;

	pos = lseek(fd, 0, SEEK_CUR);
	ret = mqtSetIndexToPath(path, index, indexed, sizeof(indexed));
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, indexed, &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, atom_offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "sgnr;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, atom_offset, SEEK_SET);
	ret = mqtReadSignerAtom(fd, atom);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, pos, SEEK_SET);
	return MQT_RET_OK;
}

void mqtPrintSignerAtom(MqtSignerAtom *atom)
{
	printf("size:%d", atom->size);
	printf("type:%d[", atom->type);
	MQT_PRINT_TYPE(atom->type);
	printf("]\n");
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("SchemeSpecificData:");
	bytendump(atom->Data, 8);
}

/* Reads the digital signature atom at the file position. */
mqt_ret_t mqtReadDigitSigAtom(int fd, MqtDigitSigAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t *buf;
	u_int8_t *p;
	mqt_ret_t ret;
	int n;
	u_int32_t len;

	ret = mqtFGlanceAtomSizeAndType(fd, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	buf = malloc(st.atom_size);
	if (buf == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	if ((n = mqtRead(fd, buf, st.atom_size)) != st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	p = buf;
	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->AlgorithmID = MQT_GET_UINT32(p);
	p += 4;
	len = atom->size - 16;
	atom->SigData = malloc(len);
	if (atom->SigData == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	memmove(atom->SigData, p, len);
	free(buf);
	return MQT_RET_OK;
}

/*
 * Reads the digital signature atom of the sig_index-th signature data of the index-th signature of the track at
 * offset; the file position is kept.
 */
mqt_ret_t mqtExtractDigitSigAtom(int fd, u_int64_t offset, int index, int sig_index, MqtDigitSigAtom *atom)
{
	AtomSizeAndType st;
	char path[11] = "udta/schp;";
	char sig_path[11] = "sigs/dsig;";
	char indexed[27];
	u_int64_t atom_offset;
	off_t pos;
	mqt_ret_t ret;

	pos = lseek(fd, 0, SEEK_CUR);
	ret = mqtSetIndexToPath(path, index, indexed, sizeof(indexed));
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, indexed, &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtSetIndexToPath(sig_path, sig_index, indexed, sizeof(indexed));
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, atom_offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, indexed, &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, atom_offset, SEEK_SET);
	ret = mqtReadDigitSigAtom(fd, atom);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, pos, SEEK_SET);
	return MQT_RET_OK;
}

void mqtPrintDigitSigAtom(MqtDigitSigAtom *atom)
{
	printf("size:%d", atom->size);
	printf("type:%d[", atom->type);
	MQT_PRINT_TYPE(atom->type);
	printf("]\n");
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("AlgorithmID:%d\n", atom->AlgorithmID);
	printf("SigData:");
	bytendump(atom->SigData, atom->size - 16);
}

void mqtFreeDigitSigAtom(MqtDigitSigAtom *atom)
{
	if (atom != NULL) {
		free(atom->SigData);
	}
}

/* Reads the track property atom of the track at offset. */
mqt_ret_t mqtExtractTrackPropertyAtom(int fd, u_int64_t offset, MqtTrackPropertyAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t buf[20];
	u_int64_t atom_offset;
	u_int8_t *p;
	mqt_ret_t ret;
	int n;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "udta/mqds/tkpt;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if ((n = mqtRead(fd, buf, st.atom_size)) != st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	p = buf;
	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->PresentationType = MQT_GET_UINT32(p);
	p += 4;
	atom->Priority = MQT_GET_UINT32(p);
	return MQT_RET_OK;
}

void mqtPrintTrackPropertyAtom(MqtTrackPropertyAtom *atom)
{
	printf("size:%d type:0x%08x[", atom->size, atom->type);
	MQT_PRINT_TYPE(atom->type);
	printf("]\n");
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("PresentatinoType:0x%08x[", atom->PresentationType);
	MQT_PRINT_TYPE(atom->PresentationType);
	printf("]\n");
	printf("Priority:%d\n", atom->Priority);
}

/* Reads the track header atom of the track at offset. */
mqt_ret_t mqtFGetTrackHeaderAtom(int fd, u_int64_t offset, MqtTrackHeaderAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t buf[108];
	u_int64_t atom_offset;
	u_int8_t *p = buf;
	mqt_ret_t ret;
	int n;
	int i, j;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "tkhd;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if (st.atom_size != 92) {
		dmsg("The size of Track Header Atom is malformed.\n");
		return MQT_RET_MALFORMED_ATOM_SIZE;
	}
	if ((n = mqtRead(fd, p, 92)) != st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	atom->AtomSize = st.atom_size;
	atom->AtomType = MQT_GET_UINT32(st.atom_type);
	p += 8;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->CreationTime = MQT_GET_UINT32(p);
	p += 4;
	atom->ModificationTime = MQT_GET_UINT32(p);
	p += 4;
	atom->TrackID = MQT_GET_UINT32(p);
	p += 4;
	bytencpy(atom->Reserved1, p, 4);
	p += 4;
	atom->Duration = MQT_GET_UINT32(p);
	p += 4;
	bytencpy(atom->Reserved2, p, 8);
	p += 8;
	atom->Layer = MQT_GET_UINT16(p);
	p += 2;
	atom->AlternateGroup = MQT_GET_UINT16(p);
	p += 2;
	atom->Volume = MQT_GET_UINT16(p);
	p += 2;
	bytencpy(atom->Reserved3, p, 2);
	p += 2;
	for (i = 0; i < 3; i++) {
		for (j = 0; j < 3; j++) {
			atom->Matrix[i][j] = MQT_GET_UINT32(p);
			p += 4;
		}
	}
	atom->TrackWidth = MQT_GET_UINT32(p);
	p += 4;
	atom->TrackHeight = MQT_GET_UINT32(p);
	return MQT_RET_OK;
}

void mqtPrintTrackHeaderAtom(MqtTrackHeaderAtom *atom)
{
	int i, j;

	printf("[Track Header Atom \"tkhd\"]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->AtomType);
	printf(" size:%ld\n", atom->AtomSize);
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("CreationTime:%d\n", atom->CreationTime);
	printf("ModificationTime:%d\n", atom->ModificationTime);
	printf("TrackID:%d\n", atom->TrackID);
	printf("Reserved1:");
	bytendump(atom->Reserved1, 4);
	printf("Duration:%d\n", atom->Duration);
	printf("Reserved2:");
	bytendump(atom->Reserved1, 8); /* NOTE: bug: dumps Reserved1 instead of Reserved2 */
	printf("Layer:%d\n", atom->Layer);
	printf("AlternateGroup:%d\n", atom->AlternateGroup);
	printf("Volume:%d\n", atom->Volume);
	printf("Reserved3:");
	bytendump(atom->Reserved1, 2); /* NOTE: bug: dumps Reserved1 instead of Reserved3 */
	printf("Matrix:\n");
	for (i = 0; i < 3; i++) {
		for (j = 0; j < 3; j++) {
			MQT_PRINT_FIXED(atom->Matrix[i][j]);
			printf(" ");
		}
		printf("\n");
	}
	printf("TrackWidth:");
	MQT_PRINT_FIXED(atom->TrackWidth);
	printf("\n");
	printf("TrackHeight:");
	MQT_PRINT_FIXED(atom->TrackHeight);
	printf("\n");
}

mqt_ret_t mqtExtractTrackHeaderAtom(int fd, u_int64_t offset, MqtTrackHeaderAtom *atom)
{
	return mqtFGetTrackHeaderAtom(fd, offset, atom);
}

/* Reads the number of entries of the edit list atom of the track at offset. */
mqt_ret_t mqtFGetEditListCount(int fd, u_int64_t offset, u_int32_t *count)
{
	AtomSizeAndType st;
	u_int8_t buf[4];
	u_int64_t atom_offset;
	mqt_ret_t ret;
	int n;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "edts/elst;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, 12, SEEK_CUR);
	if ((n = mqtRead(fd, buf, 4)) != 4) {
		return mqtFullReadErr(fd, n);
	}
	*count = MQT_GET_UINT32(buf);
	return MQT_RET_OK;
}

/* Reads the edit list atom of the track at offset into atom, whose table is allocated for all the entries. */
mqt_ret_t mqtFGetEditListAtom(int fd, u_int64_t offset, MqtEditListAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t buf[32];
	u_int64_t atom_offset;
	u_int8_t *p = buf;
	mqt_ret_t ret;
	int n;
	u_int32_t i;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "edts/elst;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if ((n = mqtRead(fd, p, 16)) != 16) {
		return mqtFullReadErr(fd, n);
	}
	atom->AtomSize = st.atom_size;
	atom->AtomType = MQT_GET_UINT32(st.atom_type);
	p += 8;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->NumberOfEntries = MQT_GET_UINT32(p);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		p = buf;
		if ((n = mqtRead(fd, p, 12)) != 12) {
			return mqtFullReadErr(fd, n);
		}
		atom->EditListTable[i].TrackDuration = MQT_GET_UINT32(p);
		p += 4;
		atom->EditListTable[i].MediaTime = MQT_GET_UINT32(p);
		p += 4;
		atom->EditListTable[i].MediaRate = MQT_GET_UINT32(p);
	}
	return MQT_RET_OK;
}

void mqtPrintEditListAtom(MqtEditListAtom *atom)
{
	u_int32_t i;

	printf("[Edit List Atom \"elst\"]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->AtomType);
	printf(" size:%ld\n", atom->AtomSize);
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("NumberOfEntries:%d\n", atom->NumberOfEntries);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		printf("TrackDuration:%d\n", atom->EditListTable[i].TrackDuration);
		printf("MediaTime:%d\n", atom->EditListTable[i].MediaTime);
		printf("MediaRate:");
		MQT_PRINT_FIXED(atom->EditListTable[i].MediaRate);
		printf("\n");
	}
}

/* Reads the edit list atom of the track at offset, allocating its table. */
mqt_ret_t mqtExtractEditListAtom(int fd, u_int64_t offset, MqtEditListAtom *atom)
{
	u_int32_t count;
	mqt_ret_t ret;

	ret = mqtFGetEditListCount(fd, offset, &count);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	atom->EditListTable = malloc(count * sizeof(MqtEditListTable));
	ret = mqtFGetEditListAtom(fd, offset, atom);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return MQT_RET_OK;
}

void mqtFreeEditListAtom(MqtEditListAtom *atom)
{
	if (atom != NULL) {
		free(atom->EditListTable);
	}
}

/* Reads the media header atom of the track at offset. */
mqt_ret_t mqtFGetMediaHeaderAtom(int fd, u_int64_t offset, MqtMediaHeaderAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t buf[32];
	u_int64_t atom_offset;
	u_int8_t *p = buf;
	mqt_ret_t ret;
	int n;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/mdhd;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if (st.atom_size != 32) {
		dmsg("The size of Media Header Atom is malformed.\n");
		return MQT_RET_MALFORMED_ATOM_SIZE;
	}
	if ((n = mqtRead(fd, p, 32)) != st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	atom->AtomSize = st.atom_size;
	atom->AtomType = MQT_GET_UINT32(st.atom_type);
	p += 8;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->CreationTime = MQT_GET_UINT32(p);
	p += 4;
	atom->ModificationTime = MQT_GET_UINT32(p);
	p += 4;
	atom->TimeScale = MQT_GET_UINT32(p);
	p += 4;
	atom->Duration = MQT_GET_UINT32(p);
	p += 4;
	atom->Language = MQT_GET_UINT16(p);
	p += 2;
	atom->Quality = MQT_GET_UINT16(p);
	return MQT_RET_OK;
}

void mqtPrintMediaHeaderAtom(MqtMediaHeaderAtom *atom)
{
	printf("[Media Header Atom \"mdhd\"]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->AtomType);
	printf(" size:%ld\n", atom->AtomSize);
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("CreationTime:%d\n", atom->CreationTime);
	printf("ModificationTime:%d\n", atom->ModificationTime);
	printf("TimeScale:%d\n", atom->TimeScale);
	printf("Duration:%d\n", atom->Duration);
	printf("Language:%d\n", atom->Language);
	printf("Quality:%d\n", atom->Quality);
}

mqt_ret_t mqtExtractMediaHeaderAtom(int fd, u_int64_t offset, MqtMediaHeaderAtom *atom)
{
	return mqtFGetMediaHeaderAtom(fd, offset, atom);
}

/* Reads the handler reference atom of the media (kind MQT_HDLR_MEDIA) or of its data (MQT_HDLR_DATA) of the track at offset. */
mqt_ret_t mqtFGetHandlerReferenceAtom(int fd, u_int64_t offset, MqtHandlerReferenceAtom *atom, int kind)
{
	AtomSizeAndType st;
	u_int8_t buf[288];
	u_int64_t atom_offset;
	u_int8_t *p = buf;
	mqt_ret_t ret;
	int n;

	lseek(fd, offset + 8, SEEK_SET);
	switch (kind) {
	case MQT_HDLR_MEDIA:
		ret = mqtFGetOffsetByPath(fd, "mdia/hdlr;", &atom_offset, &st);
		break;
	case MQT_HDLR_DATA:
		ret = mqtFGetOffsetByPath(fd, "mdia/minf/hdlr;", &atom_offset, &st);
		break;
	default:
		dmsg("ERROR: invalid atom type\n");
		return MQT_RET_NOT_FOUND;
	}
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if ((n = mqtRead(fd, p, 33)) != 33) {
		return mqtFullReadErr(fd, n);
	}
	atom->AtomSize = st.atom_size;
	atom->AtomType = MQT_GET_UINT32(st.atom_type);
	p += 8;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	bytencpy(atom->ComponentType, p, 4);
	p += 4;
	bytencpy(atom->ComponentSubType, p, 4);
	p += 4;
	bytencpy(atom->ComponentManufacturer, p, 4);
	p += 4;
	atom->ComponentFlags = MQT_GET_UINT32(p);
	p += 4;
	atom->ComponentFlagsMask = MQT_GET_UINT32(p);
	p += 4;
	atom->ComponentName[0] = *p;
	if ((n = mqtRead(fd, &atom->ComponentName[1], *p)) != *p) {
		return mqtFullReadErr(fd, n);
	}
	return MQT_RET_OK;
}

void mqtPrintHandlerReferenceAtom(MqtHandlerReferenceAtom *atom)
{
	u_int32_t type = MQT_GET_UINT32(atom->ComponentType);

	if (type == MQT_TYPE_MHLR) {
		printf("[Media Handler Reference Atom \"hdlr\"]\n");
	} else if (type == MQT_TYPE_DHLR) {
		printf("[Data Handler Reference Atom \"hdlr\"]\n");
	}
	printf("type:");
	MQT_PRINT_TYPE(atom->AtomType);
	printf(" size:%ld\n", atom->AtomSize);
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("ComponentType:");
	printf("%c%c%c%c\n", atom->ComponentType[0], atom->ComponentType[1], atom->ComponentType[2],
	    atom->ComponentType[3]);
	printf("ComponentSubType:");
	printf("%c%c%c%c\n", atom->ComponentSubType[0], atom->ComponentSubType[1], atom->ComponentSubType[2],
	    atom->ComponentSubType[3]);
	printf("ComponentManufacturer:");
	printf("%c%c%c%c\n", atom->ComponentManufacturer[0], atom->ComponentManufacturer[1],
	    atom->ComponentManufacturer[2], atom->ComponentManufacturer[3]);
	printf("ComponentFlags:%d\n", atom->ComponentFlags);
	printf("ComponentFlagsMask:%d\n", atom->ComponentFlagsMask);
	printf("ComponentName:");
	printStr255(atom->ComponentName);
}

mqt_ret_t mqtExtractMediaHandlerReferenceAtom(int fd, u_int64_t offset, MqtHandlerReferenceAtom *atom)
{
	mqt_ret_t ret;

	ret = mqtFGetHandlerReferenceAtom(fd, offset, atom, MQT_HDLR_MEDIA);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return MQT_RET_OK;
}

mqt_ret_t mqtExtractDataHandlerReferenceAtom(int fd, u_int64_t offset, MqtHandlerReferenceAtom *atom)
{
	return mqtFGetHandlerReferenceAtom(fd, offset, atom, MQT_HDLR_DATA);
}

/* Reads the video media information header atom of the track at offset. */
mqt_ret_t mqtFGetVideoMediaInformationHeaderAtom(int fd, u_int64_t offset, MqtVideoMediaInformationHeaderAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t buf[20];
	u_int64_t atom_offset;
	u_int8_t *p = buf;
	mqt_ret_t ret;
	int n;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/vmhd;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if (st.atom_size != 20) {
		dmsg("The size of VideoMediaInformationHeaderAtom is malformed.\n");
		return MQT_RET_MALFORMED_ATOM_SIZE;
	}
	if ((n = mqtRead(fd, p, 20)) != st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	atom->AtomSize = st.atom_size;
	atom->AtomType = MQT_GET_UINT32(st.atom_type);
	p += 8;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->GraphicsMode = MQT_GET_UINT16(p);
	p += 2;
	atom->Opcolor.r = MQT_GET_UINT16(p);
	p += 2;
	atom->Opcolor.g = MQT_GET_UINT16(p);
	p += 2;
	atom->Opcolor.b = MQT_GET_UINT16(p);
	return MQT_RET_OK;
}

void mqtPrintVideoMediaInformationHeaderAtom(MqtVideoMediaInformationHeaderAtom *atom)
{
	printf("[Video Media Information Header Atom \"vmhd\"]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->AtomType);
	printf(" size:%ld\n", atom->AtomSize);
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("GraphicsMode:0x%04x\n", atom->GraphicsMode);
	printf("Opcolor.r:0x%04x\n", atom->Opcolor.r);
	printf("Opcolor.g:0x%04x\n", atom->Opcolor.g);
	printf("Opcolor.b:0x%04x\n", atom->Opcolor.b);
}

/* Reads the video media information header atom of the track at offset, if it is a video track. */
mqt_ret_t mqtExtractVideoMediaInformationHeaderAtom(int fd, u_int64_t offset, MqtVideoMediaInformationHeaderAtom *atom)
{
	MqtHandlerReferenceAtom hdlr;
	mqt_ret_t ret;

	ret = mqtExtractMediaHandlerReferenceAtom(fd, offset, &hdlr);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if (MQT_GET_UINT32(hdlr.ComponentSubType) != MQT_TYPE_VIDE) {
		dmsg("This track does not include video media\n");
		return MQT_RET_NOT_FOUND;
	}
	ret = mqtFGetVideoMediaInformationHeaderAtom(fd, offset, atom);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return MQT_RET_OK;
}

/* Reads the sound media information header atom of the track at offset. */
mqt_ret_t mqtFGetSoundMediaInformationHeaderAtom(int fd, u_int64_t offset, MqtSoundMediaInformationHeaderAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t buf[16];
	u_int64_t atom_offset;
	u_int8_t *p = buf;
	mqt_ret_t ret;
	int n;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/smhd;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if (st.atom_size != 16) {
		dmsg("The size of SoundMediaInformationHeaderAtom is malformed.\n");
		return MQT_RET_MALFORMED_ATOM_SIZE;
	}
	if ((n = mqtRead(fd, p, 16)) != st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	atom->AtomSize = st.atom_size;
	atom->AtomType = MQT_GET_UINT32(st.atom_type);
	p += 8;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->Balance = MQT_GET_UINT16(p);
	p += 2;
	bytencpy(atom->Reserved, p, 2);
	return MQT_RET_OK;
}

void mqtPrintSoundMediaInformationHeaderAtom(MqtSoundMediaInformationHeaderAtom *atom)
{
	printf("[Sound Media Information Header Atom \"smhd\"]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->AtomType);
	printf(" size:%ld\n", atom->AtomSize);
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("Balance:%d\n", atom->Balance);
	printf("Reserved:");
	bytendump(atom->Reserved, 2);
}

/* Reads the sound media information header atom of the track at offset, if it is a sound track. */
mqt_ret_t mqtExtractSoundMediaInformationHeaderAtom(int fd, u_int64_t offset, MqtSoundMediaInformationHeaderAtom *atom)
{
	MqtHandlerReferenceAtom hdlr;
	mqt_ret_t ret;

	ret = mqtExtractMediaHandlerReferenceAtom(fd, offset, &hdlr);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if (MQT_GET_UINT32(hdlr.ComponentSubType) != MQT_TYPE_SOUN) {
		dmsg("This track does not include sound media\n");
		return MQT_RET_NOT_FOUND;
	}
	ret = mqtFGetSoundMediaInformationHeaderAtom(fd, offset, atom);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return MQT_RET_OK;
}

/* Reads a color from *pp and moves *pp past it. */
static void mqtGetColor(u_int8_t **pp, MqtOpColor *color)
{
	color->r = MQT_GET_UINT16(*pp);
	*pp += 2;
	color->g = MQT_GET_UINT16(*pp);
	*pp += 2;
	color->b = MQT_GET_UINT16(*pp);
	*pp += 2;
}

/* Reads the base media information atom of the track at offset. */
mqt_ret_t mqtFGetBaseMediaInfoAtom(int fd, u_int64_t offset, MqtBaseMediaInfoAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t buf[24];
	u_int64_t atom_offset;
	u_int8_t *p = buf;
	mqt_ret_t ret;
	int n;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/gmhd/gmin;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if (st.atom_size != 24) {
		dmsg("ERROR:mqtFGetBaseMediaInfoAtom():The size of SoundMediaInformationHeaderAtom is malformed.\n");
		return MQT_RET_MALFORMED_ATOM_SIZE;
	}
	if ((n = mqtRead(fd, p, 24)) != st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	atom->AtomSize = st.atom_size;
	atom->AtomType = MQT_GET_UINT32(st.atom_type);
	p += 8;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->GraphicsMode = MQT_GET_UINT16(p);
	p += 2;
	mqtGetColor(&p, &atom->Opcolor);
	atom->Balance = MQT_GET_UINT16(p);
	p += 2;
	bytencpy(atom->Reserved, p, 2);
	return MQT_RET_OK;
}

static void mqtPrintColor(MqtOpColor *color)
{
	printf("Color.R:%d Color.G:%d Color.B:%d\n", color->r, color->g, color->b);
}

void mqtPrintBaseMediaInfoAtom(MqtBaseMediaInfoAtom *atom)
{
	printf("[Base Media Info Atom \"gmin\"]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->AtomType);
	printf(" size:%ld\n", atom->AtomSize);
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	mqtPrintColor(&atom->Opcolor);
	printf("Balance:%d\n", atom->Balance);
	printf("Reserved:");
	bytendump(atom->Reserved, 2);
}

mqt_ret_t mqtExtractBaseMediaInfoAtom(int fd, u_int64_t offset, MqtBaseMediaInfoAtom *atom)
{
	return mqtFGetBaseMediaInfoAtom(fd, offset, atom);
}

/* Reads the text media information atom of the track at offset. */
mqt_ret_t mqtFGetTextAtom(int fd, u_int64_t offset, MqtTextAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t buf[44];
	u_int64_t atom_offset;
	u_int8_t *p;
	mqt_ret_t ret;
	int n;
	u_int32_t i, j;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/gmhd/text;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, atom_offset, SEEK_SET);
	if ((n = mqtRead(fd, buf, st.atom_size)) != st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	p = buf;
	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	for (i = 0; i < 3; i++) {
		for (j = 0; j < 3; j++) {
			atom->Matrix[i][j] = MQT_GET_UINT32(p);
			p += 4;
		}
	}
	return MQT_RET_OK;
}

void mqtPrintTextAtom(MqtTextAtom *atom)
{
	u_int32_t i, j;

	printf("[Text Atom \"text\"]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->type);
	printf(" size:%ld\n", atom->size);
	for (i = 0; i < 3; i++) {
		for (j = 0; j < 3; j++) {
			MQT_PRINT_FIXED(atom->Matrix[i][j]);
			printf(" ");
		}
		printf("\n");
	}
}

mqt_ret_t mqtExtractTextAtom(int fd, u_int64_t offset, MqtTextAtom *atom)
{
	return mqtFGetTextAtom(fd, offset, atom);
}

/* Reads the number of entries of the data reference atom of the track at offset. */
mqt_ret_t mqtFGetDataReferenceCount(int fd, u_int64_t offset, u_int32_t *count)
{
	AtomSizeAndType st;
	u_int8_t buf[4];
	u_int64_t atom_offset;
	mqt_ret_t ret;
	int n;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/dinf/dref;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, 12, SEEK_CUR);
	if ((n = mqtRead(fd, buf, 4)) != 4) {
		return mqtFullReadErr(fd, n);
	}
	*count = MQT_GET_UINT32(buf);
	return MQT_RET_OK;
}

/* Reads the data reference atom of the track at offset up to its entries, which follow at the file position. */
mqt_ret_t mqtFGetDataReferenceAtomHeader(int fd, u_int64_t offset, MqtDataReferenceAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t buf[32];
	u_int64_t atom_offset;
	u_int8_t *p = buf;
	mqt_ret_t ret;
	int n;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/dinf/dref;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if ((n = mqtRead(fd, p, 16)) != 16) {
		return mqtFullReadErr(fd, n);
	}
	atom->AtomSize = st.atom_size;
	atom->AtomType = MQT_GET_UINT32(st.atom_type);
	p += 8;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->NumberOfEntries = MQT_GET_UINT32(p);
	return MQT_RET_OK;
}

/* Reads the header of the data reference at the file position. */
mqt_ret_t mqtFGetDataReferenceHeader(int fd, MqtDataReferenceHeader *drh)
{
	u_int8_t buf[12];
	u_int8_t *p = buf;
	int n;

	if ((n = mqtRead(fd, p, 12)) != 12) {
		return mqtFullReadErr(fd, n);
	}
	drh->Size = MQT_GET_UINT32(p);
	p += 4;
	drh->Type = MQT_GET_UINT32(p);
	p += 4;
	drh->Version = *p;
	p++;
	bytencpy(drh->Flags, p, 3);
	return MQT_RET_OK;
}

/* Reads the data reference of the given type at the file position; only references to the file itself are known. */
mqt_ret_t mqtFGetDataReferenceBody(int fd, MqtDataReference *dr, u_int32_t type)
{
	u_int8_t buf[16];
	u_int8_t dr_type[4];
	u_int8_t flags[3];
	u_int8_t *p = buf;
	u_int32_t size;
	u_int8_t version;
	int n;

	if ((n = mqtRead(fd, p, 12)) != 12) {
		return mqtFullReadErr(fd, n);
	}
	size = MQT_GET_UINT32(p);
	p += 4;
	bytencpy(dr_type, p, 4);
	p += 4;
	version = *p;
	p++;
	bytencpy(flags, p, 3);
	p += 3;
	if (type == MQT_TYPE_ALIS) {
		if (size != sizeof(MqtDataReferenceAlis)) {
			dmsg("The size of Data Reference is malformed.\n");
			dmsg("dr_size:%d sizeof(MqtDataReferenceAlis):%d\n", size, sizeof(MqtDataReferenceAlis));
			return MQT_RET_MALFORMED_ATOM_SIZE;
		}
		if ((n = mqtRead(fd, p, size - sizeof(MqtDataReferenceAlis))) != size - sizeof(MqtDataReferenceAlis)) {
			return mqtFullReadErr(fd, n);
		}
		dr->alis.Size = size;
		dr->alis.Type = MQT_GET_UINT32(dr_type);
		dr->alis.Version = version;
		bytencpy(dr->alis.Flags, flags, 3);
		return MQT_RET_OK;
	} else if (type == MQT_TYPE_RSRC) {
		if (size != sizeof(MqtDataReferenceRsrc)) {
			dmsg("The size of Data Reference is malformed.\n");
			return MQT_RET_MALFORMED_ATOM_SIZE;
		}
		if ((n = mqtRead(fd, p, size - sizeof(MqtDataReferenceRsrc))) != size - sizeof(MqtDataReferenceRsrc)) {
			return mqtFullReadErr(fd, n);
		}
		dr->rsrc.Size = size;
		dr->rsrc.Type = MQT_GET_UINT32(dr_type);
		dr->rsrc.Version = version;
		bytencpy(dr->rsrc.Flags, flags, 3);
		return MQT_RET_OK;
	} else if (type == MQT_TYPE_URL) {
		if (size != sizeof(MqtDataReferenceUrl)) {
			dmsg("The size of Data Reference is malformed.\n");
			return MQT_RET_MALFORMED_ATOM_SIZE;
		}
		if ((n = mqtRead(fd, p, size - sizeof(MqtDataReferenceUrl))) != size - sizeof(MqtDataReferenceUrl)) {
			return mqtFullReadErr(fd, n);
		}
		dr->url.Size = size;
		dr->url.Type = MQT_GET_UINT32(dr_type);
		dr->url.Version = version;
		bytencpy(dr->url.Flags, flags, 3);
		return MQT_RET_OK;
	} else {
		printf("invalid data reference type: ");
		printf("%c%c%c%c\n", dr_type[0], dr_type[1], dr_type[2], dr_type[3]);
		return MQT_RET_MALFORMED_ATOM_TYPE;
	}
}

void mqtPrintDataReferenceAtom(MqtDataReferenceAtom *atom)
{
	u_int32_t i;
	MqtDataReference *dr;

	printf("[Data Reference Atom \"dref\"]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->AtomType);
	printf(" size:%ld\n", atom->AtomSize);
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("NumberOfEntries:%d\n", atom->NumberOfEntries);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		dr = &atom->DataReference[i];
		if (dr != NULL) {
			printf("<Data Reference[i]>\n");
			printf("type:");
			MQT_PRINT_TYPE(dr->drh.Type);
			printf(" size:%ld\n", dr->drh.Size);
			printf("Version:%d\n", dr->drh.Version);
			printf("Flags:");
			bytendump(dr->drh.Flags, 3);
		}
	}
}

/* Reads the data reference atom of the track at offset, allocating its table. */
mqt_ret_t mqtExtractDataReferenceAtom(int fd, u_int64_t offset, MqtDataReferenceAtom *atom)
{
	MqtDataReferenceHeader drh;
	u_int64_t pos;
	mqt_ret_t ret;
	u_int32_t i;

	ret = mqtFGetDataReferenceAtomHeader(fd, offset, atom);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	atom->DataReference = malloc(atom->NumberOfEntries * sizeof(MqtDataReference));
	for (i = 0; i < atom->NumberOfEntries; i++) {
		pos = lseek(fd, 0, SEEK_CUR);
		ret = mqtFGetDataReferenceHeader(fd, &drh);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		lseek(fd, pos, SEEK_SET);
		ret = mqtFGetDataReferenceBody(fd, &atom->DataReference[i], drh.Type);
		if (ret != MQT_RET_OK) {
			return ret;
		}
	}
	return MQT_RET_OK;
}

void mqtFreeDataReferenceAtom(MqtDataReferenceAtom *atom)
{
	if (atom != NULL) {
		free(atom->DataReference);
	}
}

/* Reads the sample description atom of the track at offset up to its entries, which follow at the file position. */
mqt_ret_t mqtFGetSampleDescriptionAtomHeader(int fd, u_int64_t offset, MqtSampleDescriptionAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t buf[32];
	u_int64_t atom_offset;
	u_int8_t *p = buf;
	mqt_ret_t ret;
	int n;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/stbl/stsd;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if ((n = mqtRead(fd, p, 16)) != 16) {
		return mqtFullReadErr(fd, n);
	}
	atom->AtomSize = st.atom_size;
	atom->AtomType = MQT_GET_UINT32(st.atom_type);
	p += 8;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->NumberOfEntries = MQT_GET_UINT32(p);
	return MQT_RET_OK;
}

/* Reads the common part of the sample description at the file position. */
mqt_ret_t mqtFGetSampleDescriptionHeader(int fd, MqtSampleDescriptionHeader *sdh)
{
	u_int8_t buf[16];
	u_int8_t *p = buf;
	int n;

	if ((n = mqtRead(fd, p, 16)) != 16) {
		return mqtFullReadErr(fd, n);
	}
	sdh->DescSize = MQT_GET_UINT32(p);
	p += 4;
	sdh->DataFormat = MQT_GET_UINT32(p);
	p += 4;
	sdh->Reserved1 = MQT_GET_UINT32(p);
	p += 4;
	sdh->Reserved2 = MQT_GET_UINT16(p);
	p += 2;
	sdh->DataRefIndex = MQT_GET_UINT16(p);
	return MQT_RET_OK;
}

static void mqtGetRect(u_int8_t **pp, MqtRect *rect)
{
	rect->top = MQT_GET_UINT16(*pp);
	*pp += 2;
	rect->left = MQT_GET_UINT16(*pp);
	*pp += 2;
	rect->bottom = MQT_GET_UINT16(*pp);
	*pp += 2;
	rect->right = MQT_GET_UINT16(*pp);
	*pp += 2;
}

static void mqtGetScrpSTElement(u_int8_t **pp, MqtScrpSTElement *e)
{
	e->ScrpStartChar = MQT_GET_UINT32(*pp);
	*pp += 4;
	e->ScrpHeight = MQT_GET_UINT16(*pp);
	*pp += 2;
	e->ScrpAscent = MQT_GET_UINT16(*pp);
	*pp += 2;
	e->ScrpFont = MQT_GET_UINT16(*pp);
	*pp += 2;
	e->ScrpFace = **pp;
	*pp += 1;
	e->TxFlags = **pp;
	*pp += 1;
	e->ScrpSize = MQT_GET_UINT16(*pp);
	*pp += 2;
	mqtGetColor(pp, &e->ScrpColor);
}

/*
 * Reads the sample description at the file position into sd by the format it has in the file, with the extensions
 * of a sound or video one; data_format, the format the caller expects, is only reported.
 */
mqt_ret_t mqtFGetSampleDescriptionBody(int fd, MqtSampleDescriptionTable *sd, u_int32_t data_format)
{
	u_int8_t buf[8];
	u_int8_t *p = buf;
	u_int8_t *data;
	MqtSampleDescriptionExt *old;
	u_int32_t size;
	u_int32_t format;
	mqt_ret_t ret;
	int n;

	if ((n = mqtRead(fd, p, 8)) != 8) {
		return mqtFullReadErr(fd, n);
	}
	size = MQT_GET_UINT32(p);
	p += 4;
	format = MQT_GET_UINT32(p);
	p += 4;
	data = p = malloc(size - 8);
	if (data == NULL) {
		dmsg("ERROR:mqtFGetSampleDescriptionBody():malloc failed\n");
		return MQT_RET_MALLOC_FAILED;
	}
	if (format == MQT_TYPE_ATR3 || format == MQT_TYPE_EAT3 || format == MQT_TYPE_DRMA || format == MQT_TYPE_MP4A
	    || format == MQT_TYPE_AT3) {
		if ((n = mqtRead(fd, p, size - 8)) != size - 8) {
			return mqtFullReadErr(fd, n);
		}
		sd->sdv1.desc.descSize = size;
		sd->sdv1.desc.dataFormat = format;
		sd->sdv1.desc.resvd1 = MQT_GET_UINT32(p);
		p += 4;
		sd->sdv1.desc.resvd2 = MQT_GET_UINT16(p);
		p += 2;
		sd->sdv1.desc.dataRefIndex = MQT_GET_UINT16(p);
		p += 2;
		sd->sdv1.desc.version = MQT_GET_UINT16(p);
		p += 2;
		sd->sdv1.desc.revlevel = MQT_GET_UINT16(p);
		p += 2;
		sd->sdv1.desc.vendor = MQT_GET_UINT32(p);
		p += 4;
		sd->sdv1.desc.numChannels = MQT_GET_UINT16(p);
		p += 2;
		sd->sdv1.desc.sampleSize = MQT_GET_UINT16(p);
		p += 2;
		sd->sdv1.desc.compressionID = MQT_GET_UINT16(p);
		p += 2;
		sd->sdv1.desc.packetSize = MQT_GET_UINT16(p);
		p += 2;
		sd->sdv1.desc.sampleRate = MQT_GET_UINT32(p);
		p += 4;
		sd->sdv1.samplesPerPacket = MQT_GET_UINT32(p);
		p += 4;
		sd->sdv1.bytesPerPacket = MQT_GET_UINT32(p);
		p += 4;
		sd->sdv1.bytesPerFrame = MQT_GET_UINT32(p);
		p += 4;
		sd->sdv1.bytesPerSample = MQT_GET_UINT32(p);
		p += 4;
		sd->sdv1.NumberOfExtEntries = 0;
		sd->sdv1.sdex = NULL;
		while (p - data < size - 8) {
			u_int32_t ext_size;
			u_int32_t ext_type;

			sd->sdv1.NumberOfExtEntries++;
			old = sd->sdv1.sdex;
			sd->sdv1.sdex = realloc(old, sd->sdv1.NumberOfExtEntries * sizeof(MqtSampleDescriptionExt));
			if (sd->sdv1.sdex == NULL) {
				free(old);
				return MQT_RET_MALLOC_FAILED;
			}
			ext_size = MQT_GET_UINT32(p);
			p += 4;
			ext_type = MQT_GET_UINT32(p);
			p -= 4;
			if (ext_type == MQT_TYPE_WAVE) {
				ret = mqtGetDecompParamsAtom(
				    (MqtDecompParamsAtom *)&sd->sdv1.sdex[sd->sdv1.NumberOfExtEntries - 1], &p, format);
			} else {
				p += ext_size;
				sd->sdv1.NumberOfExtEntries--;
				old = sd->sdv1.sdex;
				sd->sdv1.sdex =
				    realloc(old, sd->sdv1.NumberOfExtEntries * sizeof(MqtSampleDescriptionExt));
				if (sd->sdv1.sdex == NULL) {
					free(old);
					return MQT_RET_MALLOC_FAILED;
				}
				ret = MQT_RET_OK;
			}
			if (ret != MQT_RET_OK) {
				return ret;
			}
		}
		if (p - data != size - 8) {
			dmsg("ERROR:mqtFGetSampleDescriptionBody: boundary error\n");
			return MQT_RET_PARSE_ERR;
		}
	} else if (format == MQT_TYPE_MP4V_UPPER || format == MQT_TYPE_EM4V || format == MQT_TYPE_DRMV
	    || format == MQT_TYPE_JPEG || format == MQT_TYPE_MP4V) {
		if ((n = mqtRead(fd, p, size - 8)) != size - 8) {
			return mqtFullReadErr(fd, n);
		}
		sd->vide.DescSize = size;
		sd->vide.DataFormat = format;
		sd->vide.Reserved1 = MQT_GET_UINT32(p);
		p += 4;
		sd->vide.Reserved2 = MQT_GET_UINT16(p);
		p += 2;
		sd->vide.DataRefIndex = MQT_GET_UINT16(p);
		p += 2;
		sd->vide.Version = MQT_GET_UINT16(p);
		p += 2;
		sd->vide.RevisionLevel = MQT_GET_UINT16(p);
		p += 2;
		sd->vide.Vendor = MQT_GET_UINT32(p);
		p += 4;
		sd->vide.TemporalQuality = MQT_GET_UINT32(p);
		p += 4;
		sd->vide.SpatialQuality = MQT_GET_UINT32(p);
		p += 4;
		sd->vide.Width = MQT_GET_UINT16(p);
		p += 2;
		sd->vide.Height = MQT_GET_UINT16(p);
		p += 2;
		sd->vide.HorizontalResolution = MQT_GET_UINT32(p);
		p += 4;
		sd->vide.VerticalResolution = MQT_GET_UINT32(p);
		p += 4;
		sd->vide.DataSize = MQT_GET_UINT32(p);
		p += 4;
		sd->vide.FrameCount = MQT_GET_UINT16(p);
		p += 2;
		bytencpy(sd->vide.CompressorName, p, 32);
		p += 32;
		sd->vide.Depth = MQT_GET_UINT16(p);
		p += 2;
		sd->vide.ColorTableID = MQT_GET_UINT16(p);
		p += 2;
		sd->vide.NumberOfExtEntries = 0;
		sd->vide.sdex = NULL;
		while (p - data < size - 8) {
			u_int32_t ext_size;
			u_int32_t ext_type;

			sd->vide.NumberOfExtEntries++;
			old = sd->vide.sdex;
			sd->vide.sdex = realloc(old, sd->vide.NumberOfExtEntries * sizeof(MqtSampleDescriptionExt));
			if (sd->vide.sdex == NULL) {
				free(old);
				return MQT_RET_MALLOC_FAILED;
			}
			ext_size = MQT_GET_UINT32(p);
			p += 4;
			ext_type = MQT_GET_UINT32(p);
			p -= 4;
			if (ext_type == MQT_TYPE_FRMA) {
				mqtGetAudioFormatAtom(
				    (MqtAudioFormatAtom *)&sd->vide.sdex[sd->vide.NumberOfExtEntries - 1], &p);
				ret = MQT_RET_OK;
			} else if (ext_type == MQT_TYPE_ESDS) {
				mqtGetESDescAtom((MqtESDescAtom *)&sd->vide.sdex[sd->vide.NumberOfExtEntries - 1], &p);
				ret = MQT_RET_OK;
			} else if (ext_type == MQT_TYPE_SINF) {
				ret = mqtGetSecInfoDescAtom(
				    (MqtSecInfoDescAtom *)&sd->vide.sdex[sd->vide.NumberOfExtEntries - 1], &p);
			} else if (ext_type == MQT_TYPE_PASP) {
				mqtGetPixAspRatioAtom(
				    (MqtPixAspRatioAtom *)&sd->vide.sdex[sd->vide.NumberOfExtEntries - 1], &p);
				ret = MQT_RET_OK;
			} else {
				p += ext_size;
				sd->vide.NumberOfExtEntries--;
				old = sd->vide.sdex;
				sd->vide.sdex =
				    realloc(old, sd->vide.NumberOfExtEntries * sizeof(MqtSampleDescriptionExt));
				if (sd->vide.sdex == NULL) {
					free(old);
					return MQT_RET_MALLOC_FAILED;
				}
				ret = MQT_RET_OK;
			}
			if (ret != MQT_RET_OK) {
				return ret;
			}
		}
		if (p - data != size - 8) {
			dmsg("ERROR:mqtFGetSampleDescriptionBody: boundary error\n");
			return MQT_RET_PARSE_ERR;
		}
	} else if (format == MQT_TYPE_RTP) {
		if ((n = mqtRead(fd, p, size - 8)) != size - 8) {
			return mqtFullReadErr(fd, n);
		}
		sd->hint.DescSize = size;
		sd->hint.DataFormat = format;
		bytencpy(sd->hint.Reserved, p, 6);
		p += 6;
		sd->hint.DataRefIndex = MQT_GET_UINT16(p);
		p += 2;
		sd->hint.Version = MQT_GET_UINT16(p);
		p += 2;
		sd->hint.LastCompatiVersion = MQT_GET_UINT16(p);
		p += 2;
		sd->hint.MaxPacketSize = MQT_GET_UINT32(p);
		p += 4;
		sd->hint.AddDataSize = size - 24;
		sd->hint.AddDataTable = malloc(sd->hint.AddDataSize);
		if (sd->hint.AddDataTable == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
		bytencpy(sd->hint.AddDataTable, p, sd->hint.AddDataSize);
	} else if (format == MQT_TYPE_TEXT) {
		if ((n = mqtRead(fd, p, size - 8)) != size - 8) {
			return mqtFullReadErr(fd, n);
		}
		sd->text.DescSize = size;
		sd->text.DataFormat = format;
		sd->text.Reserved1 = MQT_GET_UINT32(p);
		p += 4;
		sd->text.Reserved2 = MQT_GET_UINT16(p);
		p += 2;
		sd->text.DataRefIndex = MQT_GET_UINT16(p);
		p += 2;
		sd->text.DisplayFlags = MQT_GET_UINT32(p);
		p += 4;
		sd->text.TextJustification = MQT_GET_UINT32(p);
		p += 4;
		mqtGetColor(&p, &sd->text.BGColor);
		mqtGetRect(&p, &sd->text.DefaultTextBox);
		mqtGetScrpSTElement(&p, &sd->text.DefaultStyle);
		bytencpy(sd->text.DefaultFontName, p, *p + 1);
	} else {
		dmsg("invalid or not supported sample description data format: %d", data_format);
		dmsg("sdt_size:%d\n", size);
		return MQT_RET_MALFORMED_ATOM_TYPE;
	}
	free(data);
	return MQT_RET_OK;
}

void mqtGetPixAspRatioAtom(MqtPixAspRatioAtom *atom, u_int8_t **buf_p)
{
	u_int8_t *p = *buf_p;

	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	atom->hSpacing = MQT_GET_UINT32(p);
	p += 4;
	atom->vSpacing = MQT_GET_UINT32(p);
	p += 4;
	*buf_p = p;
}

static void mqtPrintRect(MqtRect *rect)
{
	printf("Rect.Top:%d Rect.Left:%d Rect.Bottom:%d Rect.Right:%d\n", rect->top, rect->left, rect->bottom,
	    rect->right);
}

static void mqtPrintScrpSTElement(MqtScrpSTElement *e)
{
	printf("ScrpStartChar:%d\n", e->ScrpStartChar);
	printf("ScrpHeight:%d\n", e->ScrpHeight);
	printf("ScrpAscent:%d\n", e->ScrpAscent);
	printf("ScrpFont:%d\n", e->ScrpFont);
	printf("ScrpFace:%d\n", e->ScrpFace);
	printf("TxFlags:%d\n", e->TxFlags);
	printf("ScrpSize:%d\n", e->ScrpSize);
	mqtPrintColor(&e->ScrpColor);
}

void mqtPrintSampleDescriptionAtom(MqtSampleDescriptionAtom *atom)
{
	MqtSampleDescriptionTable *sd;
	u_int32_t format;
	u_int32_t i, j;

	printf("[Sample Description Atom \"stsd\"]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->AtomType);
	printf(" size:%ld\n", atom->AtomSize);
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("NumberOfEntries:%d\n", atom->NumberOfEntries);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		sd = &atom->SampleDescriptionTable[i];
		format = sd->sdh.DataFormat;
		if (format == MQT_TYPE_EAT3 || format == MQT_TYPE_ATR3 || format == MQT_TYPE_DRMA
		    || format == MQT_TYPE_MP4A || format == MQT_TYPE_AT3) {
			printf("descsize:%d", sd->sdv1.desc.descSize);
			printf("dataFormat:%d[", sd->sdv1.desc.dataFormat);
			MQT_PRINT_TYPE(sd->sdv1.desc.dataFormat);
			printf("]\n");
			printf("resvd1:%d\n", sd->sdv1.desc.resvd1);
			printf("resvd2:%d\n", sd->sdv1.desc.resvd2);
			printf("dataRefIndex:%d\n", sd->sdv1.desc.dataRefIndex);
			printf("version:%d\n", sd->sdv1.desc.version);
			printf("revlevel:%d\n", sd->sdv1.desc.revlevel);
			printf("vender:%d\n", sd->sdv1.desc.vendor);
			printf("numChannels:%d\n", sd->sdv1.desc.numChannels);
			printf("sampleSize:%d\n", sd->sdv1.desc.sampleSize);
			printf("compressionID:%d\n", sd->sdv1.desc.compressionID);
			printf("packetSize:%d\n", sd->sdv1.desc.packetSize);
			printf("sampleRate:");
			MQT_PRINT_FIXED(sd->sdv1.desc.sampleRate);
			printf("\n");
			printf("samplesPerPacket:%d\n", sd->sdv1.samplesPerPacket);
			printf("bytesPerPacket:%d\n", sd->sdv1.bytesPerPacket);
			printf("bytesPerFrame:%d\n", sd->sdv1.bytesPerFrame);
			printf("bytesPerSample:%d\n", sd->sdv1.bytesPerSample);
			printf("--- MQT Extension Area ---\n");
			printf("NumberOfExtEntries:%d\n", sd->sdv1.NumberOfExtEntries);
			for (j = 0; j < sd->sdv1.NumberOfExtEntries; j++) {
				printf("Index[%d]\n", j + 1);
				if (sd->sdv1.sdex[j].base.type == MQT_TYPE_WAVE) {
					mqtPrintDecompParamsAtom((MqtDecompParamsAtom *)&sd->sdv1.sdex[j], format);
				}
			}
		} else if (format == MQT_TYPE_MP4V_UPPER || format == MQT_TYPE_EM4V || format == MQT_TYPE_DRMV
		    || format == MQT_TYPE_JPEG || format == MQT_TYPE_MP4V) {
			printf("descSize:%d\n", sd->vide.DescSize);
			printf("dataFormat:%d[", sd->vide.DataFormat);
			MQT_PRINT_TYPE(sd->vide.DataFormat);
			printf("]\n");
			printf("resvd1:%d\n", sd->vide.Reserved1);
			printf("resvd2:%d\n", sd->vide.Reserved2);
			printf("dataRefIndex:%d\n", sd->vide.DataRefIndex);
			printf("Version:%d\n", sd->vide.Version);
			printf("RevisionalLevel:%d\n", sd->vide.RevisionLevel);
			printf("dataVendor:%d[", sd->vide.Vendor);
			MQT_PRINT_TYPE(sd->vide.Vendor);
			printf("]\n");
			printf("TemporalQuality:%d\n", sd->vide.TemporalQuality);
			printf("SpatialQuality:%d\n", sd->vide.SpatialQuality);
			printf("Width:%d\n", sd->vide.Width);
			printf("Height:%d\n", sd->vide.Height);
			printf("HorizontalResolution:");
			MQT_PRINT_FIXED(sd->vide.HorizontalResolution);
			printf("\n");
			printf("VerticalResolution:");
			MQT_PRINT_FIXED(sd->vide.VerticalResolution);
			printf("\n");
			printf("DataSize:%d\n", sd->vide.DataSize);
			printf("FrameCount:%d\n", sd->vide.FrameCount);
			printf("CompressorName:");
			printStr255(sd->vide.CompressorName);
			printf("Depth:%d\n", sd->vide.Depth);
			printf("ColorTableID:%d\n", sd->vide.ColorTableID);
			printf("--- MQT Extension Area ---\n");
			printf("NumberOfExtEntries:%d\n", sd->vide.NumberOfExtEntries);
			for (j = 0; j < sd->vide.NumberOfExtEntries; j++) {
				printf("Index[%d]\n", j + 1);
				if (sd->vide.sdex[j].base.type == MQT_TYPE_FRMA) {
					mqtPrintAudioFormatAtom((MqtAudioFormatAtom *)&sd->vide.sdex[j]);
				} else if (sd->vide.sdex[j].base.type == MQT_TYPE_ESDS) {
					mqtPrintESDescAtom((MqtESDescAtom *)&sd->vide.sdex[j]);
				} else if (sd->vide.sdex[j].base.type == MQT_TYPE_SINF) {
					mqtPrintSecInfoDescAtom((MqtSecInfoDescAtom *)&sd->vide.sdex[j]);
				} else if (sd->vide.sdex[j].base.type == MQT_TYPE_PASP) {
					mqtPrintPixAspRatioAtom((MqtPixAspRatioAtom *)&sd->vide.sdex[j]);
				}
			}
		} else if (format == MQT_TYPE_RTP) {
			printf("descSize:%d\n", sd->hint.DescSize);
			printf("dataFormat:%d[", sd->hint.DataFormat);
			MQT_PRINT_TYPE(sd->hint.DataFormat);
			printf("]\n");
			printf("Reserved:");
			bytendump(sd->hint.Reserved, 6);
			printf("dataRefIndex:%d\n", sd->hint.DataRefIndex);
			printf("Hint track version:%d\n", sd->hint.Version);
			printf("Last compatible hint track version:%d\n", sd->hint.LastCompatiVersion);
			printf("MaxPacketSize:%d\n", sd->hint.MaxPacketSize);
			printf("Additional data table(%d):\n", sd->hint.AddDataSize);
			bytendump(sd->hint.AddDataTable, sd->hint.AddDataSize);
		} else if (format == MQT_TYPE_TEXT) {
			printf("descSize:%d\n", sd->text.DescSize);
			printf("dataFormat:%d[", sd->text.DataFormat);
			MQT_PRINT_TYPE(sd->text.DataFormat);
			printf("]\n");
			printf("Reserved1:0x%08x\n", sd->text.Reserved1);
			printf("Reserved2:0x%04x\n", sd->text.Reserved2);
			printf("DataRefIndex:%d\n", sd->text.DataRefIndex);
			printf("DisplayFlags:0x%08x\n", sd->text.DisplayFlags);
			printf("TextJustification:0x%08x\n", sd->text.TextJustification);
			mqtPrintColor(&sd->text.BGColor);
			mqtPrintRect(&sd->text.DefaultTextBox);
			mqtPrintScrpSTElement(&sd->text.DefaultStyle);
			printf("DefaultFontName:");
			printStr255(sd->text.DefaultFontName);
		} else {
			printf("invalid or not supported sample description data format: %d[", format);
			MQT_PRINT_TYPE(format);
			printf("]\n");
			return;
		}
	}
}

void mqtPrintPixAspRatioAtom(MqtPixAspRatioAtom *atom)
{
	printf("size:%d", atom->size);
	printf("type:%d[", atom->type);
	MQT_PRINT_TYPE(atom->type);
	printf("]\n");
	printf("hSpacing:%d\n", atom->hSpacing);
	printf("vSpacing:%d\n", atom->vSpacing);
}

/* Reads the sample description atom of the track at offset, allocating its table. */
mqt_ret_t mqtExtractSampleDescriptionAtom(int fd, u_int64_t offset, MqtSampleDescriptionAtom *atom)
{
	MqtSampleDescriptionHeader sdh;
	u_int64_t pos;
	mqt_ret_t ret;
	u_int32_t i;

	ret = mqtFGetSampleDescriptionAtomHeader(fd, offset, atom);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	atom->SampleDescriptionTable = malloc(atom->NumberOfEntries * sizeof(MqtSampleDescriptionTable));
	for (i = 0; i < atom->NumberOfEntries; i++) {
		pos = lseek(fd, 0, SEEK_CUR);
		ret = mqtFGetSampleDescriptionHeader(fd, &sdh);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		lseek(fd, pos, SEEK_SET);
		ret = mqtFGetSampleDescriptionBody(fd, &atom->SampleDescriptionTable[i], sdh.DataFormat);
		if (ret != MQT_RET_OK) {
			dmsg("res :%d\n", ret);
			return ret;
		}
	}
	return MQT_RET_OK;
}

/* Frees what mqtExtractSampleDescriptionAtom() allocated; the extensions of a hint description are not known. */
void mqtFreeSampleDescriptionAtom(MqtSampleDescriptionAtom *atom)
{
	MqtSoundDescriptionV1 *sdv1;
	MqtSampleDescriptionVIDE *vide;
	u_int32_t format;
	u_int32_t i, j;

	if (atom == NULL || atom->SampleDescriptionTable == NULL) {
		return;
	}
	for (i = 0; i < atom->NumberOfEntries; i++) {
		format = atom->SampleDescriptionTable[i].sdh.DataFormat;
		if (format == MQT_TYPE_AT3 || format == MQT_TYPE_DRMA) {
			sdv1 = &atom->SampleDescriptionTable[i].sdv1;
			if (sdv1->sdex != NULL) {
				mqtFreeDecompParamsAtom((MqtDecompParamsAtom *)sdv1->sdex);
			}
			free(sdv1->sdex);
		} else if (format == MQT_TYPE_MP4V || format == MQT_TYPE_DRMV || format == MQT_TYPE_JPEG) {
			vide = &atom->SampleDescriptionTable[i].vide;
			if (vide->sdex != NULL) {
				for (j = 0; j < vide->NumberOfExtEntries; j++) {
					if (vide->sdex[j].base.type == MQT_GET_UINT32("sinf")) {
						mqtFreeSecInfoDescAtom((MqtSecInfoDescAtom *)&vide->sdex[j]);
						break;
					}
				}
			}
			free(vide->sdex);
		} else if (format != MQT_TYPE_TEXT) {
			dmsg("WARNING:mqtFreeSampleDescriptionAtom:unknown format.\n");
		}
	}
	free(atom->SampleDescriptionTable);
}

/* Reads the number of entries of the time-to-sample atom of the track at offset. */
mqt_ret_t mqtFGetTimeToSampleCount(int fd, u_int64_t offset, u_int32_t *count)
{
	AtomSizeAndType st;
	u_int8_t buf[4];
	u_int64_t atom_offset;
	mqt_ret_t ret;
	int n;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/stbl/stts;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, 12, SEEK_CUR);
	if ((n = mqtRead(fd, buf, 4)) != 4) {
		return mqtFullReadErr(fd, n);
	}
	*count = MQT_GET_UINT32(buf);
	return MQT_RET_OK;
}

/* Reads the time-to-sample atom of the track at offset into the table the caller allocated. */
mqt_ret_t mqtFGetTimeToSampleAtom(int fd, u_int64_t offset, MqtTimeToSampleAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t buf[32];
	u_int64_t atom_offset;
	u_int8_t *p = buf;
	mqt_ret_t ret;
	int n;
	u_int32_t i;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/stbl/stts;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if ((n = mqtRead(fd, p, 16)) != 16) {
		return mqtFullReadErr(fd, n);
	}
	atom->AtomSize = st.atom_size;
	atom->AtomType = MQT_GET_UINT32(st.atom_type);
	p += 8;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->NumberOfEntries = MQT_GET_UINT32(p);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		p = buf;
		if ((n = mqtRead(fd, p, 8)) != 8) {
			return mqtFullReadErr(fd, n);
		}
		atom->TimeToSampleTable[i].SampleCount = MQT_GET_UINT32(p);
		p += 4;
		atom->TimeToSampleTable[i].SampleDuration = MQT_GET_UINT32(p);
	}
	return MQT_RET_OK;
}

void mqtPrintTimeToSampleAtom(MqtTimeToSampleAtom *atom)
{
	u_int32_t i;

	printf("[Time-to-sample Atom \"stts\"]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->AtomType);
	printf(" size:%d\n", atom->AtomSize);
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("NumberOfEntries:%d\n", atom->NumberOfEntries);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		printf("SampleCount:%d ", atom->TimeToSampleTable[i].SampleCount);
		printf("SmapleDuration:%d\n", atom->TimeToSampleTable[i].SampleDuration);
	}
}

/* Reads the time-to-sample atom of the track at offset, allocating its table. */
mqt_ret_t mqtExtractTimeToSampleAtom(int fd, u_int64_t offset, MqtTimeToSampleAtom *atom)
{
	u_int32_t count;
	mqt_ret_t ret;

	ret = mqtFGetTimeToSampleCount(fd, offset, &count);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	atom->TimeToSampleTable = malloc(count * sizeof(MqtTimeToSampleTable));
	ret = mqtFGetTimeToSampleAtom(fd, offset, atom);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return MQT_RET_OK;
}

void mqtFreeTimeToSampleAtom(MqtTimeToSampleAtom *atom)
{
	if (atom != NULL) {
		free(atom->TimeToSampleTable);
	}
}

/* Reads the number of entries of the sync sample atom of the track at offset. */
mqt_ret_t mqtFGetSyncSampleCount(int fd, u_int64_t offset, u_int32_t *count)
{
	AtomSizeAndType st;
	u_int8_t buf[4];
	u_int64_t atom_offset;
	mqt_ret_t ret;
	int n;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/stbl/stss;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, 12, SEEK_CUR);
	if ((n = mqtRead(fd, buf, 4)) != 4) {
		return mqtFullReadErr(fd, n);
	}
	*count = MQT_GET_UINT32(buf);
	return MQT_RET_OK;
}

/* Reads the sync sample atom of the track at offset into the table the caller allocated. */
mqt_ret_t mqtFGetSyncSampleAtom(int fd, u_int64_t offset, MqtSyncSampleAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t buf[32];
	u_int64_t atom_offset;
	u_int8_t *p = buf;
	mqt_ret_t ret;
	int n;
	u_int32_t i;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/stbl/stss;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if ((n = mqtRead(fd, p, 16)) != 16) {
		return mqtFullReadErr(fd, n);
	}
	atom->AtomSize = st.atom_size;
	atom->AtomType = MQT_GET_UINT32(st.atom_type);
	p += 8;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->NumberOfEntries = MQT_GET_UINT32(p);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		p = buf;
		if ((n = mqtRead(fd, p, 4)) != 4) {
			return mqtFullReadErr(fd, n);
		}
		atom->SyncSampleTable[i] = MQT_GET_UINT32(p);
		p += 4;
	}
	return MQT_RET_OK;
}

void mqtPrintSyncSampleAtom(MqtSyncSampleAtom *atom)
{
	u_int32_t i;

	printf("[Sync sample Atom \"stss\"]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->AtomType);
	printf(" size:%d\n", atom->AtomSize);
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("NumberOfEntries:%d\n", atom->NumberOfEntries);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		printf("SampleCount:%ld\n", atom->SyncSampleTable[i]);
	}
}

/* Reads the sync sample atom of the track at offset, allocating its table. */
mqt_ret_t mqtExtractSyncSampleAtom(int fd, u_int64_t offset, MqtSyncSampleAtom *atom)
{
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

void mqtFreeSyncSampleAtom(MqtSyncSampleAtom *atom)
{
	if (atom != NULL) {
		free(atom->SyncSampleTable);
	}
}

/* Reads the number of entries of the sample-to-chunk atom of the track at offset. */
mqt_ret_t mqtFGetSampleToChunkCount(int fd, u_int64_t offset, u_int32_t *count)
{
	AtomSizeAndType st;
	u_int8_t buf[4];
	u_int64_t atom_offset;
	mqt_ret_t ret;
	int n;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/stbl/stsc;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, 12, SEEK_CUR);
	if ((n = mqtRead(fd, buf, 4)) != 4) {
		return mqtFullReadErr(fd, n);
	}
	*count = MQT_GET_UINT32(buf);
	return MQT_RET_OK;
}

/* Reads the sample-to-chunk atom of the track at offset into the table the caller allocated. */
mqt_ret_t mqtFGetSampleToChunkAtom(int fd, u_int64_t offset, MqtSampleToChunkAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t buf[32];
	u_int64_t atom_offset;
	u_int8_t *p = buf;
	mqt_ret_t ret;
	int n;
	u_int32_t i;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/stbl/stsc;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if ((n = mqtRead(fd, p, 16)) != 16) {
		return mqtFullReadErr(fd, n);
	}
	atom->AtomSize = st.atom_size;
	atom->AtomType = MQT_GET_UINT32(st.atom_type);
	p += 8;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->NumberOfEntries = MQT_GET_UINT32(p);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		p = buf;
		if ((n = mqtRead(fd, p, 12)) != 12) {
			return mqtFullReadErr(fd, n);
		}
		atom->SampleToChunkTable[i].FirstChunk = MQT_GET_UINT32(p);
		p += 4;
		atom->SampleToChunkTable[i].SamplePerChunk = MQT_GET_UINT32(p);
		p += 4;
		atom->SampleToChunkTable[i].SampleDescriptionID = MQT_GET_UINT32(p);
	}
	return MQT_RET_OK;
}

void mqtPrintSampleToChunkAtom(MqtSampleToChunkAtom *atom)
{
	u_int32_t i;

	printf("[Sample-to-chunk Atom \"stsc\"]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->AtomType);
	printf(" size:%d\n", atom->AtomSize);
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("NumberOfEntries:%d\n", atom->NumberOfEntries);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		printf("FirstChunk:%ld\t", atom->SampleToChunkTable[i].FirstChunk);
		printf("SamplePerChunk:%ld\t", atom->SampleToChunkTable[i].SamplePerChunk);
		printf("SampleDescriptionID:%ld\n", atom->SampleToChunkTable[i].SampleDescriptionID);
	}
}

/* Reads the sample-to-chunk atom of the track at offset, allocating its table. */
mqt_ret_t mqtExtractSampleToChunkAtom(int fd, u_int64_t offset, MqtSampleToChunkAtom *atom)
{
	u_int32_t count;
	mqt_ret_t ret;

	ret = mqtFGetSampleToChunkCount(fd, offset, &count);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	atom->SampleToChunkTable = malloc(count * sizeof(MqtSampleToChunkTable));
	ret = mqtFGetSampleToChunkAtom(fd, offset, atom);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return MQT_RET_OK;
}

void mqtFreeSampleToChunkAtom(MqtSampleToChunkAtom *atom)
{
	if (atom != NULL) {
		free(atom->SampleToChunkTable);
	}
}

/* Reads the number of entries of the sample size atom of the track at offset. */
mqt_ret_t mqtFGetSampleSizeCount(int fd, u_int64_t offset, u_int32_t *count)
{
	AtomSizeAndType st;
	u_int8_t buf[4];
	u_int64_t atom_offset;
	mqt_ret_t ret;
	int n;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/stbl/stsz;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, 16, SEEK_CUR);
	if ((n = mqtRead(fd, buf, 4)) != 4) {
		return mqtFullReadErr(fd, n);
	}
	*count = MQT_GET_UINT32(buf);
	return MQT_RET_OK;
}

/* Reads the sample size atom of the track at offset; its table, if it has one, into the one the caller allocated. */
mqt_ret_t mqtFGetSampleSizeAtom(int fd, u_int64_t offset, MqtSampleSizeAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t buf[32];
	u_int64_t atom_offset;
	u_int8_t *p = buf;
	mqt_ret_t ret;
	int n;
	u_int32_t i;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/stbl/stsz;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if ((n = mqtRead(fd, p, 20)) != 20) {
		return mqtFullReadErr(fd, n);
	}
	atom->AtomSize = st.atom_size;
	atom->AtomType = MQT_GET_UINT32(st.atom_type);
	p += 8;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->SampleSize = MQT_GET_UINT32(p);
	p += 4;
	atom->NumberOfEntries = MQT_GET_UINT32(p);
	if (atom->SampleSize == 0) {
		for (i = 0; i < atom->NumberOfEntries; i++) {
			p = buf;
			if ((n = mqtRead(fd, p, 4)) != 4) {
				return mqtFullReadErr(fd, n);
			}
			atom->SampleSizeTable[i] = MQT_GET_UINT32(p);
			p += 4;
		}
	}
	return MQT_RET_OK;
}

void mqtPrintSampleSizeAtom(MqtSampleSizeAtom *atom)
{
	u_int32_t i;

	printf("[Sample Size Atom \"stsz\"]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->AtomType);
	printf(" size:%d\n", atom->AtomSize);
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("SampleSize:%d\n", atom->SampleSize);
	printf("NumberOfEntries:%d\n", atom->NumberOfEntries);
	if (atom->SampleSize == 0) {
		for (i = 0; i < atom->NumberOfEntries; i++) {
			printf("sample size:%ld\n", atom->SampleSizeTable[i]);
		}
	}
}

/* Reads the sample size atom of the track at offset, allocating its table. */
mqt_ret_t mqtExtractSampleSizeAtom(int fd, u_int64_t offset, MqtSampleSizeAtom *atom)
{
	u_int32_t count;
	mqt_ret_t ret;

	ret = mqtFGetSampleSizeCount(fd, offset, &count);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	atom->SampleSizeTable = malloc(count * sizeof(u_int32_t));
	ret = mqtFGetSampleSizeAtom(fd, offset, atom);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return MQT_RET_OK;
}

void mqtFreeSampleSizeAtom(MqtSampleSizeAtom *atom)
{
	if (atom != NULL) {
		free(atom->SampleSizeTable);
	}
}

/* Reads the number of entries of the chunk offset atom of the track at offset. */
mqt_ret_t mqtFGetChunkOffsetCount(int fd, u_int64_t offset, u_int32_t *count)
{
	AtomSizeAndType st;
	u_int8_t buf[4];
	u_int64_t atom_offset;
	mqt_ret_t ret;
	int n;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/stbl/stco;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, 12, SEEK_CUR);
	if ((n = mqtRead(fd, buf, 4)) != 4) {
		return mqtFullReadErr(fd, n);
	}
	*count = MQT_GET_UINT32(buf);
	return MQT_RET_OK;
}

/* Reads the chunk offset atom of the track at offset into the table the caller allocated. */
mqt_ret_t mqtFGetChunkOffsetAtom(int fd, u_int64_t offset, MqtChunkOffsetAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t buf[32];
	u_int64_t atom_offset;
	u_int8_t *p = buf;
	mqt_ret_t ret;
	int n;
	u_int32_t i;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/stbl/stco;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if ((n = mqtRead(fd, p, 16)) != 16) {
		return mqtFullReadErr(fd, n);
	}
	atom->AtomSize = st.atom_size;
	atom->AtomType = MQT_GET_UINT32(st.atom_type);
	p += 8;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->NumberOfEntries = MQT_GET_UINT32(p);
	for (i = 0; i < atom->NumberOfEntries; i++) {
		p = buf;
		if ((n = mqtRead(fd, p, 4)) != 4) {
			return mqtFullReadErr(fd, n);
		}
		atom->ChunkOffsetTable[i] = MQT_GET_UINT32(p);
		p += 4;
	}
	return MQT_RET_OK;
}

void mqtPrintChunkOffsetAtom(MqtChunkOffsetAtom *atom)
{
	u_int32_t i, j;

	printf("[Chunk Offset Atom \"stco\"]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->AtomType);
	printf(" size:%d\n", atom->AtomSize);
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("NumberOfEntries:%d\n", atom->NumberOfEntries);
	for (i = 0; i < atom->NumberOfEntries;) {
		printf("chunk[%3d] offset ", i);
		for (j = 0; j < 7 && i < atom->NumberOfEntries; j++, i++) {
			printf("%8ld", atom->ChunkOffsetTable[i]);
		}
		printf("\n");
	}
}

/* Reads the chunk offset atom of the track at offset, allocating its table. */
mqt_ret_t mqtExtractChunkOffsetAtom(int fd, u_int64_t offset, MqtChunkOffsetAtom *atom)
{
	u_int32_t count;
	mqt_ret_t ret;

	ret = mqtFGetChunkOffsetCount(fd, offset, &count);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	atom->ChunkOffsetTable = malloc(count * sizeof(u_int32_t));
	ret = mqtFGetChunkOffsetAtom(fd, offset, atom);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return MQT_RET_OK;
}

void mqtFreeChunkOffsetAtom(MqtChunkOffsetAtom *atom)
{
	if (atom != NULL) {
		free(atom->ChunkOffsetTable);
	}
}

/* Reads the length of the text of the session description atom of the track at offset. */
mqt_ret_t mqtFGetSDPSize(int fd, u_int64_t offset, u_int32_t *size)
{
	AtomSizeAndType st;
	u_int8_t buf[4];
	u_int64_t atom_offset;
	mqt_ret_t ret;
	int n;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "udta/hnti/sdp ;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if ((n = mqtRead(fd, buf, 4)) != 4) {
		return mqtFullReadErr(fd, n);
	}
	*size = MQT_GET_UINT32(buf) - 8;
	return MQT_RET_OK;
}

/* Reads the session description atom of the track at offset; the text goes to the buffer the caller allocated. */
mqt_ret_t mqtFGetSDPAtom(int fd, u_int64_t offset, MqtSDPAtom *atom)
{
	AtomSizeAndType st;
	u_int8_t buf[1024];
	u_int64_t atom_offset;
	u_int8_t *p = buf;
	u_int8_t *text;
	u_int32_t len;
	mqt_ret_t ret;
	int n;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "udta/hnti/sdp ;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if ((n = mqtRead(fd, p, 8)) != 8) {
		return mqtFullReadErr(fd, n);
	}
	atom->AtomSize = MQT_GET_UINT32(p);
	p += 4;
	atom->AtomType = MQT_GET_UINT32(p);
	len = atom->AtomSize - 8;
	text = atom->data;
	while (len != 0) {
		/* NOTE: bug: a read of the whole text is expected, so a text longer than 1024 bytes fails */
		n = mqtRead(fd, text, len > 1024 ? 1024 : len);
		if (n != len) {
			return mqtFullReadErr(fd, len);
		}
		text += n;
		len -= n;
	}
	return MQT_RET_OK;
}

void mqtPrintSDPAtom(MqtSDPAtom *atom)
{
	printf("[SDP Atom \"sdp \"]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->AtomType);
	printf(" size:%d\n", atom->AtomSize);
	printf("sdp:%s\n", atom->data);
}

/* Reads the profile atom at the file position, which is left where it was. */
mqt_ret_t mqtExtractProfileAtom(int fd, MqtProfileAtom *atom)
{
	AtomSizeAndType st;
	u_int64_t pos;
	u_int8_t *data;
	u_int8_t *p;
	mqt_ret_t ret;
	int n;
	u_int32_t i;

	pos = lseek(fd, 0, SEEK_CUR);
	ret = mqtFGlanceAtomSizeAndType(fd, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if (MQT_GET_UINT32(st.atom_type) != MQT_TYPE_PRFL) {
		return MQT_RET_PARSE_ERR;
	}
	data = malloc(st.atom_size);
	if (data == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	if ((n = mqtRead(fd, data, st.atom_size)) != st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	p = data;
	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	atom->Version = *p;
	p++;
	bytencpy(atom->Flags, p, 3);
	p += 3;
	atom->FeatureRecordCount = MQT_GET_UINT32(p);
	p += 4;
	atom->FeatureRecordList = malloc(atom->FeatureRecordCount * sizeof(FeatureRecord));
	if (atom->FeatureRecordList == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	for (i = 0; i < atom->FeatureRecordCount; i++) {
		atom->FeatureRecordList[i].TrackID = MQT_GET_UINT32(p);
		p += 4;
		atom->FeatureRecordList[i].SubPartID = MQT_GET_UINT32(p);
		p += 4;
		atom->FeatureRecordList[i].Feature = MQT_GET_UINT32(p);
		p += 4;
		atom->FeatureRecordList[i].Value = MQT_GET_UINT32(p);
		p += 4;
	}
	free(data);
	lseek(fd, pos, SEEK_SET);
	return MQT_RET_OK;
}

void mqtFreeProfileAtom(MqtProfileAtom *atom)
{
	if (atom != NULL) {
		free(atom->FeatureRecordList);
	}
}

void mqtPrintProfileAtom(MqtProfileAtom *atom)
{
	u_int32_t i;

	printf("[Profile Atom \"prfl\"]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->type);
	printf(" size:%ld\n", atom->size);
	printf("Version:%d\n", atom->Version);
	printf("Flags:");
	bytendump(atom->Flags, 3);
	printf("FeatureRecordCount:%d\n", atom->FeatureRecordCount);
	for (i = 0; i < atom->FeatureRecordCount; i++) {
		printf("%d\n", atom->FeatureRecordList[i].TrackID);
		printf("%d:", atom->FeatureRecordList[i].SubPartID);
		MQT_PRINT_TYPE(atom->FeatureRecordList[i].SubPartID);
		printf("\n");
		printf("%d:", atom->FeatureRecordList[i].Feature);
		MQT_PRINT_TYPE(atom->FeatureRecordList[i].Feature);
		printf("\n");
		printf("%d\n", atom->FeatureRecordList[i].Value);
	}
}

/* Reads the file type compatibility atom at the file position. */
mqt_ret_t mqtFGetFileTypeCompAtom(int fd, MqtFileTypeCompAtom *atom)
{
	u_int8_t buf[32];
	AtomSizeAndType st;
	u_int8_t *p;
	mqt_ret_t ret;
	int n;

	ret = mqtFGlanceAtomSizeAndType(fd, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if ((n = mqtRead(fd, buf, st.atom_size)) != st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	p = buf;
	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	p += 4;
	atom->MajorBrand = MQT_GET_UINT32(p);
	p += 4;
	atom->MinorVersion = MQT_GET_UINT32(p);
	p += 4;
	atom->CompatibleBrand1 = MQT_GET_UINT32(p);
	p += 4;
	atom->CompatibleBrand2 = MQT_GET_UINT32(p);
	return MQT_RET_OK;
}

void mqtPrintFileTypeCompAtom(MqtFileTypeCompAtom *atom)
{
	printf("[File Type Compatibility Atom \"ftyp\"]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->type);
	printf(" size:%ld\n", atom->size);
	printf("MajorBrand:");
	MQT_PRINT_TYPE(atom->MajorBrand);
	printf("\n");
	printf("MinorVersion:");
	MQT_PRINT_TYPE(atom->MinorVersion);
	printf("\n");
	printf("CompatibleBrand1:");
	MQT_PRINT_TYPE(atom->CompatibleBrand1);
	printf("\n");
	printf("CompatibleBrand2:");
	MQT_PRINT_TYPE(atom->CompatibleBrand2);
	printf("\n");
}

mqt_ret_t mqtExtractFileTypeCompAtom(int fd, MqtFileTypeCompAtom *atom)
{
	return mqtFGetFileTypeCompAtom(fd, atom);
}

/* Reads the atom at the file position, of a type the library does not know, with its body. */
mqt_ret_t mqtFGetDefaultAtom(int fd, MqtDefaultAtom *atom)
{
	u_int8_t buf[8];
	u_int8_t *p = buf;
	int n;

	if ((n = mqtRead(fd, p, 8)) != 8) {
		return mqtFullReadErr(fd, n);
	}
	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	atom->data_size = atom->size - 8;
	atom->data = malloc(atom->data_size);
	if (atom->data == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	if ((n = mqtRead(fd, atom->data, atom->data_size)) != atom->data_size) {
		return mqtFullReadErr(fd, n);
	}
	return MQT_RET_OK;
}

mqt_ret_t mqtPrintDefaultAtom(MqtDefaultAtom *atom)
{
	printf("[Default Atom]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->type);
	printf(" size:%d\n", atom->size);
	printf("data size:%d\n", atom->data_size);
	bytendump(atom->data, atom->data_size);
	return MQT_RET_OK;
}

/* Reads the header of the container atom at the file position. */
mqt_ret_t mqtFGetContainerAtom(int fd, MqtBaseAtom *atom)
{
	u_int8_t buf[8];
	u_int8_t *p = buf;

	mqtRead(fd, p, 8);
	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	return MQT_RET_OK;
}

mqt_ret_t mqtPrintContainerAtom(MqtBaseAtom *atom)
{
	printf("[Container Atom]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->type);
	printf(" size:%d\n", atom->size);
	return MQT_RET_OK;
}

/* Reads the header of the media data atom at the file position, and where it is. */
mqt_ret_t mqtFGetMediaDataAtom(int fd, MqtMediaDataAtom *atom)
{
	u_int8_t buf[8];
	u_int8_t *p = buf;
	int n;

	atom->offset = lseek(fd, 0, SEEK_CUR);
	if ((n = mqtRead(fd, p, 8)) != 8) {
		return mqtFullReadErr(fd, n);
	}
	atom->size = MQT_GET_UINT32(p);
	p += 4;
	atom->type = MQT_GET_UINT32(p);
	if (atom->size == 1) {
		p = buf;
		mqtRead(fd, p, 8);
		atom->atom_size_ext_upper = MQT_GET_UINT32(p);
		atom->atom_size_ext_lower = MQT_GET_UINT32(p); /* NOTE: bug: the upper half again, p is not advanced */
	}
	atom->infd = fd;
	return MQT_RET_OK;
}

mqt_ret_t mqtPrintMediaDataAtom(MqtMediaDataAtom *atom)
{
	printf("[Media Data Atom]\n");
	printf("type:");
	MQT_PRINT_TYPE(atom->type);
	printf(" size:%d ", atom->size);
	printf("offset:%ld\n", (long)atom->offset);
	return MQT_RET_OK;
}
