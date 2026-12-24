/*
 * The parser API of the QT library: reads the user data entries, the movie resource and header, the parameters of a
 * video or ATRAC3 track, the jacket picture and the security information of a track from an MQT file.
 */
#include <sys/types.h>
#include <unistd.h>

#include "mqtparse_api.h"
#include "mqtinf_p.h"
#include "common/mqt_common.h"
#include "common/mqt_sys.h"
#include "utils/atr3inf.h"

/* Counts the user data entries of the track at offset; the file position is kept. */
mqt_ret_t mqtFGetUdtaEntNum(int fd, u_int64_t offset, u_int32_t *num)
{
	mqt_ret_t ret;
	u_int64_t pos;
	AtomSizeAndType st;
	u_int64_t udta_offset;

	pos = lseek(fd, 0, SEEK_CUR);
	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "udta;", &udta_offset, &st);
	if (ret != MQT_RET_OK) {
		goto end;
	}
	lseek(fd, udta_offset + 8, SEEK_SET);
	ret = mqtFCountChildAtoms(fd, st.atom_size - 8, num);
	if (ret != MQT_RET_OK) {
		goto end;
	}
	ret = MQT_RET_OK;
end:
	lseek(fd, pos, SEEK_SET);
	return ret;
}

/* Reads the types of the user data entries of the track at offset into types; on success the file position is kept. */
mqt_ret_t mqtFGetUdtaEntTypes(int fd, u_int64_t offset, u_int32_t *types)
{
	mqt_ret_t ret;
	u_int64_t pos;
	AtomSizeAndType st;
	u_int64_t udta_offset;
	u_int32_t total;
	u_int32_t udta_size;
	u_int32_t header_size;
	u_int64_t body_size;
	u_int32_t i;

	pos = lseek(fd, 0, SEEK_CUR);
	lseek(fd, offset + 8, SEEK_SET);
	if ((ret = mqtFGetOffsetByPath(fd, "udta;", &udta_offset, &st)) != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, udta_offset + 8, SEEK_SET);
	total = 0;
	i = 0;
	udta_size = st.atom_size - 8;
	while (total < udta_size) {
		if (mqtFGetAtomSizeAndType(fd, &st, &header_size) != MQT_RET_OK) {
			break;
		}
		total += header_size;
		types[i] = MQT_GET_UINT32(st.atom_type);
		if (mqtFSeekForAtomEnd(fd, &st, header_size, &body_size) != MQT_RET_OK) {
			dmsg("mqtFGetUdtaEntTypes():mqtFSeekForAtomEnd() failed\n");
			return MQT_RET_FILE_SEEK_ERR;
		}
		total += body_size;
		i++;
	}
	lseek(fd, pos, SEEK_SET);
	return MQT_RET_OK;
}

/* Reads into ent the user data entry of the given type and index of the track at offset (position kept if found). */
mqt_ret_t mqtFGetUdtaEnt(int fd, u_int64_t offset, u_int32_t type, int index, void *ent)
{
	mqt_ret_t ret;
	u_int64_t pos;

	pos = lseek(fd, 0, SEEK_CUR);
	if (mqtIsTextUserDataType(type)) {
		if ((ret = mqtExtractUdtaTxtEnt(fd, offset, type, index, ent)) != MQT_RET_OK) {
			return ret;
		}
	} else if (type == MQT_TYPE_CDUR) {
		if ((ret = mqtExtractUdtaContDurEnt(fd, offset, index, ent)) != MQT_RET_OK) {
			return ret;
		}
	} else {
		dmsg("Error:mqtFGetUdtaEnt:unsupported user data entry type.\n");
		return MQT_RET_NOT_SUPPORTED;
	}
	lseek(fd, pos, SEEK_SET);
	return MQT_RET_OK;
}

/* Frees what mqtFGetUdtaEnt() allocated for ent. */
void mqtFreeUdtaEnt(void *ent)
{
	u_int32_t type = ((MqtBaseAtom *)ent)->type;

	if (mqtIsTextUserDataType(type)) {
		mqtFreeUdtaTxtEnt(ent);
	} else if (type != MQT_TYPE_CDUR) {
		dmsg("Warning:mqtFreeUdtaEnt:unsupported user data entry type.\n");
	}
}

/* Returns in *offset the end of the movie resource (moov); the file position is kept. */
mqt_ret_t mqtFGetMovieResourceEndOffset(int fd, u_int64_t *offset)
{
	mqt_ret_t ret;
	u_int64_t pos;
	AtomSizeAndType st;

	pos = lseek(fd, 0, SEEK_CUR);
	if ((ret = mqtFGetOffsetByPath(fd, "/moov;", offset, &st)) == MQT_RET_OK) {
		*offset += st.atom_size;
	}
	lseek(fd, pos, SEEK_SET);
	return ret;
}

/* Reads the size, resolution and number of samples of the video track at offset. */
mqt_ret_t mqtFGetVideoParams(int fd, u_int64_t offset, MqtVideoParams *params)
{
	mqt_ret_t ret;
	AtomSizeAndType st;
	u_char buf[4];
	MqtSampleDescriptionTable sd;
	MqtSampleDescriptionHeader sdh;
	u_int64_t atom_offset;
	u_char *p;
	int n;

	p = buf;
	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/stbl/stsd;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, 12, SEEK_CUR);
	if ((n = mqtRead(fd, p, 4)) != 4) {
		return mqtFullReadErr(fd, n);
	}
	if (MQT_GET_UINT32(p) != 1) {
		return MQT_RET_NOT_SUPPORTED;
	}
	atom_offset = lseek(fd, 0, SEEK_CUR);
	mqtFGetSampleDescriptionHeader(fd, &sdh);
	lseek(fd, atom_offset, SEEK_SET);
	ret = mqtFGetSampleDescriptionBody(fd, &sd, sdh.DataFormat);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	params->width = sd.vide.Width;
	params->height = sd.vide.Height;
	params->h_res = sd.vide.HorizontalResolution;
	params->v_res = sd.vide.VerticalResolution;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/stbl/stsz;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, atom_offset + 16, SEEK_SET);
	if ((n = mqtRead(fd, p, 4)) != 4) {
		return mqtFullReadErr(fd, n);
	}
	params->n_samples = MQT_GET_UINT32(p);
	return ret;
}

/* Reads the channel mode and bit rate of the ATRAC3 track at offset. */
mqt_ret_t mqtFGetAt3Params(int fd, u_int64_t offset, MqtAt3Params *params)
{
	mqt_ret_t ret;
	AtomSizeAndType st;
	u_char buf[8];
	u_int64_t atom_offset;
	u_int64_t ext_offset;
	u_int32_t nentries;
	u_int32_t i;
	u_int32_t format;
	u_int64_t pos;
	u_char *p;
	int n;

	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/stbl/stsd;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, atom_offset + 12, SEEK_SET);
	if ((n = mqtRead(fd, buf, 4)) != 4) {
		return mqtFullReadErr(fd, n);
	}
	nentries = MQT_GET_UINT32(buf);
	for (i = 0; i < nentries; i++) {
		ret = mqtFGlanceAtomSizeAndType(fd, &st);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		pos = lseek(fd, 0, SEEK_CUR);
		atom_offset = pos;
		format = MQT_GET_UINT32(st.atom_type);
		if (format == MQT_TYPE_AT3 || format == MQT_TYPE_DRMA) {
			break;
		}
		pos += st.atom_size;
		lseek(fd, pos, SEEK_SET);
	}
	if (i >= nentries) {
		return MQT_RET_NOT_FOUND;
	}
	ret = mqtFGetSampleDescExtOffset(fd, atom_offset, MQT_TYPE_WAVE, &ext_offset);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, ext_offset, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "wave/strd;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	p = buf;
	if ((n = mqtRead(fd, p, 8)) != 8) {
		return mqtFullReadErr(fd, n);
	}
	ret = mqtGetAt3Mode(p[0], (int *)&params->mode);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	p += 4;
	params->kbps = MQT_GET_UINT32(p) * 1000;
	return MQT_RET_OK;
}

/* Returns in *duration_p the duration of the movie in milliseconds, from the movie header. */
mqt_ret_t mqtFGetMovieDuration(int fd, u_int32_t *duration_p)
{
	mqt_ret_t ret;
	AtomSizeAndType st;
	u_char buf[8];
	u_int64_t mvhd_offset;
	u_int32_t time_scale;
	u_int32_t duration;
	u_char *p;
	int n;

	if ((ret = mqtFGetOffsetByPath(fd, "/moov/mvhd;", &mvhd_offset, &st)) != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, mvhd_offset + 20, SEEK_SET);
	if ((n = mqtRead(fd, buf, 8)) != 8) {
		return mqtFullReadErr(fd, n);
	}
	p = buf;
	time_scale = MQT_GET_UINT32(p);
	p += 4;
	duration = MQT_GET_UINT32(p);
	*duration_p = (u_int64_t)duration * 1000 / time_scale;
	return MQT_RET_OK;
}

/* Returns the offset and size of the jacket picture: the only sample of the first JPEG video track. */
mqt_ret_t mqtGetJcktPictOffset(int fd, u_int32_t *offset, u_int32_t *size)
{
	mqt_ret_t ret;
	MqtTrackAttr attr[32];
	MqtMediaAccessInfo access_info;
	u_int32_t ntracks;
	int i;

	ret = mqtFGetTrackNum(fd, &ntracks);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if (ntracks > 32) {
		return MQT_RET_NOT_SUPPORTED;
	}
	ret = mqtFGetTrackAttr(fd, ntracks, attr);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	i = 0;
	if (i < ntracks) {
		do {
			if (attr[i].media_type == MQT_TYPE_VIDE && attr[i].data_format == MQT_TYPE_JPEG) {
				break;
			}
			i++;
		} while (i < ntracks);
	}
	if (i == ntracks) {
		return MQT_RET_NOT_FOUND;
	}
	ret = mqtFGetMediaAccessInfo(fd, attr[i].offset, &access_info);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if (access_info.mard.stsz.NumberOfEntries != 1) {
		return MQT_RET_NOT_SUPPORTED;
	}
	*offset = access_info.mard.stco.ChunkOffsetTable[0];
	*size = access_info.mard.stsz.SampleSize;
	return MQT_RET_OK;
}

/*
 * Finds the atoms of the security information of the track at offset: the scheme (schm) in the protection scheme
 * information (sinf) of its sample description, the others in the scheme information (schi). Only flags 0 and a
 * protected ATRAC3 (drma) or video (drmv) sample description are supported.
 */
static mqt_ret_t mqtFGetSecInfoParams(int fd, u_int64_t offset, int flags, MqtSecInfoParams *params)
{
	mqt_ret_t ret;
	AtomSizeAndType st;
	u_char buf[8];
	u_int64_t atom_offset;
	u_int64_t body_offset;
	u_int32_t nentries;
	u_int32_t format;
	u_char *p;
	int n;

	params->schm.st.atom_size = 0;
	params->ckdt.st.atom_size = 0;
	params->tekb.st.atom_size = 0;
	params->catb.st.atom_size = 0;
	params->cert.st.atom_size = 0;
	params->csig.st.atom_size = 0;
	p = buf;
	if (flags != 0) {
		return MQT_RET_NOT_SUPPORTED;
	}
	lseek(fd, offset + 8, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "mdia/minf/stbl/stsd;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, atom_offset + 12, SEEK_SET);
	if ((n = mqtRead(fd, p, 4)) != 4) {
		return mqtFullReadErr(fd, n);
	}
	nentries = MQT_GET_UINT32(p);
	if (nentries > 1) {
		return MQT_RET_NOT_SUPPORTED;
	}
	if ((n = mqtRead(fd, p, 8)) != 8) {
		return mqtFullReadErr(fd, n);
	}
	p += 4;
	format = MQT_GET_UINT32(p);
	if (format == MQT_TYPE_DRMA) {
		lseek(fd, 44, SEEK_CUR);
		ret = mqtFGetOffsetByPath(fd, "wave/sinf;", &atom_offset, &st);
		if (ret != MQT_RET_OK) {
			return ret;
		}
	} else if (format == MQT_TYPE_DRMV) {
		lseek(fd, 78, SEEK_CUR);
		ret = mqtFGetOffsetByPath(fd, "sinf;", &atom_offset, &st);
		if (ret != MQT_RET_OK) {
			return ret;
		}
	} else if (format == MQT_TYPE_AT3 || format == MQT_TYPE_MP4V) {
		return MQT_RET_NOT_FOUND;
	} else {
		dmsg("ERROR:mqtFGetSecInfoParams:unsupported data format.\n");
		return MQT_RET_NOT_SUPPORTED;
	}

	body_offset = atom_offset + 8;
	lseek(fd, body_offset, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "schm;", &params->schm.offset, &params->schm.st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, body_offset, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "schi;", &atom_offset, &st);
	if (ret != MQT_RET_OK) {
		return ret;
	}

	body_offset = atom_offset + 8;
	lseek(fd, body_offset, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "ckdt;", &params->ckdt.offset, &params->ckdt.st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, body_offset, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "ekbl;", &params->tekb.offset, &params->tekb.st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, body_offset, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "catb;", &params->catb.offset, &params->catb.st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, body_offset, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "cert;", &params->cert.offset, &params->cert.st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, body_offset, SEEK_SET);
	ret = mqtFGetOffsetByPath(fd, "csig;", &params->csig.offset, &params->csig.st);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return MQT_RET_OK;
}

/* Returns the sizes of the atoms of the security information of the track at offset. */
mqt_ret_t mqtFGetSecInfoSize(int fd, u_int64_t offset, int flags, MqtExtSecInfoSize *size)
{
	mqt_ret_t ret;
	MqtSecInfoParams params;

	if ((ret = mqtFGetSecInfoParams(fd, offset, flags, &params)) != MQT_RET_OK) {
		return ret;
	}
	size->schm_sz = params.schm.st.atom_size;
	size->ckdt_sz = params.ckdt.st.atom_size;
	size->tekb_sz = params.tekb.st.atom_size;
	size->catb_sz = params.catb.st.atom_size;
	size->cert_sz = params.cert.st.atom_size;
	size->csig_sz = params.csig.st.atom_size;
	return MQT_RET_OK;
}

/* Reads the atoms of the security information of the track at offset into the buffers of sinf. */
mqt_ret_t mqtFGetSecInfo(int fd, u_int64_t offset, int flags, MqtExtSecInfo *sinf)
{
	mqt_ret_t ret;
	MqtSecInfoParams params;
	int n;

	if ((ret = mqtFGetSecInfoParams(fd, offset, flags, &params)) != MQT_RET_OK) {
		return ret;
	}
	lseek(fd, params.schm.offset, SEEK_SET);
	if ((n = mqtRead(fd, sinf->schm_str, params.schm.st.atom_size)) != params.schm.st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	lseek(fd, params.ckdt.offset, SEEK_SET);
	if ((n = mqtRead(fd, sinf->ckdt_str, params.ckdt.st.atom_size)) != params.ckdt.st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	lseek(fd, params.tekb.offset, SEEK_SET);
	if ((n = mqtRead(fd, sinf->tekb_str, params.tekb.st.atom_size)) != params.tekb.st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	lseek(fd, params.catb.offset, SEEK_SET);
	if ((n = mqtRead(fd, sinf->catb_str, params.catb.st.atom_size)) != params.catb.st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	lseek(fd, params.cert.offset, SEEK_SET);
	if ((n = mqtRead(fd, sinf->cert_str, params.cert.st.atom_size)) != params.cert.st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	lseek(fd, params.csig.offset, SEEK_SET);
	if ((n = mqtRead(fd, sinf->csig_str, params.csig.st.atom_size)) != params.csig.st.atom_size) {
		return mqtFullReadErr(fd, n);
	}
	return MQT_RET_OK;
}
