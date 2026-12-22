/*
 * The parser of the QT library: walks the atoms of an MQT file by their path ("mdia/minf/stbl/stsd;"), reads the
 * attributes of the tracks and the sample tables of a media, and converts between times, samples, chunks and
 * offsets to read the media data.
 */
#include <sys/types.h>
#include <string.h>
#include <unistd.h>

#include "mqtinf_p.h"
#include "common/mqt_common.h"
#include "common/mqt_sys.h"

static void mqtInitMediaAccess(MqtMediaAccess *rma);

/*
 * Finds the extension atom of the given type of the sample description at offset and returns its offset in
 * *ext_offset; the file position is kept.
 */
mqt_ret_t mqtFGetSampleDescExtOffset(int fd, u_int64_t offset, u_int32_t type, u_int64_t *ext_offset)
{
	mqt_ret_t ret;
	AtomSizeAndType st;
	u_int32_t format;
	u_int32_t size;

	*ext_offset = lseek(fd, offset, SEEK_SET);
	ret = mqtFGlanceAtomSizeAndType(fd, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	format = MQT_GET_UINT32(st.atom_type);
	if (format == MQT_TYPE_AT3 || format == MQT_TYPE_DRMA) {
		lseek(fd, 52, SEEK_CUR);
	} else if (format == MQT_TYPE_MP4V || format == MQT_TYPE_DRMV) {
		lseek(fd, 86, SEEK_CUR);
	} else {
		dmsg("mqtFGetSampleDescExtOffset: SampleDescription Extension %s is not supported.\n", st.atom_type);
		return MQT_RET_NOT_SUPPORTED;
	}
	size = st.atom_size;
	while (size != 0) {
		ret = mqtFGlanceAtomSizeAndType(fd, &st);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		if (type == MQT_GET_UINT32(st.atom_type)) {
			*ext_offset = lseek(fd, 0, SEEK_CUR);
			break;
		}
		/* NOTE: bug: the file position is not moved to the next atom */
		size -= st.atom_size;
	}
	if (size == 0) {
		return MQT_RET_NOT_FOUND;
	}
	return MQT_RET_OK;
}

/* Returns the size of all the samples of a media. */
u_int64_t mqtCountDataSize(MqtSampleSizeAtom *stsz)
{
	u_int64_t total = 0;
	u_int32_t i;

	if (stsz->SampleSize == 0) {
		for (i = 0; i < stsz->NumberOfEntries; i++) {
			total += stsz->SampleSizeTable[i];
		}
	} else {
		total = stsz->SampleSize * stsz->NumberOfEntries;
	}
	return total;
}

/* Counts the atoms in the next size bytes of the file; the file position is kept. */
mqt_ret_t mqtFCountChildAtoms(int fd, u_int32_t size, u_int32_t *num)
{
	mqt_ret_t ret;
	AtomSizeAndType st;
	u_int64_t body_size;
	u_int32_t header_size;
	u_int32_t total = 0;
	u_int32_t count = 0;
	u_int64_t pos;

	pos = lseek(fd, 0, SEEK_CUR);
	while (total < size) {
		ret = mqtFGetAtomSizeAndType(fd, &st, &header_size);
		if (ret != MQT_RET_OK) {
			break;
		}
		total += header_size;
		if (mqtFSeekForAtomEnd(fd, &st, header_size, &body_size) != ret) {
			dmsg("mqtFCountChildAtoms():mqtFSeekForAtomEnd() failed\n");
			return MQT_RET_FILE_SEEK_ERR;
		}
		total += body_size;
		count++;
	}
	lseek(fd, pos, SEEK_SET);
	*num = count;
	return MQT_RET_OK;
}

/*
 * Finds the decompression parameters ('wave') of the ATRAC3 sample description of the track at offset, and leaves
 * the file position at their body.
 */
mqt_ret_t mqtFSeekDecompressionParams(int fd, u_int64_t offset, u_int64_t *stsd_offset, AtomSizeAndType *st)
{
	mqt_ret_t ret;
	u_char buf[4];
	u_char *p;
	u_int32_t header_size;
	int n;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/stbl/stsd;", stsd_offset, st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, 12, SEEK_CUR);
	p = buf;
	if ((n = mqtRead(fd, p, 4)) != 4) {
		return mqtFullReadErr(fd, n);
	}
	if (MQT_GET_UINT32(p) != 1) {
		dmsg("warning: not supported case1 in mqtFSeekDecompressionParams()\n");
		return MQT_RET_NOT_SUPPORTED;
	}
	ret = mqtFGetAtomSizeAndType(fd, st, &header_size);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if (MQT_GET_UINT32(st->atom_type) != MQT_TYPE_EAT3) {
		dmsg("warning: not supported case2 in mqtFSeekDecompressionParams()\n");
		return MQT_RET_NOT_SUPPORTED;
	}
	lseek(fd, 44, SEEK_CUR);
	ret = mqtFGetAtomSizeAndType(fd, st, &header_size);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if (MQT_GET_UINT32(st->atom_type) != MQT_TYPE_WAVE) {
		return MQT_RET_NOT_FOUND;
	}
	return ret;
}

/* Returns the offset of the atom after the one st describes, whose body starts at the file position. */
u_int64_t mqtFCalcNextAtomOffset(int fd, AtomSizeAndType *st)
{
	u_int64_t pos;
	u_int64_t next;

	pos = lseek(fd, 0, SEEK_CUR);
	switch (st->atom_size) {
	case 0:
		next = lseek(fd, 0, SEEK_END);
		lseek(fd, pos, SEEK_SET);
		break;
	case 1:
		next = pos + ((u_int64_t)st->atom_size_ext_upper << 32) + st->atom_size_ext_lower;
		break;
	default:
		next = st->atom_size + pos;
		break;
	}
	return next;
}

/* Reads the size and type of the atom at the file position into st; the file position is kept. */
mqt_ret_t mqtFGlanceAtomSizeAndType(int fd, AtomSizeAndType *st)
{
	mqt_ret_t ret;
	u_int64_t pos;
	u_int32_t header_size;

	pos = lseek(fd, 0, SEEK_CUR);
	ret = mqtFGetAtomSizeAndType(fd, st, &header_size);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, pos, SEEK_SET);
	return MQT_RET_OK;
}

/* Reads the size and type of the atom at the file position into st, and the size of its header (8 or 16). */
mqt_ret_t mqtFGetAtomSizeAndType(int fd, AtomSizeAndType *st, u_int32_t *header_size)
{
	u_char buf[4];
	int n;

	/* NOTE: bug: n is the result of the comparison, not the number of bytes read */
	if ((n = mqtRead(fd, buf, 4) != 4)) {
		return mqtFullReadErr(fd, n);
	}
	st->atom_size = MQT_GET_UINT32(buf);
	if ((n = mqtRead(fd, buf, 4) != 4)) {
		return mqtFullReadErr(fd, n);
	}
	bytencpy(st->atom_type, buf, 4);
	*header_size = 8;
	if (st->atom_size == 1) {
		*header_size = 16;
		if ((n = mqtRead(fd, buf, 4) != 4)) {
			return mqtFullReadErr(fd, n);
		}
		st->atom_size_ext_upper = MQT_GET_UINT32(buf);
		if ((n = mqtRead(fd, buf, 4) != 4)) {
			return mqtFullReadErr(fd, n);
		}
		st->atom_size_ext_lower = MQT_GET_UINT32(buf);
	}
	return MQT_RET_OK;
}

/*
 * Moves the file position from the end of the header of the atom st describes to its end, and returns the size
 * of its body in *body_size. An atom of size 0 extends to the end of the file.
 */
mqt_ret_t mqtFSeekForAtomEnd(int fd, AtomSizeAndType *st, u_int32_t header_size, u_int64_t *body_size)
{
	u_int32_t i, j;

	*body_size = 0;
	if (st->atom_size == 1) {
		for (i = 0; i < st->atom_size_ext_upper; i++) {
			/* 4 GB in steps that fit in an off_t */
			for (j = 0; j < 4; j++) {
				lseek(fd, 0x40000000, SEEK_CUR);
				*body_size += 0x40000000;
			}
		}
		lseek(fd, st->atom_size_ext_lower - header_size, SEEK_CUR);
		*body_size += st->atom_size_ext_lower - header_size;
	} else if (st->atom_size == 0) {
		lseek(fd, 0, SEEK_END);
		return MQT_RET_EOF;
	} else {
		lseek(fd, st->atom_size - header_size, SEEK_CUR);
		*body_size += st->atom_size - header_size;
	}
	return MQT_RET_OK;
}

/*
 * Finds the atom of a path from the file position (from the start of the file if the path starts with '/'):
 * four-character types separated by '/', each one optionally followed by the index (from 1) of the atom among the
 * ones of its type, and ended by ';'. Returns its offset in *offset and its size and type in st, and leaves the
 * file position at the atom.
 */
mqt_ret_t mqtFGetOffsetByPath(int fd, char *path, u_int64_t *offset, AtomSizeAndType *st)
{
	mqt_ret_t ret;
	u_char type[4];
	u_int64_t body_size;
	u_int64_t pos;
	int header_size;
	int i = 0;
	int index = 0;

	if (path[0] == '/') {
		lseek(fd, 0, SEEK_SET);
		i = 1;
	}
	*offset = lseek(fd, 0, SEEK_CUR);
	memcpy(type, &path[i], 4);
	i += 4;
	while ((ret = mqtFGetAtomSizeAndType(fd, st, &header_size)) == MQT_RET_OK) {
		*offset += header_size;
		if (MQT_GET_UINT32(st->atom_type) == MQT_GET_UINT32(type)) {
			if (path[i] == '/' || path[i] == ';') {
				if (index > 1) {
					index--;
					if (mqtFSeekForAtomEnd(fd, st, header_size, &body_size) != MQT_RET_OK) {
						dmsg("mqtFSeekForAtomEnd() failed!\n");
						return MQT_RET_FILE_SEEK_ERR;
					}
					*offset += body_size;
				} else if (path[i] == '/') {
					i++;
					memcpy(type, &path[i], 4);
					i += 4;
					if (path[i] >= '0' && path[i] <= '9') {
						index = 0;
						do {
							index = index * 10 + (path[i] - '0');
							i++;
						} while (path[i] >= '0' && path[i] <= '9');
						if (path[i] != '/' && path[i] != ';') {
							dmsg("invalid path#1[%s]\n", path);
							return MQT_RET_MALFORMED_INPUT;
						}
					}
				} else {
					*offset -= header_size;
					pos = lseek(fd, 0, SEEK_CUR);
					pos -= header_size;
					lseek(fd, pos, SEEK_SET);
					return MQT_RET_OK;
				}
			} else {
				dmsg("invalid path#1[%s]\n", path);
				return MQT_RET_MALFORMED_INPUT;
			}
		} else {
			if (mqtFSeekForAtomEnd(fd, st, header_size, &body_size) != MQT_RET_OK) {
				dmsg("mqtFSeekForAtomEnd() failed!\n");
				return MQT_RET_FILE_SEEK_ERR;
			}
			*offset += body_size;
		}
	}
	lseek(fd, 0, SEEK_SET);
	dmsg("not found. path[%s]\n", path);
	return MQT_RET_NOT_FOUND;
}

/* Counts the atoms of the given type (of any type if NULL) in the atom of a path. */
mqt_ret_t mqtFGetBrosCount(int fd, char *path, char *type, u_int32_t *count)
{
	mqt_ret_t ret;
	AtomSizeAndType st;
	AtomSizeAndType parent;
	u_int64_t offset;
	int header_size;
	u_int64_t body_size;
	u_int64_t total;

	ret = mqtFGetOffsetByPath(fd, path, &offset, &parent);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, offset, SEEK_SET);
	ret = mqtFGetAtomSizeAndType(fd, &st, &header_size);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	*count = 0;
	total = header_size;
	while (total < parent.atom_size && mqtFGetAtomSizeAndType(fd, &st, &header_size) == MQT_RET_OK) {
		total += header_size;
		if (type == NULL || MQT_GET_UINT32(st.atom_type) == MQT_GET_UINT32(type)) {
			(*count)++;
		}
		if (mqtFSeekForAtomEnd(fd, &st, header_size, &body_size) != MQT_RET_OK) {
			dmsg("mqt_FGetBrosCount():mqtFSeekForAtomEnd() failed!\n");
			return MQT_RET_FILE_SEEK_ERR;
		}
		total += body_size;
	}
	return MQT_RET_OK;
}

/* Returns the number of tracks, from the next track ID of the movie header. */
mqt_ret_t mqtFGetTrackNum(int fd, u_int32_t *ntracks_p)
{
	mqt_ret_t ret;
	AtomSizeAndType st;
	u_char buf[4];
	u_int64_t offset;
	int n;

	ret = mqtFGetOffsetByPath(fd, "/moov/mvhd;", &offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, 104, SEEK_CUR);
	if ((n = mqtRead(fd, buf, 4)) != 4) {
		return mqtFullReadErr(fd, n);
	}
	*ntracks_p = MQT_GET_UINT32(buf) - 1;
	return MQT_RET_OK;
}

/* Reads the attributes of the first ntracks tracks into attr. */
mqt_ret_t mqtFGetTrackAttr(int fd, u_int32_t ntracks, MqtTrackAttr *attr)
{
	mqt_ret_t ret;
	AtomSizeAndType st;
	u_char buf[4];
	char trak_path[] = "/moov/trak;";
	char path[28];
	u_int64_t trak_offset;
	u_int64_t atom_offset;
	u_int64_t stsd_offset;
	u_int64_t desc_offset;
	u_int32_t i;
	int n;

	for (i = 0; i < ntracks; i++) {
		ret = mqtSetIndexToPath(trak_path, i, path, sizeof(path));
		if (ret != MQT_RET_OK) {
			return ret;
		}
		ret = mqtFGetOffsetByPath(fd, path, &trak_offset, &st);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		attr[i].offset = trak_offset;
		lseek(fd, trak_offset + 8, SEEK_SET);
		ret = mqtFGetOffsetByPath(fd, "mdia/hdlr;", &atom_offset, &st);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		lseek(fd, 16, SEEK_CUR);
		if ((n = mqtRead(fd, buf, 4)) != 4) {
			return mqtFullReadErr(fd, n);
		}
		attr[i].media_type = MQT_GET_UINT32(buf);
		lseek(fd, trak_offset + 8, SEEK_SET);
		ret = mqtFGetOffsetByPath(fd, "mdia/minf/stbl/stsd;", &stsd_offset, &st);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		lseek(fd, 20, SEEK_CUR);
		if ((n = mqtRead(fd, buf, 4)) != 4) {
			return mqtFullReadErr(fd, n);
		}
		attr[i].data_format = MQT_GET_UINT32(buf);
		if (attr[i].data_format == MQT_TYPE_DRMV || attr[i].data_format == MQT_TYPE_DRMA) {
			desc_offset = stsd_offset + 16;
			if (attr[i].data_format == MQT_TYPE_DRMA) {
				ret = mqtFGetSampleDescExtOffset(fd, desc_offset, MQT_TYPE_WAVE, &atom_offset);
				if (ret != MQT_RET_OK) {
					return ret;
				}
				lseek(fd, atom_offset + 8, SEEK_SET);
				ret = mqtFGetOffsetByPath(fd, "frma;", &atom_offset, &st);
				if (ret != MQT_RET_OK) {
					return ret;
				}
			} else if (attr[i].data_format == MQT_TYPE_DRMV) {
				ret = mqtFGetSampleDescExtOffset(fd, desc_offset, MQT_TYPE_FRMA, &atom_offset);
				if (ret != MQT_RET_OK) {
					return ret;
				}
			}
			lseek(fd, atom_offset + 8, SEEK_SET);
			if ((n = mqtRead(fd, buf, 4)) != 4) {
				return mqtFullReadErr(fd, n);
			}
			attr[i].data_format2 = MQT_GET_UINT32(buf);
		} else {
			attr[i].data_format2 = 0;
		}
		lseek(fd, trak_offset + 8, SEEK_SET);
		ret = mqtFGetOffsetByPath(fd, "udta/mqds/tkpt;", &atom_offset, &st);
		if (ret == MQT_RET_OK) {
			lseek(fd, atom_offset + 12, SEEK_SET);
			if ((n = mqtRead(fd, buf, 4)) != 4) {
				return mqtFullReadErr(fd, n);
			}
			attr[i].presen_type = MQT_GET_UINT32(buf);
		} else if (ret == MQT_RET_NOT_FOUND) {
			attr[i].presen_type = 0;
		} else {
			return ret;
		}
	}
	return MQT_RET_OK;
}

/* Reads nsamples samples from sample_no on into buf, and returns their size in *size_p. */
mqt_ret_t mqtFGetMediaDataBySample(int fd, u_int32_t sample_no, u_int32_t nsamples, u_char *buf, u_int32_t *size_p,
    MqtMediaAccessInfo *info)
{
	mqt_ret_t ret;
	u_int64_t offset;

	ret = mqtSetSampleNumToMediaAccessPos(sample_no, &info->start_map, &info->mard);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	offset = info->start_map.chunk_offset + info->start_map.offset_in_chunk;
	ret = mqtGetBytesBetweenSamples(&info->mard.stsz, sample_no, sample_no + nsamples, size_p);
	if (ret == MQT_RET_ACCESS_INVALID_SAMPLE) {
		return MQT_RET_END_OF_DATA;
	}
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtFGetMediaData(fd, offset, *size_p, buf, info);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return MQT_RET_OK;
}

/* Returns the size of the largest chunk, 0 on error. */
u_int32_t mqtGetMaxChunkSize(MqtSampleToChunkAtom *stsc, MqtSampleSizeAtom *stsz, MqtChunkOffsetAtom *stco)
{
	mqt_ret_t ret;
	u_int32_t first;
	u_int32_t end;
	u_int32_t size;
	u_int32_t max = 0;
	u_int32_t nchunks;
	u_int32_t i;

	nchunks = stco->NumberOfEntries;
	for (i = 0; i < nchunks; i++) {
		ret = mqtConvChunkNumToSampleNum(stsc, stco, i, &first, &end);
		if (ret != MQT_RET_OK) {
			return 0;
		}
		ret = mqtGetBytesBetweenSamples(stsz, first, end, &size);
		if (ret != MQT_RET_OK) {
			return 0;
		}
		if (size >= max) {
			max = size;
		}
	}
	return max;
}

/* Reads the chunk chunk_no into buf, and returns its size in *size_p. */
mqt_ret_t mqtFGetMediaDataOfAChunk(int fd, u_int32_t chunk_no, u_int32_t *size_p, u_char *buf, MqtMediaAccessInfo *info)
{
	mqt_ret_t ret;
	u_int32_t first;
	u_int32_t end;
	u_int64_t offset;

	ret = mqtConvChunkNumToSampleNum(&info->mard.stsc, &info->mard.stco, chunk_no, &first, &end);
	if (ret == MQT_RET_ACCESS_INVALID_CHUNK) {
		return MQT_RET_END_OF_DATA;
	}
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtSetSampleNumToMediaAccessPos(first, &info->start_map, &info->mard);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if (info->start_map.offset_in_chunk != 0) {
		dmsg("Error:start_offset must be at the beginning of a chunk\n");
		dmsg("offset_in_chunk:%d\n", info->start_map.offset_in_chunk);
		return MQT_RET_ACCESS_INVALID_SAMPLE;
	}
	offset = info->start_map.chunk_offset;
	ret = mqtGetBytesBetweenSamples(&info->mard.stsz, first, end, size_p);
	if (ret == MQT_RET_ACCESS_INVALID_SAMPLE) {
		return MQT_RET_END_OF_DATA;
	}
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtFGetMediaData(fd, offset, *size_p, buf, info);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return MQT_RET_OK;
}

/* Returns the size of the largest sample. */
u_int32_t mqtGetMaxSampleSize(MqtSampleSizeAtom *stsz)
{
	u_int32_t max = 0;
	u_int32_t *p;
	u_int32_t *end;

	if (stsz->SampleSize == 0) {
		p = stsz->SampleSizeTable;
		end = &p[stsz->NumberOfEntries - 1];
		for (; p <= end; p++) {
			if (*p >= max) {
				max = *p;
			}
		}
	} else {
		max = stsz->SampleSize;
	}
	return max;
}

/* Reads the sample sample_no into buf, and returns its size in *size_p. */
mqt_ret_t mqtFGetMediaDataOfASample(int fd, u_int32_t sample_no, u_int32_t *size_p, u_char *buf,
    MqtMediaAccessInfo *info)
{
	mqt_ret_t ret;
	u_int64_t offset;
	u_int32_t end = sample_no + 1;

	ret = mqtSetSampleNumToMediaAccessPos(sample_no, &info->start_map, &info->mard);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	offset = info->start_map.chunk_offset + info->start_map.offset_in_chunk;
	ret = mqtGetBytesBetweenSamples(&info->mard.stsz, sample_no, end, size_p);
	if (ret == MQT_RET_ACCESS_INVALID_SAMPLE) {
		return MQT_RET_END_OF_DATA;
	}
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtFGetMediaData(fd, offset, *size_p, buf, info);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return MQT_RET_OK;
}

u_int32_t mqtConvMSecToScaledTime(u_int32_t msec, u_int32_t time_scale)
{
	return (u_int64_t)msec * time_scale / 1000;
}

u_int32_t mqtConvScaledTimeToMSec(u_int32_t scaled_time, u_int32_t time_scale)
{
	return (u_int64_t)scaled_time * 1000 / time_scale;
}

/*
 * Finds the data of rma: from the sample at its time, as many samples as fit in its size; returns their times,
 * offset and size in it.
 */
mqt_ret_t mqtGetRegularMediaAccess(MqtMediaAccess *rma, MqtMediaAccessInfo *info)
{
	mqt_ret_t ret;

	mqtInitMediaAccess(rma);
	ret = mqtConvTimeToSampleNum(&info->mard.stts, rma->req_start_time, &info->start_map);
	if (ret == MQT_RET_ACCESS_INVALID_TIME) {
		return MQT_RET_END_OF_DATA;
	}
	if (ret != MQT_RET_OK) {
		return ret;
	}
	rma->start_time = info->start_map.regular_time;
	ret = mqtSetSampleNumToMediaAccessPos(info->start_map.sample_num, &info->start_map, &info->mard);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	rma->start_offset = info->start_map.chunk_offset + info->start_map.offset_in_chunk;
	ret = mqtConvOffsetToSampleNum(&info->mard.stsz, rma->req_bytes, info->start_map.sample_num, &info->end_map);
	if (ret == MQT_RET_ACCESS_INVALID_CHUNK || ret == MQT_RET_ACCESS_INVALID_SAMPLE) {
		return MQT_RET_END_OF_DATA;
	}
	if (ret != MQT_RET_OK) {
		return ret;
	}
	rma->bytes = info->end_map.regular_offset;
	ret = mqtConvSampleNumToTime(&info->mard.stts, info->end_map.sample_num, &rma->end_time);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return MQT_RET_OK;
}

/* Reads the data mqtGetRegularMediaAccess() found for rma into its buffer. */
mqt_ret_t mqtFGetMediaDataByRegularTime(int fd, MqtMediaAccess *rma, MqtMediaAccessInfo *info)
{
	return mqtFGetMediaData(fd, rma->start_offset, rma->bytes, rma->data, info);
}

/* Reads size bytes at offset into buf, following the chunks of the media from the position of info. */
mqt_ret_t mqtFGetMediaData(int fd, u_int64_t offset, u_int32_t size, u_char *buf, MqtMediaAccessInfo *info)
{
	mqt_ret_t ret;
	u_int32_t rest;
	u_char *p;
	int len;
	int retry = 0;

	lseek(fd, offset, SEEK_SET);
	p = buf;
	rest = size;
	while (rest != 0) {
		for (;;) {
			size = info->start_map.bytes_in_chunk - info->start_map.offset_in_chunk;
			if (rest < size) {
				size = rest;
			}
			if ((len = mqtRead(fd, p, size)) != size) {
				if (retry) {
					continue;
				}
				return mqtFullReadErr(fd, len);
			}
			break;
		}
		size = len;
		rest -= size;
		p += size;
		if (rest != 0) {
			ret = mqtSetSampleNumToMediaAccessPos(info->start_map.head_sample_num
			        + info->start_map.samples_in_chunk,
			    &info->start_map, &info->mard);
			if (ret == MQT_RET_ACCESS_INVALID_CHUNK || ret == MQT_RET_ACCESS_INVALID_SAMPLE) {
				return MQT_RET_END_OF_DATA;
			}
			if (ret != MQT_RET_OK) {
				return ret;
			}
			offset = info->start_map.chunk_offset + info->start_map.offset_in_chunk;
			lseek(fd, offset, SEEK_SET);
			size = 0;
		}
	}
	return MQT_RET_OK;
}

/* Reads the data of media from the time of rma on into its buffer, as much as its size allows. */
mqt_ret_t mqtFGetMediaDataByTime(int fd, MqtMediaAccess *rma, MqtMediaAccessInfo *info)
{
	mqt_ret_t ret;

	ret = mqtGetRegularMediaAccess(rma, info);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return mqtFGetMediaDataByRegularTime(fd, rma, info);
}

static void mqtInitMediaAccess(MqtMediaAccess *rma)
{
	rma->start_offset = 0;
	rma->start_time = 0;
	rma->end_time = 0;
	rma->bytes = 0;
}

/*
 * Reads the access information of the media of the track at offset: its time scale and duration, its sample
 * tables and its compression. The tables of a fixed compression are converted to count packets as samples.
 */
mqt_ret_t mqtFGetMediaAccessInfo(int fd, u_int64_t offset, MqtMediaAccessInfo *info)
{
	mqt_ret_t ret;
	AtomSizeAndType st;
	u_char buf[8];
	u_int64_t mdhd_offset;
	u_int32_t spp;
	u_int32_t i;
	u_char *p = buf;
	MqtTimeToSampleTable *tts;
	MqtSampleToChunkTable *stc;
	u_int32_t n_ent;
	int n;

	info->track_offset = offset;
	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/mdhd;", &mdhd_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, 20, SEEK_CUR);
	if ((n = mqtRead(fd, p, 8)) != 8) {
		return mqtFullReadErr(fd, n);
	}
	info->time_scale = MQT_GET_UINT32(p);
	p += 4;
	info->duration = MQT_GET_UINT32(p);
	ret = mqtExtractTimeToSampleAtom(fd, offset, &info->mard.stts);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtExtractSampleToChunkAtom(fd, offset, &info->mard.stsc);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtExtractSampleSizeAtom(fd, offset, &info->mard.stsz);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtExtractChunkOffsetAtom(fd, offset, &info->mard.stco);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtFGetCompressionInfo(fd, offset, 1, &info->comp_info);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if (info->comp_info.media_type == MQT_TYPE_SOUN && info->comp_info.n_stsd == 1
	    && info->comp_info.soun_desc_version == 1 && (int16_t)info->comp_info.compressionID == -1) {
		n_ent = info->mard.stts.NumberOfEntries;
		tts = info->mard.stts.TimeToSampleTable;
		spp = info->comp_info.samplesPerPacket;
		for (i = 0; i < n_ent; i++) {
			tts[i].SampleCount /= spp;
			tts[i].SampleDuration *= spp;
		}
		n_ent = info->mard.stsc.NumberOfEntries;
		stc = info->mard.stsc.SampleToChunkTable;
		for (i = 0; i < n_ent; i++) {
			stc[i].SamplePerChunk /= spp;
		}
		if (info->mard.stsz.SampleSize != 1) {
			dmsg("not support various sample size when fixed-date compression.\n");
			return MQT_RET_NOT_SUPPORTED;
		}
		info->mard.stsz.SampleSize = info->comp_info.bytesPerFrame;
		info->mard.stsz.NumberOfEntries /= spp;
	}
	info->start_map.status = MQT_MAP_STAT_INIT_DONE;
	info->end_map.status = MQT_MAP_STAT_INIT_DONE;
	return MQT_RET_OK;
}

/* Frees the sample tables mqtFGetMediaAccessInfo() read. */
void mqtFreeMediaAccessInfo(MqtMediaAccessInfo *info)
{
	mqtFreeTimeToSampleAtom(&info->mard.stts);
	mqtFreeSampleToChunkAtom(&info->mard.stsc);
	mqtFreeSampleSizeAtom(&info->mard.stsz);
	mqtFreeChunkOffsetAtom(&info->mard.stco);
}

/* Moves access to the sample at the time scaled_time, and returns the time of the sample in it. */
mqt_ret_t mqtConvTimeToSampleNum(MqtTimeToSampleAtom *stts, u_int32_t scaled_time, MqtMediaAccessPos *access)
{
	u_int32_t i, j;
	u_int32_t n;
	u_int32_t count;
	u_int32_t time;
	u_int32_t sample_no;

	if (access->status == 0) {
		dmsg("need to initialize Media Access Information\n");
		return MQT_RET_PROCEDURE_ERR;
	}
	sample_no = 0;
	time = 0;
	n = stts->NumberOfEntries;
	for (i = 0; i < n; i++) {
		count = stts->TimeToSampleTable[i].SampleCount;
		for (j = 0; j < count; j++) {
			if (scaled_time < stts->TimeToSampleTable[i].SampleDuration) {
				access->regular_time = time;
				access->sample_num = sample_no;
				access->status = MQT_MAP_STAT_SAMPLE_NUM_READY;
				return MQT_RET_OK;
			}
			scaled_time -= stts->TimeToSampleTable[i].SampleDuration;
			time += stts->TimeToSampleTable[i].SampleDuration;
			sample_no++;
		}
	}
	return MQT_RET_ACCESS_INVALID_TIME;
}

/* Returns the time of the sample sample_no in *scaled_time_p. */
mqt_ret_t mqtConvSampleNumToTime(MqtTimeToSampleAtom *stts, u_int32_t sample_no, u_int32_t *scaled_time_p)
{
	u_int32_t i, j;
	u_int32_t n;
	u_int32_t count;
	u_int32_t k;
	u_int32_t time;

	k = 0;
	time = 0;
	n = stts->NumberOfEntries;
	for (i = 0; i < n; i++) {
		count = stts->TimeToSampleTable[i].SampleCount;
		for (j = 0; j < count; j++) {
			if (k == sample_no) {
				*scaled_time_p = time;
				return MQT_RET_OK;
			}
			k++;
			time += stts->TimeToSampleTable[i].SampleDuration;
		}
	}
	if (k == sample_no) {
		*scaled_time_p = time;
		return MQT_RET_OK;
	}
	return MQT_RET_ACCESS_INVALID_SAMPLE;
}

/* Returns the first sample of the chunk chunk_no in *first_p, and the first one after it in *end_p. */
mqt_ret_t mqtConvChunkNumToSampleNum(MqtSampleToChunkAtom *stsc, MqtChunkOffsetAtom *stco, u_int32_t chunk_no,
    u_int32_t *first_p, u_int32_t *end_p)
{
	u_int32_t i;
	u_int32_t chunk;
	u_int32_t last;
	u_int32_t spc;
	u_int32_t n;
	u_int32_t sample_no = 0;

	if (chunk_no >= stco->NumberOfEntries) {
		return MQT_RET_ACCESS_INVALID_CHUNK;
	}
	chunk = 0;
	n = stsc->NumberOfEntries;
	for (i = 0; i < n; i++) {
		if (i != n - 1) {
			last = stsc->SampleToChunkTable[i + 1].FirstChunk - 1;
		} else {
			last = stco->NumberOfEntries;
		}
		spc = stsc->SampleToChunkTable[i].SamplePerChunk;
		for (; chunk < last; chunk++) {
			if (chunk == chunk_no) {
				*first_p = sample_no;
				*end_p = sample_no + spc;
				return MQT_RET_OK;
			}
			sample_no += spc;
		}
	}
	return MQT_RET_ACCESS_INVALID_CHUNK;
}

/* Finds the chunk of the sample of access. */
mqt_ret_t mqtConvSampleNumToChunkNum(MqtSampleToChunkAtom *stsc, MqtChunkOffsetAtom *stco, MqtMediaAccessPos *access)
{
	u_int32_t i;
	u_int32_t chunk;
	u_int32_t last;
	u_int32_t spc;
	u_int32_t first;
	u_int32_t rest;
	u_int32_t n;

	if (access->status < MQT_MAP_STAT_SAMPLE_NUM_READY) {
		dmsg("need to set sample No.\n");
		return MQT_RET_PROCEDURE_ERR;
	}
	first = 0;
	chunk = 0;
	rest = access->sample_num;
	n = stsc->NumberOfEntries;
	for (i = 0; i < n; i++) {
		if (i + 1 < n) {
			last = stsc->SampleToChunkTable[i + 1].FirstChunk - 1;
		} else {
			last = stco->NumberOfEntries;
		}
		spc = stsc->SampleToChunkTable[i].SamplePerChunk;
		for (; chunk < last; chunk++) {
			if (rest < spc) {
				access->chunk_num = chunk;
				access->head_sample_num = first;
				access->samples_in_chunk = spc;
				access->status = MQT_MAP_STAT_CHUNK_NUM_READY;
				return MQT_RET_OK;
			}
			rest -= spc;
			first += spc;
		}
	}
	return MQT_RET_ACCESS_INVALID_CHUNK;
}

/* Finds the offset of the sample of access, and the size and offset of its chunk. */
mqt_ret_t mqtConvChunkNumToOffset(MqtChunkOffsetAtom *stco, MqtSampleSizeAtom *stsz, MqtMediaAccessPos *access)
{
	mqt_ret_t ret;

	if (access->status < MQT_MAP_STAT_CHUNK_NUM_READY) {
		dmsg("need to set chunk No.\n");
		return MQT_RET_PROCEDURE_ERR;
	}
	if (access->chunk_num >= stco->NumberOfEntries) {
		return MQT_RET_ACCESS_INVALID_CHUNK;
	}
	ret = mqtGetBytesBetweenSamples(stsz, access->head_sample_num, access->sample_num, &access->offset_in_chunk);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtGetBytesBetweenSamples(stsz, access->head_sample_num,
	    access->head_sample_num + access->samples_in_chunk, &access->bytes_in_chunk);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	access->chunk_offset = stco->ChunkOffsetTable[access->chunk_num];
	access->status = MQT_MAP_STAT_CHUNK_OFFSET_READY;
	return MQT_RET_OK;
}

/* Returns the compressed size of bytes uncompressed bytes. */
u_int32_t mqtGetCompressedBytes(u_int32_t bytes, u_int32_t sd_index, MqtCompressionInfo *comp)
{
	if (comp->media_type != MQT_TYPE_SOUN) {
		return bytes;
	}
	if (comp->n_stsd != 1) {
		dmsg("!!! under construction !!!\n");
		return bytes;
	}
	if ((int16_t)comp->compressionID != -1) {
		return bytes;
	}
	return (u_int64_t)bytes * comp->comp_ratio_numerator / comp->comp_ratio_denominator;
}

/* Returns the uncompressed size of bytes compressed bytes. */
u_int32_t mqtGetUnCompressedBytes(u_int32_t bytes, u_int32_t sd_index, MqtCompressionInfo *comp)
{
	if (comp->media_type != MQT_TYPE_SOUN) {
		return bytes;
	}
	if (comp->n_stsd != 1) {
		dmsg("!!! under construction !!!\n");
		return bytes;
	}
	if ((int16_t)comp->compressionID != -1) {
		return bytes;
	}
	return (u_int64_t)bytes * comp->comp_ratio_denominator / comp->comp_ratio_numerator;
}

/* Reads the compression of the media of the track at offset from its handler and its sample description. */
mqt_ret_t mqtFGetCompressionInfo(int fd, u_int64_t offset, u_int32_t sd_index, MqtCompressionInfo *comp)
{
	mqt_ret_t ret;
	u_char buf[4];
	u_char *p = buf;
	AtomSizeAndType st;
	u_int64_t atom_offset;
	u_int32_t sample_bytes;
	int n;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/hdlr;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, 16, SEEK_CUR);
	if ((n = mqtRead(fd, p, 4)) != 4) {
		return mqtFullReadErr(fd, n);
	}
	comp->media_type = MQT_GET_UINT32(p);
	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/stbl/stsd;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, 12, SEEK_CUR);
	if ((n = mqtRead(fd, p, 4)) != 4) {
		return mqtFullReadErr(fd, n);
	}
	comp->n_stsd = MQT_GET_UINT32(p);
	if (comp->n_stsd == 1) {
		lseek(fd, 4, SEEK_CUR);
		if ((n = mqtRead(fd, p, 4)) != 4) {
			return mqtFullReadErr(fd, n);
		}
		comp->data_format = MQT_GET_UINT32(p);
		if (comp->media_type == MQT_TYPE_SOUN) {
			lseek(fd, 8, SEEK_CUR);
			if ((n = mqtRead(fd, p, 2)) != 2) {
				return mqtFullReadErr(fd, n);
			}
			comp->soun_desc_version = MQT_GET_UINT16(p);
			lseek(fd, 6, SEEK_CUR);
			if ((n = mqtRead(fd, p, 2)) != 2) {
				return mqtFullReadErr(fd, n);
			}
			comp->numChannels = MQT_GET_UINT16(p);
			if ((n = mqtRead(fd, p, 2)) != 2) {
				return mqtFullReadErr(fd, n);
			}
			sample_bytes = (u_int16_t)MQT_GET_UINT16(p) / 8;
			if ((n = mqtRead(fd, p, 2)) != 2) {
				return mqtFullReadErr(fd, n);
			}
			comp->compressionID = MQT_GET_UINT16(p);
			if (comp->soun_desc_version == 1) {
				lseek(fd, 6, SEEK_CUR);
				if ((n = mqtRead(fd, p, 4)) != 4) {
					return mqtFullReadErr(fd, n);
				}
				comp->samplesPerPacket = MQT_GET_UINT32(p);
				if ((n = mqtRead(fd, p, 4)) != 4) {
					return mqtFullReadErr(fd, n);
				}
				comp->bytesPerPacket = MQT_GET_UINT32(p);
				if ((n = mqtRead(fd, p, 4)) != 4) {
					return mqtFullReadErr(fd, n);
				}
				comp->bytesPerFrame = MQT_GET_UINT32(p);
				if ((n = mqtRead(fd, p, 4)) != 4) {
					return mqtFullReadErr(fd, n);
				}
				comp->bytesPerSample = MQT_GET_UINT32(p);
				if (comp->data_format == MQT_TYPE_ATR3) {
					comp->comp_ratio_numerator = 1;
					comp->comp_ratio_denominator = 1;
				} else {
					comp->comp_ratio_numerator =
					    comp->bytesPerPacket * sample_bytes * comp->numChannels;
					comp->comp_ratio_denominator = comp->samplesPerPacket * comp->bytesPerSample;
				}
			} else {
				comp->comp_ratio_numerator = 0;
				comp->comp_ratio_denominator = 0;
			}
		} else {
			comp->soun_desc_version = 0;
			comp->compressionID = 0;
		}
	}
	return MQT_RET_OK;
}

/* Returns the size of the samples from from up to to (not included) in *size_p. */
mqt_ret_t mqtGetBytesBetweenSamples(MqtSampleSizeAtom *stsz, u_int32_t from, u_int32_t to, u_int32_t *size_p)
{
	u_int32_t *p;
	u_int32_t *end;

	if (from >= stsz->NumberOfEntries || to > stsz->NumberOfEntries) {
		dmsg("check:start_sample_num:%d end_sample_num:%d\n", from, to);
		return MQT_RET_ACCESS_INVALID_SAMPLE;
	}
	if (stsz->SampleSize == 0) {
		*size_p = 0;
		for (p = &stsz->SampleSizeTable[from], end = &stsz->SampleSizeTable[to]; p < end; p++) {
			*size_p += *p;
		}
		return MQT_RET_OK;
	}
	if (from == to) {
		*size_p = 0;
	} else {
		*size_p = stsz->SampleSize * (to - from);
	}
	return MQT_RET_OK;
}

/*
 * Moves access to the last sample from start on that begins within offset bytes of the start of start, and
 * returns in it the offset of that sample from start.
 */
mqt_ret_t mqtConvOffsetToSampleNum(MqtSampleSizeAtom *stsz, u_int32_t offset, u_int32_t start,
    MqtMediaAccessPos *access)
{
	u_int32_t i;
	u_int32_t n;
	u_int32_t size;
	u_int32_t *p;
	u_int32_t *end;
	u_int64_t total;

	if (start >= stsz->NumberOfEntries || (start == 0 && offset == 0)) {
		return MQT_RET_ACCESS_INVALID_SAMPLE;
	}
	if (stsz->SampleSize == 0) {
		i = start;
		total = 0;
		for (p = &stsz->SampleSizeTable[start], end = &stsz->SampleSizeTable[stsz->NumberOfEntries - 1];
		    p <= end; i++, p++) {
			if (total + *p > offset) {
				break;
			}
			total += *p;
		}
	} else {
		size = stsz->SampleSize * (stsz->NumberOfEntries - start);
		if (size < offset) {
			i = stsz->NumberOfEntries;
			total = size;
		} else {
			n = offset / stsz->SampleSize;
			i = n + start;
			total = n * stsz->SampleSize;
		}
	}
	access->sample_num = i;
	access->regular_offset = total;
	access->status = MQT_MAP_STAT_SAMPLE_NUM_READY;
	return MQT_RET_OK;
}

/* Moves access to the sample sample_no and finds where it is in the file. */
mqt_ret_t mqtSetSampleNumToMediaAccessPos(u_int32_t sample_no, MqtMediaAccessPos *access, MqtMediaAccessRefData *stbl)
{
	mqt_ret_t ret;

	if (access->status == 0) {
		dmsg("need to initialize Media Access Information\n");
		return MQT_RET_PROCEDURE_ERR;
	}
	access->sample_num = sample_no;
	access->regular_time = 0;
	access->status = MQT_MAP_STAT_SAMPLE_NUM_READY;
	ret = mqtConvSampleNumToChunkNum(&stbl->stsc, &stbl->stco, access);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtConvChunkNumToOffset(&stbl->stco, &stbl->stsz, access);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return MQT_RET_OK;
}

u_int32_t mqtGetSampleSize(MqtSampleSizeAtom *stsz, u_int32_t sample_no)
{
	if (stsz->SampleSize == 0) {
		return stsz->SampleSizeTable[sample_no];
	}
	return stsz->SampleSize;
}
