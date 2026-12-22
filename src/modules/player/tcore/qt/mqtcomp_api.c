/*
 * The composer API of the QT library: builds the atom tree of a movie resource (movie header, tracks, media, sample
 * descriptions, sample tables, user data), completes its durations and writes it, after the file type and profile
 * atoms, to a buffer. mqtConvEncAt3ToMqt() makes a whole MQT file of the ATRAC3 data of an encoder.
 */
#include <sys/types.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "mqtcomp_api.h"
#include "common/mqt_common.h"
#include "common/mqt_sys.h"
#include "utils/atr3inf.h"

/* The brands of the file type atom, the scheme of the signatures, the vendor of the sample descriptions. */
#define MQT_BRAND_MQT 0x6d717420  /* "mqt " */
#define MQT_BRAND_QT 0x71742020   /* "qt  " */
#define MQT_SCHEME_OMGT 0x6f6d6774 /* "omgt" */
#define MQT_VENDOR_SONY 0x536f6e79 /* "Sony" */

/* The feature of the profile atom that carries the profile ID, and its default value. */
#define MQT_FEATURE_PRID 0x70726964 /* "prid" */
#define MQT_PRID_DEFAULT 0xc060

/* The size of the file type and profile atoms written before the movie resource. */
#define MQT_FTYP_SIZE 24
#define MQT_PRFL_SIZE 32

/* The integer part of the last diagonal element of an identity matrix: 1.0 in 2.30 fixed point (0x40000000). */
#define MQT_MATRIX_W_ONE 0x4000

/* The graphics mode (dither copy) and the opcolor of a video or base media information header. */
#define MQT_GRAPHICS_DITHER_COPY 0x40
#define MQT_OPCOLOR_DEFAULT 0x8000

/* The compression ID of a version 1 sound description of compressed data (-2). */
#define MQT_SOUND_COMPRESSED 0xfffe

/* The samples of PCM data one ATRAC3 sound unit (one sample of the media) holds. */
#define MQT_AT3_SAMPLES_PER_SU 1024

static void mqtSetPixAspRatioAtom(MqtPixAspRatioAtom *atom, u_int32_t h_spacing, u_int32_t v_spacing);

/* Returns a new movie resource (moov) with its movie header and user data, or NULL. */
MqtAtomPackage *mqtNewMovieResource(MqtAtomPackage *parent)
{
	MqtAtomPackage *movie;
	MqtAtomPackage *udta;
	MqtAtomPackage *ap;

	movie = mqtNewAtomPackage(MQT_TYPE_MOOV, NULL);
	if (movie == NULL) {
		return NULL;
	}
	ap = mqtNewAtomPackage(MQT_TYPE_MVHD, movie);
	if (ap == NULL) {
		goto error;
	}
	if (mqtAddAtomPackageToTree(movie, ap) != MQT_RET_OK) {
		mqtDelAtomPackage(ap);
		goto error;
	}
	udta = mqtNewAtomPackage(MQT_TYPE_UDTA, movie);
	if (udta == NULL) {
		goto error;
	}
	if (mqtAddAtomPackageToTree(movie, udta) != MQT_RET_OK) {
		mqtDelAtomPackage(udta);
		goto error;
	}
	ap = mqtNewAtomPackage(MQT_TYPE_MQDS, udta);
	if (ap == NULL) {
		goto error;
	}
	if (mqtAddAtomPackageToTree(udta, ap) != MQT_RET_OK) {
		mqtDelAtomPackage(ap);
		goto error;
	}
	return movie;

error:
	mqtDisposeMovieResource(movie);
	return NULL;
}

/* Frees the tree of movie. */
mqt_ret_t mqtDisposeMovieResource(MqtAtomPackage *movie)
{
	return mqtApplyFuncToTree(movie, NULL, MQT_EXEC_DELETE, MQT_ORDER_POST);
}

/* Sets the movie header: no duration yet, normal rate and volume, the identity matrix. */
mqt_ret_t mqtSetMovieResourceParams(MqtAtomPackage *movie, MqtMovieResourceParams *params)
{
	MqtAtomPackage *ap;
	MqtMovieHeaderAtom *mvhd;
	u_int32_t i;
	u_int32_t j;
	mqt_ret_t ret;

	ret = mqtFindAtomPackageByPath(movie, "mvhd;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	mvhd = (MqtMovieHeaderAtom *)ap->atom;
	mvhd->MovieHeader.Version = 0;
	mqtSetFlags(mvhd->MovieHeader.Flags, 0, 0, 0);
	mvhd->MovieHeader.CreationTime = params->CreationTime;
	mvhd->MovieHeader.ModificationTime = params->ModificationTime;
	mvhd->MovieHeader.TimeScale = params->TimeScale;
	mvhd->MovieHeader.Duration = 0;
	mqtSetFixed(1, 0, &mvhd->MovieHeader.PreferedRate);
	mvhd->MovieHeader.PreferedVolume = 0x100;
	mqtSetNBytes(mvhd->MovieHeader.Reserved, 0, 10);
	for (i = 0; i < 3; i++) {
		for (j = 0; j < 3; j++) {
			if (i == 0 && j == 0) {
				mqtSetFixed(1, 0, &mvhd->MovieHeader.Matrix[i][j]);
			} else if (i == 1 && j == 1) {
				mqtSetFixed(1, 0, &mvhd->MovieHeader.Matrix[i][j]);
			} else if (i == 2 && j == 2) {
				mqtSetFixed(MQT_MATRIX_W_ONE, 0, &mvhd->MovieHeader.Matrix[i][j]);
			} else {
				mqtSetFixed(0, 0, &mvhd->MovieHeader.Matrix[i][j]);
			}
		}
	}
	mvhd->MovieHeader.PreviewTime = 0;
	mvhd->MovieHeader.PreviewDuration = 0;
	mvhd->MovieHeader.PosterTime = 0;
	mvhd->MovieHeader.SelectionTime = 0;
	mvhd->MovieHeader.SelectionDuration = 0;
	mvhd->MovieHeader.CurrentTime = 0;
	mvhd->MovieHeader.NextTrackID = 1;
	return MQT_RET_OK;
}

/* Returns a new track of movie with its track header and edit list, or NULL. */
MqtAtomPackage *mqtNewTrack(MqtAtomPackage *movie, MqtAtomPackage *ref)
{
	MqtAtomPackage *track;
	MqtAtomPackage *edts;
	MqtAtomPackage *ap;

	track = mqtNewAtomPackage(MQT_TYPE_TRAK, movie);
	if (track == NULL) {
		return NULL;
	}
	if (mqtAddAtomPackageToTree(movie, track) != MQT_RET_OK) {
		mqtDelAtomPackage(track);
		goto error; /* NOTE: bug: the track is freed twice */
	}
	ap = mqtNewAtomPackage(MQT_TYPE_TKHD, track);
	if (ap == NULL) {
		goto error;
	}
	if (mqtAddAtomPackageToTree(track, ap) != MQT_RET_OK) {
		mqtDelAtomPackage(ap);
		goto error;
	}
	edts = mqtNewAtomPackage(MQT_TYPE_EDTS, track);
	if (edts == NULL) {
		goto error;
	}
	if (mqtAddAtomPackageToTree(track, edts) != MQT_RET_OK) {
		mqtDelAtomPackage(edts);
		goto error;
	}
	ap = mqtNewAtomPackage(MQT_TYPE_ELST, edts);
	if (ap == NULL) {
		goto error;
	}
	if (mqtAddAtomPackageToTree(edts, ap) != MQT_RET_OK) {
		mqtDelAtomPackage(ap);
		goto error;
	}
	return track;

error:
	mqtDisposeTrack(track);
	return NULL;
}

/* Frees the tree of track. */
mqt_ret_t mqtDisposeTrack(MqtAtomPackage *track)
{
	return mqtApplyFuncToTree(track, NULL, MQT_EXEC_DELETE, MQT_ORDER_POST);
}

/* Sets the track header (no duration yet, the identity matrix) and allocates the one entry of the edit list. */
mqt_ret_t mqtSetTrackParams(MqtAtomPackage *track, MqtTrackParams *params)
{
	MqtAtomPackage *ap;
	MqtTrackHeaderAtom *tkhd;
	MqtEditListAtom *elst;
	u_int32_t i;
	u_int32_t j;
	mqt_ret_t ret;

	ret = mqtFindAtomPackageByPath(track, "tkhd;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	tkhd = (MqtTrackHeaderAtom *)ap->atom;
	tkhd->Version = 0;
	mqtSetFlags(tkhd->Flags, params->Flags[0], params->Flags[1], params->Flags[2]);
	tkhd->CreationTime = params->CreationTime;
	tkhd->ModificationTime = params->ModificationTime;
	tkhd->TrackID = params->TrackID;
	mqtSetNBytes(tkhd->Reserved1, 0, 4);
	tkhd->Duration = 0;
	mqtSetNBytes(tkhd->Reserved2, 0, 8);
	tkhd->Layer = 0;
	tkhd->AlternateGroup = 0;
	tkhd->Volume = params->Volume;
	mqtSetNBytes(tkhd->Reserved3, 0, 2);
	for (i = 0; i < 3; i++) {
		for (j = 0; j < 3; j++) {
			if (i == 0 && j == 0) {
				mqtSetFixed(1, 0, &tkhd->Matrix[i][j]);
			} else if (i == 1 && j == 1) {
				mqtSetFixed(1, 0, &tkhd->Matrix[i][j]);
			} else if (i == 2 && j == 2) {
				mqtSetFixed(MQT_MATRIX_W_ONE, 0, &tkhd->Matrix[i][j]);
			} else {
				mqtSetFixed(0, 0, &tkhd->Matrix[i][j]);
			}
		}
	}
	tkhd->TrackWidth = params->TrackWidth;
	tkhd->TrackHeight = params->TrackHeight;

	ret = mqtFindAtomPackageByPath(track, "edts/elst;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	elst = (MqtEditListAtom *)ap->atom;
	elst->Version = 0;
	mqtSetFlags(elst->Flags, 0, 0, 0);
	elst->NumberOfEntries = 1;
	elst->EditListTable = malloc(sizeof(MqtEditListTable));
	if (elst->EditListTable == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	return MQT_RET_OK;
}

/*
 * Returns a new media of track with its header, handler and media information: the media header of the media type
 * (MQT_MEDIA_TYPE_*), the data reference and the empty sample tables. NULL if it cannot be made.
 */
MqtAtomPackage *mqtNewMedia(MqtAtomPackage *track, u_int32_t media_type)
{
	MqtAtomPackage *media;
	MqtAtomPackage *minf;
	MqtAtomPackage *header;
	MqtAtomPackage *dinf;
	MqtAtomPackage *stbl;
	MqtAtomPackage *ap;
	u_int32_t type;

	media = mqtNewAtomPackage(MQT_TYPE_MDIA, track);
	if (media == NULL) {
		return NULL;
	}
	if (mqtAddAtomPackageToTree(track, media) != MQT_RET_OK) {
		mqtDelAtomPackage(media);
		goto error; /* NOTE: bug: the media is freed twice */
	}
	ap = mqtNewAtomPackage(MQT_TYPE_MDHD, media);
	if (ap == NULL) {
		goto error;
	}
	if (mqtAddAtomPackageToTree(media, ap) != MQT_RET_OK) {
		mqtDelAtomPackage(ap);
		goto error;
	}
	ap = mqtNewAtomPackage(MQT_TYPE_HDLR, media);
	if (ap == NULL) {
		goto error;
	}
	if (mqtAddAtomPackageToTree(media, ap) != MQT_RET_OK) {
		mqtDelAtomPackage(ap);
		goto error;
	}
	ap = mqtNewAtomPackage(MQT_TYPE_MINF, media);
	if (ap == NULL) {
		goto error;
	}
	if (mqtAddAtomPackageToTree(media, ap) != MQT_RET_OK) {
		mqtDelAtomPackage(ap);
		goto error;
	}
	minf = ap;
	switch (media_type) {
	case MQT_MEDIA_TYPE_VIDE:
		type = MQT_TYPE_VMHD;
		break;
	case MQT_MEDIA_TYPE_SOUN:
		type = MQT_TYPE_SMHD;
		break;
	case MQT_MEDIA_TYPE_TEXT:
		type = MQT_TYPE_GMHD;
		break;
	default:
		dmsg("ERROR:mqtNewMedia():not supported\n!");
		goto error;
	}
	ap = mqtNewAtomPackage(type, minf);
	header = ap;
	if (header == NULL) {
		goto error;
	}
	if (mqtAddAtomPackageToTree(minf, header) != MQT_RET_OK) {
		mqtDelAtomPackage(header);
		goto error;
	}
	if (media_type == MQT_MEDIA_TYPE_TEXT) {
		ap = mqtNewAtomPackage(MQT_TYPE_GMIN, header);
		if (ap == NULL) {
			goto error;
		}
		if (mqtAddAtomPackageToTree(header, ap) != MQT_RET_OK) {
			mqtDelAtomPackage(ap);
			goto error;
		}
		ap = mqtNewAtomPackage(MQT_TYPE_TEXT, header);
		if (ap == NULL) {
			goto error;
		}
		if (mqtAddAtomPackageToTree(header, ap) != MQT_RET_OK) {
			mqtDelAtomPackage(ap);
			goto error;
		}
	}
	ap = mqtNewAtomPackage(MQT_TYPE_DINF, minf);
	dinf = ap;
	if (dinf == NULL) {
		goto error;
	}
	if (mqtAddAtomPackageToTree(minf, dinf) != MQT_RET_OK) {
		mqtDelAtomPackage(dinf);
		goto error;
	}
	ap = mqtNewAtomPackage(MQT_TYPE_DREF, dinf);
	if (ap == NULL) {
		goto error;
	}
	if (mqtAddAtomPackageToTree(dinf, ap) != MQT_RET_OK) {
		mqtDelAtomPackage(ap);
		goto error;
	}
	ap = mqtNewAtomPackage(MQT_TYPE_STBL, minf);
	stbl = ap;
	if (stbl == NULL) {
		goto error;
	}
	if (mqtAddAtomPackageToTree(minf, stbl) != MQT_RET_OK) {
		mqtDelAtomPackage(stbl);
		goto error;
	}
	ap = mqtNewAtomPackage(MQT_TYPE_STSD, stbl);
	if (ap == NULL) {
		goto error;
	}
	if (mqtAddAtomPackageToTree(stbl, ap) != MQT_RET_OK) {
		mqtDelAtomPackage(ap);
		goto error;
	}
	ap = mqtNewAtomPackage(MQT_TYPE_STTS, stbl);
	if (ap == NULL) {
		goto error;
	}
	if (mqtAddAtomPackageToTree(stbl, ap) != MQT_RET_OK) {
		mqtDelAtomPackage(ap);
		goto error;
	}
	ap = mqtNewAtomPackage(MQT_TYPE_STSC, stbl);
	if (ap == NULL) {
		goto error;
	}
	if (mqtAddAtomPackageToTree(stbl, ap) != MQT_RET_OK) {
		mqtDelAtomPackage(ap);
		goto error;
	}
	ap = mqtNewAtomPackage(MQT_TYPE_STSZ, stbl);
	if (ap == NULL) {
		goto error;
	}
	if (mqtAddAtomPackageToTree(stbl, ap) != MQT_RET_OK) {
		mqtDelAtomPackage(ap);
		goto error;
	}
	ap = mqtNewAtomPackage(MQT_TYPE_STCO, stbl);
	if (ap == NULL) {
		goto error;
	}
	if (mqtAddAtomPackageToTree(stbl, ap) != MQT_RET_OK) {
		mqtDelAtomPackage(ap);
		goto error;
	}
	return media;

error:
	mqtDisposeMedia(media);
	return NULL;
}

/* Frees the tree of media. */
mqt_ret_t mqtDisposeMedia(MqtAtomPackage *media)
{
	return mqtApplyFuncToTree(media, NULL, MQT_EXEC_DELETE, MQT_ORDER_POST);
}

/*
 * Sets the media header and handler of media, the data reference to the file itself, the media information header
 * of its media type and empty sample tables.
 */
mqt_ret_t mqtSetMediaParams(MqtAtomPackage *media, MqtMediaParams *params)
{
	MqtAtomPackage *ap;
	MqtMediaHeaderAtom *mdhd;
	MqtHandlerReferenceAtom *hdlr;
	MqtDataReferenceAtom *dref;
	MqtVideoMediaInformationHeaderAtom *vmhd;
	MqtSoundMediaInformationHeaderAtom *smhd;
	MqtBaseMediaInfoAtom *gmin;
	MqtTextAtom *text;
	MqtSampleDescriptionAtom *stsd;
	MqtTimeToSampleAtom *stts;
	MqtSampleToChunkAtom *stsc;
	MqtSampleSizeAtom *stsz;
	MqtChunkOffsetAtom *stco;
	u_int32_t i;
	u_int32_t j;
	mqt_ret_t ret;

	ret = mqtFindAtomPackageByPath(media, "mdhd;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	mdhd = (MqtMediaHeaderAtom *)ap->atom;
	mdhd->Version = 0;
	mqtSetFlags(mdhd->Flags, 0, 0, 0);
	mdhd->CreationTime = params->CreationTime;
	mdhd->ModificationTime = params->ModificationTime;
	mdhd->TimeScale = params->TimeScale;
	mdhd->Duration = 0;
	mdhd->Language = 0;
	mdhd->Quality = 0;

	ret = mqtFindAtomPackageByPath(media, "hdlr;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	hdlr = (MqtHandlerReferenceAtom *)ap->atom;
	hdlr->Version = 0;
	mqtSetFlags(hdlr->Flags, 0, 0, 0);
	bytencpy(hdlr->ComponentType, "mhlr", 4);
	mqtSetUInt32ToStr(params->MediaHandlerSubType, hdlr->ComponentSubType);
	memset(hdlr->ComponentManufacturer, 0, 4);
	hdlr->ComponentFlags = 1;
	hdlr->ComponentFlagsMask = 0;
	ret = mqtSetStr255(hdlr->ComponentName, 256, params->MediaHandlerName, strlen(params->MediaHandlerName) + 1);
	if (ret != MQT_RET_OK) {
		return ret;
	}

	ret = mqtFindAtomPackageByPath(media, "minf/dinf/dref;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	dref = (MqtDataReferenceAtom *)ap->atom;
	dref->Version = 0;
	mqtSetFlags(dref->Flags, 0, 0, 0);
	dref->NumberOfEntries = 1;
	dref->DataReference = malloc(sizeof(MqtDataReference));
	if (dref->DataReference == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	dref->DataReference->url.Size = sizeof(MqtDataReferenceUrl);
	dref->DataReference->url.Type = MQT_TYPE_URL;
	dref->DataReference->url.Version = 0;
	mqtSetFlags(dref->DataReference->url.Flags, 0, 0, 1);

	if (params->MediaType == MQT_MEDIA_TYPE_VIDE) {
		ret = mqtFindAtomPackageByPath(media, "minf/vmhd;", &ap);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		vmhd = (MqtVideoMediaInformationHeaderAtom *)ap->atom;
		vmhd->Version = 0;
		mqtSetFlags(vmhd->Flags, 0, 0, 1);
		vmhd->GraphicsMode = MQT_GRAPHICS_DITHER_COPY;
		vmhd->Opcolor.r = MQT_OPCOLOR_DEFAULT;
		vmhd->Opcolor.g = MQT_OPCOLOR_DEFAULT;
		vmhd->Opcolor.b = MQT_OPCOLOR_DEFAULT;
	} else if (params->MediaType == MQT_MEDIA_TYPE_SOUN) {
		ret = mqtFindAtomPackageByPath(media, "minf/smhd;", &ap);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		smhd = (MqtSoundMediaInformationHeaderAtom *)ap->atom;
		smhd->Version = 0;
		mqtSetFlags(smhd->Flags, 0, 0, 0);
		smhd->Balance = 0;
		mqtSetNBytes(smhd->Reserved, 0, 2);
	} else if (params->MediaType == MQT_MEDIA_TYPE_TEXT) {
		ret = mqtFindAtomPackageByPath(media, "minf/gmhd/gmin;", &ap);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		gmin = (MqtBaseMediaInfoAtom *)ap->atom;
		gmin->Version = 0;
		mqtSetFlags(gmin->Flags, 0, 0, 0);
		gmin->GraphicsMode = MQT_GRAPHICS_DITHER_COPY;
		gmin->Opcolor.r = MQT_OPCOLOR_DEFAULT;
		gmin->Opcolor.g = MQT_OPCOLOR_DEFAULT;
		gmin->Opcolor.b = MQT_OPCOLOR_DEFAULT;
		gmin->Balance = 0;
		mqtSetNBytes(gmin->Reserved, 0, 2);
		ret = mqtFindAtomPackageByPath(media, "minf/gmhd/text;", &ap);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		text = (MqtTextAtom *)ap->atom;
		for (i = 0; i < 3; i++) {
			for (j = 0; j < 3; j++) {
				if ((i == 0 && j == 0) || (i == 1 && j == 1)) {
					mqtSetFixed(1, 0, &text->Matrix[i][j]);
				} else if (i == 2 && j == 2) {
					mqtSetFixed(MQT_MATRIX_W_ONE, 0, &text->Matrix[i][j]);
				} else {
					mqtSetFixed(0, 0, &text->Matrix[i][j]);
				}
			}
		}
	} else {
		dmsg("ERROR:mqtSetMediaParams():not supported!\n");
		return MQT_RET_NOT_SUPPORTED;
	}

	ret = mqtFindAtomPackageByPath(media, "minf/stbl/stsd;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	stsd = (MqtSampleDescriptionAtom *)ap->atom;
	stsd->Version = 0;
	mqtSetFlags(stsd->Flags, 0, 0, 0);
	stsd->NumberOfEntries = 0;
	stsd->SampleDescriptionTable = NULL;

	ret = mqtFindAtomPackageByPath(media, "minf/stbl/stts;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	stts = (MqtTimeToSampleAtom *)ap->atom;
	stts->Version = 0;
	mqtSetFlags(stts->Flags, 0, 0, 0);
	stts->NumberOfEntries = 0;
	stts->TimeToSampleTable = NULL;

	ret = mqtFindAtomPackageByPath(media, "minf/stbl/stsc;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	stsc = (MqtSampleToChunkAtom *)ap->atom;
	stsc->Version = 0;
	mqtSetFlags(stsc->Flags, 0, 0, 0);
	stsc->NumberOfEntries = 0;
	stsc->SampleToChunkTable = NULL;

	ret = mqtFindAtomPackageByPath(media, "minf/stbl/stsz;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	stsz = (MqtSampleSizeAtom *)ap->atom;
	stsz->Version = 0;
	mqtSetFlags(stsz->Flags, 0, 0, 0);
	stsz->SampleSize = 0;
	stsz->NumberOfEntries = 0;
	stsz->SampleSizeTable = NULL;

	ret = mqtFindAtomPackageByPath(media, "minf/stbl/stco;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	stco = (MqtChunkOffsetAtom *)ap->atom;
	stco->Version = 0;
	mqtSetFlags(stco->Flags, 0, 0, 0);
	stco->NumberOfEntries = 0;
	stco->ChunkOffsetTable = NULL;
	return MQT_RET_OK;
}

/* Adds an entry to the sample description atom of media and returns it, or NULL. */
static MqtSampleDescriptionTable *mqtNewSampleDescriptionTable(MqtAtomPackage *media)
{
	MqtAtomPackage *ap;
	MqtSampleDescriptionAtom *stsd;
	MqtSampleDescriptionTable *table;

	if (mqtFindAtomPackageByPath(media, "minf/stbl/stsd;", &ap) != MQT_RET_OK) {
		return NULL;
	}
	stsd = (MqtSampleDescriptionAtom *)ap->atom;
	table = stsd->SampleDescriptionTable;
	stsd->NumberOfEntries++;
	stsd->SampleDescriptionTable = realloc(table, stsd->NumberOfEntries * sizeof(MqtSampleDescriptionTable));
	if (stsd->SampleDescriptionTable == NULL) {
		free(table);
		return NULL;
	}
	return &stsd->SampleDescriptionTable[stsd->NumberOfEntries - 1];
}

MqtSampleDescriptionTable *mqtNewSampleDescATR3(MqtAtomPackage *media, MqtAtomPackage *ref)
{
	return mqtNewSampleDescriptionTable(media);
}

void mqtDisposeSampleDescATR3(MqtSampleDescriptionTable *desc)
{}

/*
 * Sets an ATRAC3 sound description, plain (at3) or protected (drma), with its decompression parameters taken from
 * stsd.
 */
mqt_ret_t mqtSetSampleDescATR3(MqtSampleDescriptionTable *desc, MqtSoundParams *params, mqt_stsd_t *stsd)
{
	u_int32_t i;
	mqt_ret_t ret;

	desc->sdv1.desc.dataFormat = params->dataFormat;
	desc->sdv1.desc.resvd1 = 0;
	desc->sdv1.desc.resvd2 = 0;
	desc->sdv1.desc.dataRefIndex = 1;
	desc->sdv1.desc.version = 1;
	desc->sdv1.desc.revlevel = 0;
	desc->sdv1.desc.vendor = MQT_VENDOR_SONY;
	desc->sdv1.desc.numChannels = params->numChannels;
	desc->sdv1.desc.sampleSize = params->sampleSize;
	desc->sdv1.desc.compressionID = MQT_SOUND_COMPRESSED;
	desc->sdv1.desc.packetSize = 0;
	desc->sdv1.desc.sampleRate = params->sampleRate;
	desc->sdv1.samplesPerPacket = params->samplesPerPacket;
	desc->sdv1.bytesPerPacket = params->bytesPerPacket;
	desc->sdv1.bytesPerFrame = params->bytesPerFrame;
	desc->sdv1.bytesPerSample = params->bytesPerSample;
	desc->sdv1.NumberOfExtEntries = 0;
	desc->sdv1.sdex = NULL;
	if (params->dataFormat == MQT_TYPE_AT3 || params->dataFormat == MQT_TYPE_DRMA) {
		desc->sdv1.NumberOfExtEntries = 1;
	} else {
		return MQT_RET_NOT_SUPPORTED;
	}
	if (desc->sdv1.NumberOfExtEntries != 0) {
		desc->sdv1.sdex = malloc(desc->sdv1.NumberOfExtEntries * sizeof(MqtSampleDescriptionExt));
		if (desc->sdv1.sdex == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
	}
	ret = mqtSetDecompParamsAtom((MqtDecompParamsAtom *)desc->sdv1.sdex, stsd, params->dataFormat == MQT_TYPE_DRMA);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	desc->sdv1.desc.descSize = 0x34;
	for (i = 0; i < desc->sdv1.NumberOfExtEntries; i++) {
		desc->sdv1.desc.descSize += desc->sdv1.sdex[i].base.size;
	}
	return MQT_RET_OK;
}

MqtSampleDescriptionTable *mqtNewSampleDescMP4V(MqtAtomPackage *media, MqtAtomPackage *ref)
{
	return mqtNewSampleDescriptionTable(media);
}

void mqtDisposeSampleDescMP4V(MqtSampleDescriptionTable *desc)
{}

/*
 * Sets a video sample description: MPEG-4 (mp4v) with its elementary stream description, JPEG (jpeg), or one of
 * them protected (drmv) with its original format, the security information of stsd and the pixel aspect ratio.
 */
mqt_ret_t mqtSetSampleDescMP4V(MqtSampleDescriptionTable *desc, MqtVideoDescParams *params, mqt_stsd_t *stsd)
{
	u_int32_t n = 0;
	u_int32_t i;
	mqt_ret_t ret;

	desc->vide.DataFormat = params->DataFormat;
	desc->vide.Reserved1 = 0;
	desc->vide.Reserved2 = 0;
	desc->vide.DataRefIndex = 1;
	desc->vide.Version = 0;
	desc->vide.RevisionLevel = 0;
	desc->vide.Vendor = params->Vendor;
	desc->vide.TemporalQuality = 1023;
	desc->vide.SpatialQuality = 1024;
	desc->vide.Width = params->Width;
	desc->vide.Height = params->Height;
	desc->vide.HorizontalResolution = params->HorizontalResolution;
	desc->vide.VerticalResolution = params->VerticalResolution;
	desc->vide.DataSize = 0;
	desc->vide.FrameCount = 1;
	memset(desc->vide.CompressorName, 0, 32);
	ret = mqtSetStr255(desc->vide.CompressorName, 32, params->CompressorName, strlen(params->CompressorName) + 1);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	desc->vide.Depth = 24;
	desc->vide.ColorTableID = -1;
	desc->vide.NumberOfExtEntries = 0;
	desc->vide.sdex = NULL;
	if (params->DataFormat == MQT_TYPE_MP4V) {
		desc->vide.NumberOfExtEntries = 2;
	} else if (params->DataFormat == MQT_TYPE_DRMV) {
		if (stsd->format == MQT_TYPE_MP4V) {
			desc->vide.NumberOfExtEntries = 4;
		} else if (stsd->format == MQT_TYPE_JPEG) {
			desc->vide.NumberOfExtEntries = 3;
		} else {
			return MQT_RET_NOT_SUPPORTED;
		}
	} else if (params->DataFormat == MQT_TYPE_JPEG) {
		desc->vide.NumberOfExtEntries = 1;
	} else {
		return MQT_RET_NOT_SUPPORTED;
	}
	if (desc->vide.NumberOfExtEntries != 0) {
		desc->vide.sdex = malloc(desc->vide.NumberOfExtEntries * sizeof(MqtSampleDescriptionExt));
		if (desc->vide.sdex == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
	}
	if (params->DataFormat == MQT_TYPE_MP4V) {
		mqtSetESDescAtom((MqtESDescAtom *)&desc->vide.sdex[n++]);
		mqtSetPixAspRatioAtom((MqtPixAspRatioAtom *)&desc->vide.sdex[n], stsd->pasp_h_spacing,
		    stsd->pasp_v_spacing);
	} else if (params->DataFormat == MQT_TYPE_DRMV) {
		mqtSetAudioFormatAtom((MqtAudioFormatAtom *)&desc->vide.sdex[n++], stsd->format);
		if (stsd->format == MQT_TYPE_MP4V) {
			mqtSetESDescAtom((MqtESDescAtom *)&desc->vide.sdex[n++]);
		}
		ret = mqtSetSecInfoDescAtom((MqtSecInfoDescAtom *)&desc->vide.sdex[n++], stsd);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		mqtSetPixAspRatioAtom((MqtPixAspRatioAtom *)&desc->vide.sdex[n], stsd->pasp_h_spacing,
		    stsd->pasp_v_spacing);
	} else if (params->DataFormat == MQT_TYPE_JPEG) {
		mqtSetPixAspRatioAtom((MqtPixAspRatioAtom *)&desc->vide.sdex[n], stsd->pasp_h_spacing,
		    stsd->pasp_v_spacing);
	}
	desc->vide.DescSize = 0x56;
	for (i = 0; i < desc->vide.NumberOfExtEntries; i++) {
		desc->vide.DescSize += desc->vide.sdex[i].base.size;
	}
	return MQT_RET_OK;
}

MqtSampleDescriptionTable *mqtNewSampleDescText(MqtAtomPackage *media, MqtAtomPackage *ref)
{
	return mqtNewSampleDescriptionTable(media);
}

void mqtDisposeSampleDescText(MqtSampleDescriptionTable *desc)
{}

static void mqtSetColor(MqtOpColor *dst, MqtOpColor *src)
{
	dst->r = src->r;
	dst->g = src->g;
	dst->b = src->b;
}

/* Sets a text sample description: the default style is 12-point Helvetica. */
mqt_ret_t mqtSetSampleDescText(MqtSampleDescriptionTable *desc, MqtTextParams *params)
{
	mqt_ret_t ret;

	desc->text.DataFormat = params->DataFormat;
	desc->text.Reserved1 = 0;
	desc->text.Reserved2 = 0;
	desc->text.DataRefIndex = 1;
	desc->text.DisplayFlags = params->DisplayFlags;
	desc->text.TextJustification = params->TextJustification;
	mqtSetColor(&desc->text.BGColor, &params->BGColor);
	desc->text.DefaultTextBox.top = 0;
	desc->text.DefaultTextBox.left = 0;
	desc->text.DefaultTextBox.bottom = 0;
	desc->text.DefaultTextBox.right = 0;
	desc->text.DefaultStyle.ScrpStartChar = 0;
	desc->text.DefaultStyle.ScrpHeight = 12;
	desc->text.DefaultStyle.ScrpAscent = 9;
	desc->text.DefaultStyle.ScrpFont = 21;
	desc->text.DefaultStyle.ScrpFace = 0;
	desc->text.DefaultStyle.TxFlags = 0;
	desc->text.DefaultStyle.ScrpSize = 12;
	mqtSetColor(&desc->text.DefaultStyle.ScrpColor, &params->FGColor);
	ret = mqtSetStr255(desc->text.DefaultFontName, 256, "Helvetica", 10);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	desc->text.DescSize = 59 + desc->text.DefaultFontName[0];
	return MQT_RET_OK;
}

/* Starts adding samples to media: empties its sample tables. */
mqt_ret_t mqtBeginMediaDataSet(MqtAtomPackage *media, MqtMediaDataSet *set, u_int32_t flags)
{
	MqtAtomPackage *ap;
	MqtHandlerReferenceAtom *hdlr;
	MqtSampleDescriptionAtom *stsd;
	mqt_ret_t ret;

	set->NumberOfChunks = 0;
	set->NumberOfSamples = 0;
	ret = mqtFindAtomPackageByPath(media, "hdlr;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	hdlr = (MqtHandlerReferenceAtom *)ap->atom;
	set->HandlerType = MQT_GET_UINT32(hdlr->ComponentSubType);
	ret = mqtFindAtomPackageByPath(media, "minf/stbl/stsd;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	stsd = (MqtSampleDescriptionAtom *)ap->atom;
	if (stsd->NumberOfEntries != 0) {
		set->DataFormat = stsd->SampleDescriptionTable[0].sdh.DataFormat;
	}
	ret = mqtFindAtomPackageByPath(media, "minf/stbl/stts;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	set->stts = (MqtTimeToSampleAtom *)ap->atom;
	set->stts->NumberOfEntries = 0;
	set->Reserved1 = 0;
	ret = mqtFindAtomPackageByPath(media, "minf/stbl/stsc;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	set->stsc = (MqtSampleToChunkAtom *)ap->atom;
	set->stsc->NumberOfEntries = 0;
	ret = mqtFindAtomPackageByPath(media, "minf/stbl/stsz;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	set->stsz = (MqtSampleSizeAtom *)ap->atom;
	set->stsz->NumberOfEntries = 0;
	ret = mqtFindAtomPackageByPath(media, "minf/stbl/stco;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	set->stco = (MqtChunkOffsetAtom *)ap->atom;
	set->stco->NumberOfEntries = 0;
	return MQT_RET_OK;
}

/*
 * Adds a sample of sample_size bytes and sample_duration to the sample tables of set; with MQT_SAMPLE_LAST_IN_CHUNK in
 * flags it closes the chunk, whose samples take the sample description sd_id.
 */
mqt_ret_t mqtAddMediaSample(MqtMediaDataSet *set, u_int32_t sample_no, u_int32_t sample_size, u_int32_t sample_duration,
    u_int32_t sd_id, u_int32_t flags)
{
	MqtTimeToSampleAtom *stts = set->stts;
	MqtSampleToChunkAtom *stsc = set->stsc;
	MqtSampleSizeAtom *stsz = set->stsz;
	void *table;
	u_int32_t n;

	if (sample_size == 0) {
		return MQT_RET_MALFORMED_INPUT;
	}
	n = stts->NumberOfEntries;
	if (n != 0 && stts->TimeToSampleTable[n - 1].SampleDuration == sample_duration) {
		stts->TimeToSampleTable[n - 1].SampleCount++;
	} else {
		stts->NumberOfEntries++;
		n = stts->NumberOfEntries;
		table = stts->TimeToSampleTable;
		stts->TimeToSampleTable = realloc(table, n * sizeof(MqtTimeToSampleTable));
		if (stts->TimeToSampleTable == NULL) {
			free(table);
			return MQT_RET_MALLOC_FAILED;
		}
		stts->TimeToSampleTable[n - 1].SampleCount = 1;
		stts->TimeToSampleTable[n - 1].SampleDuration = sample_duration;
	}
	set->NumberOfSamples++;
	if (flags & MQT_SAMPLE_LAST_IN_CHUNK) {
		set->NumberOfChunks++;
		n = stsc->NumberOfEntries;
		if (n == 0 || stsc->SampleToChunkTable[n - 1].SamplePerChunk != set->NumberOfSamples
		    || stsc->SampleToChunkTable[n - 1].SampleDescriptionID != sd_id) {
			stsc->NumberOfEntries++;
			n = stsc->NumberOfEntries;
			table = stsc->SampleToChunkTable;
			stsc->SampleToChunkTable = realloc(table, n * sizeof(MqtSampleToChunkTable));
			if (stsc->SampleToChunkTable == NULL) {
				free(table);
				return MQT_RET_MALLOC_FAILED;
			}
			stsc->SampleToChunkTable[n - 1].FirstChunk = set->NumberOfChunks;
			stsc->SampleToChunkTable[n - 1].SamplePerChunk = set->NumberOfSamples;
			stsc->SampleToChunkTable[n - 1].SampleDescriptionID = sd_id;
		}
		set->NumberOfSamples = 0;
	}
	table = stsz->SampleSizeTable;
	stsz->NumberOfEntries++;
	n = stsz->NumberOfEntries;
	stsz->SampleSizeTable = realloc(table, n * sizeof(u_int32_t));
	if (stsz->SampleSizeTable == NULL) {
		free(table);
		return MQT_RET_MALLOC_FAILED;
	}
	stsz->SampleSizeTable[n - 1] = sample_size;
	return MQT_RET_OK;
}

/*
 * Ends adding samples to media: a sample size table whose sizes are all the same becomes that size, and the chunk
 * offset table is allocated for the chunks.
 */
mqt_ret_t mqtEndMediaDataSet(MqtAtomPackage *media, MqtMediaDataSet *set, u_int32_t flags)
{
	MqtSampleSizeAtom *stsz = set->stsz;
	MqtChunkOffsetAtom *stco = set->stco;
	u_int32_t size;
	u_int32_t i;

	if (stsz->NumberOfEntries != 0) {
		size = stsz->SampleSizeTable[0];
		for (i = 0; i < stsz->NumberOfEntries && size == stsz->SampleSizeTable[i]; i++) {
		}
		if (i == stsz->NumberOfEntries) {
			free(stsz->SampleSizeTable);
			stsz->SampleSizeTable = NULL;
			stsz->SampleSize = size;
		}
	}
	if (set->NumberOfSamples != 0) {
		dmsg("WARNING:mqtEndMediaDataSet():lost samples are found!\n");
		dmsg("%d\n", set->NumberOfSamples);
	}
	stco->NumberOfEntries = set->NumberOfChunks;
	stco->ChunkOffsetTable = malloc(stco->NumberOfEntries * sizeof(u_int32_t));
	if (stco->ChunkOffsetTable == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	return MQT_RET_OK;
}

/* Returns in *size_p the size of the chunk chunk_no (from 0) of media. */
mqt_ret_t mqtGetChunkSize(MqtAtomPackage *media, u_int32_t chunk_no, u_int32_t *size_p)
{
	MqtAtomPackage *ap;
	MqtChunkOffsetAtom *stco;
	MqtSampleSizeAtom *stsz;
	MqtSampleToChunkAtom *stsc;
	u_int32_t first;
	u_int32_t end;
	mqt_ret_t ret;

	ret = mqtFindAtomPackageByPath(media, "minf/stbl/stco;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	stco = (MqtChunkOffsetAtom *)ap->atom;
	ret = mqtFindAtomPackageByPath(media, "minf/stbl/stsz;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	stsz = (MqtSampleSizeAtom *)ap->atom;
	ret = mqtFindAtomPackageByPath(media, "minf/stbl/stsc;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	stsc = (MqtSampleToChunkAtom *)ap->atom;
	if (stco->NumberOfEntries - 1 < chunk_no) {
		return MQT_RET_ACCESS_INVALID_CHUNK;
	}
	ret = mqtConvChunkNumToSampleNum(stsc, stco, chunk_no, &first, &end);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtGetBytesBetweenSamples(stsz, first, end, size_p);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return MQT_RET_OK;
}

/* Sets the offset in the file of the chunk chunk_no (from 0) of media. */
mqt_ret_t mqtSetChunkOffset(MqtAtomPackage *media, u_int32_t chunk_no, u_int32_t offset)
{
	MqtAtomPackage *ap;
	MqtChunkOffsetAtom *stco;
	mqt_ret_t ret;

	ret = mqtFindAtomPackageByPath(media, "minf/stbl/stco;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	stco = (MqtChunkOffsetAtom *)ap->atom;
	if (stco->NumberOfEntries - 1 < chunk_no) {
		return MQT_RET_ACCESS_INVALID_CHUNK;
	}
	stco->ChunkOffsetTable[chunk_no] = offset;
	return MQT_RET_OK;
}

/* Returns in *ntracks_p the number of tracks of movie: one less than the next track ID. */
static mqt_ret_t mqtGetTrackNum(MqtAtomPackage *movie, u_int32_t *ntracks_p)
{
	MqtAtomPackage *ap;
	mqt_ret_t ret;

	ret = mqtFindAtomPackageByPath(movie, "mvhd;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	*ntracks_p = ((MqtMovieHeaderAtom *)ap->atom)->MovieHeader.NextTrackID - 1;
	return MQT_RET_OK;
}

/* Converts time from the time scale from_scale to the time scale to_scale. */
static void mqtConvScaledTime(u_int32_t time, u_int32_t from_scale, u_int32_t *time_p, u_int32_t to_scale)
{
	*time_p = (u_int64_t)time * to_scale / from_scale;
}

/*
 * Sets the durations of movie from its samples: of each media, of each track and its edit list in the time scale of
 * the movie, and of the movie, the longest track.
 */
mqt_ret_t mqtCompleteMovieResource(MqtAtomPackage *movie)
{
	char trak_path[] = "trak;";
	char path[22];
	MqtAtomPackage *ap;
	u_int32_t ntracks;
	MqtAtomPackage *track;
	u_int32_t media_duration;
	MqtMovieHeaderAtom *mvhd;
	u_int32_t nsamples;
	MqtMediaHeaderAtom *mdhd;
	MqtTrackHeaderAtom *tkhd;
	MqtEditListAtom *elst;
	u_int32_t duration = 0;
	u_int32_t i;
	u_int32_t j;
	mqt_ret_t ret;

	ret = mqtFindAtomPackageByPath(movie, "mvhd;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	mvhd = (MqtMovieHeaderAtom *)ap->atom;
	ret = mqtGetTrackNum(movie, &ntracks);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	for (i = 0; i < ntracks; i++) {
		ret = mqtSetIndexToPath(trak_path, i, path, sizeof(path));
		if (ret != MQT_RET_OK) {
			return ret;
		}
		ret = mqtFindAtomPackageByPath(movie, path, &track);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		ret = mqtFindAtomPackageByPath(track, "mdia/minf/stbl/stsz;", &ap);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		nsamples = ((MqtSampleSizeAtom *)ap->atom)->NumberOfEntries;
		ret = mqtFindAtomPackageByPath(track, "mdia/minf/stbl/stts;", &ap);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		ret = mqtConvSampleNumToTime((MqtTimeToSampleAtom *)ap->atom, nsamples, &media_duration);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		ret = mqtFindAtomPackageByPath(track, "mdia/mdhd;", &ap);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		mdhd = (MqtMediaHeaderAtom *)ap->atom;
		mdhd->Duration = media_duration;
		ret = mqtFindAtomPackageByPath(track, "tkhd;", &ap);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		tkhd = (MqtTrackHeaderAtom *)ap->atom;
		mqtConvScaledTime(mdhd->Duration, mdhd->TimeScale, &tkhd->Duration, mvhd->MovieHeader.TimeScale);
		if (tkhd->Duration >= duration) {
			duration = tkhd->Duration;
		}
		ret = mqtFindAtomPackageByPath(track, "edts/elst;", &ap);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		elst = (MqtEditListAtom *)ap->atom;
		for (j = 0; j < elst->NumberOfEntries; j++) {
			elst->EditListTable[j].TrackDuration = tkhd->Duration;
			elst->EditListTable[j].MediaTime = 0;
			mqtSetFixed(1, 0, &elst->EditListTable[j].MediaRate);
		}
	}
	mvhd->MovieHeader.Duration = duration;
	return MQT_RET_OK;
}

/* Completes movie and returns in *size_p the size mqtGetMovieResource() writes. */
mqt_ret_t mqtGetMovieResourceSize(MqtAtomPackage *movie, u_int32_t *size_p)
{
	mqt_ret_t ret;

	ret = mqtCompleteMovieResource(movie);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtApplyFuncToTree(movie, NULL, MQT_EXEC_CALC_SIZE, MQT_ORDER_POST);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	*size_p = movie->atom->size + MQT_FTYP_SIZE + MQT_PRFL_SIZE;
	return MQT_RET_OK;
}

/*
 * Sets the level code of the profile ID at the end of the profile atom prfl of size bytes from the bit rate of the
 * first protected ATRAC3 track of movie.
 */
static mqt_ret_t mqtModifyProfileIDForLGAT3(MqtAtomPackage *movie, u_char *prfl, u_int32_t size)
{
	MqtAtomPackage *track;
	u_int32_t pos;
	MqtAtomPackage *ap;
	u_int32_t code;
	MqtSampleDescriptionAtom *stsd;
	MqtDecompParamsAtom *wave;
	u_int32_t ntracks;
	u_int32_t i;
	mqt_ret_t ret;

	ntracks = mqtCountBrosAtom(movie, MQT_TYPE_TRAK);
	for (i = 0; i < ntracks; i++) {
		ret = mqtFindAtomPackageByTypeAndParent(movie, MQT_TYPE_TRAK, i, &track, &pos);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		ret = mqtFindAtomPackageByPath(track, "mdia/minf/stbl/stsd;", &ap);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		stsd = (MqtSampleDescriptionAtom *)ap->atom;
		if (stsd->NumberOfEntries > 1) {
			return MQT_RET_NOT_SUPPORTED;
		}
		if (stsd->SampleDescriptionTable[0].sdh.DataFormat == MQT_TYPE_DRMA) {
			wave = (MqtDecompParamsAtom *)mqtGetSampleDescriptionExt(stsd->SampleDescriptionTable,
			    MQT_TYPE_WAVE, 0);
			if (wave == NULL) {
				return MQT_RET_NOT_FOUND;
			}
			if (wave->frma.format == MQT_TYPE_AT3) {
				ret = mqtGetPridAt3LevelCode(wave->strd.BitRate, &code);
				if (ret != MQT_RET_OK) {
					return ret;
				}
				break;
			}
		}
	}
	if (i < ntracks) {
		prfl[size - 1] = code;
	}
	return MQT_RET_OK;
}

static mqt_ret_t mqtGetDefaultFileTypeCompAtom(u_char *buf);
static mqt_ret_t mqtGetDefaultProfileAtom(u_char *buf);

/* Writes to buf the file type atom, the profile atom and the movie resource, completed by mqtGetMovieResourceSize(). */
mqt_ret_t mqtGetMovieResource(MqtAtomPackage *movie, u_char *buf)
{
	MqtExecArgs args;
	u_char ftyp[MQT_FTYP_SIZE];
	u_char prfl[MQT_PRFL_SIZE];
	mqt_ret_t ret;

	ret = mqtGetDefaultFileTypeCompAtom(ftyp);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	memmove(buf, ftyp, MQT_FTYP_SIZE);
	buf += MQT_FTYP_SIZE;
	ret = mqtGetDefaultProfileAtom(prfl);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtModifyProfileIDForLGAT3(movie, prfl, MQT_PRFL_SIZE);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	memmove(buf, prfl, MQT_PRFL_SIZE);
	buf += MQT_PRFL_SIZE;
	args.fd = 0;
	args.buf = buf;
	return mqtApplyFuncToTree(movie, &args, MQT_EXEC_WRITE, MQT_ORDER_PRE);
}

/* Adds to parent an opaque extension atom (EXTD) that writes atom. */
mqt_ret_t mqtAddExtAtom(MqtAtomPackage *parent, MqtBaseAtom *atom)
{
	MqtAtomPackage *ap;
	mqt_ret_t ret;

	if (parent == NULL || atom == NULL) {
		return MQT_RET_MALFORMED_INPUT;
	}
	ap = mqtNewAtomPackage(MQT_TYPE_EXTD, parent);
	if (ap != NULL) {
		ret = mqtAddAtomPackageToTree(parent, ap);
		if (ret != MQT_RET_OK) {
			mqtDelAtomPackage(ap);
			return ret;
		}
		ap->atom = atom;
	} else {
		return MQT_RET_MALLOC_FAILED;
	}
	return MQT_RET_OK;
}

/* Returns a new user data atom (udta) of parent, or NULL. */
MqtAtomPackage *mqtNewUserData(MqtAtomPackage *parent)
{
	MqtAtomPackage *udta;
	mqt_ret_t ret;

	udta = mqtNewAtomPackage(MQT_TYPE_UDTA, parent);
	if (udta != NULL) {
		ret = mqtAddAtomPackageToTree(parent, udta);
		if (ret != MQT_RET_OK) {
			return NULL;
		}
	}
	return udta;
}

/*
 * Adds the user data entry ent to udta: a text entry, the content duration (cdur), the signatures (sign: for each
 * signer its scheme, targets, signer and signatures) or the track property (tkpt, in an mqds container).
 */
mqt_ret_t mqtAddUserDataEnt(MqtAtomPackage *udta, void *ent)
{
	u_int32_t type = ((MqtBaseAtom *)ent)->type;
	MqtAtomPackage *ap = NULL;
	mqt_ret_t ret;

	if (mqtIsTextUserDataType(type) || type == MQT_TYPE_CDUR) {
		ap = mqtNewAtomPackage(type, udta);
		if (ap == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
		if ((ret = mqtAddAtomPackageToTree(udta, ap)) != MQT_RET_OK) {
			return ret;
		}
	} else if (type == MQT_TYPE_SIGN) {
		MqtAtomPackage *sign;
		u_int32_t i;
		u_int32_t nunits;
		MqtAtomPackage *schp;

		sign = mqtNewAtomPackage(MQT_TYPE_SIGN, udta);
		if (sign == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
		if ((ret = mqtAddAtomPackageToTree(udta, sign)) != MQT_RET_OK) {
			return ret;
		}
		nunits = ((MqtUdtaSigEnt *)ent)->NumberOfEntries;
		for (i = 0; i < nunits; i++) {
			schp = mqtNewAtomPackage(MQT_TYPE_SCHP, sign);
			if (schp == NULL) {
				return MQT_RET_MALLOC_FAILED;
			}
			if ((ret = mqtAddAtomPackageToTree(sign, schp)) != MQT_RET_OK) {
				return ret;
			}

			{
				u_int32_t atype = MQT_TYPE_STYP;
				MqtSigSchmAtom *styp;

				ap = mqtNewAtomPackage(atype, schp);
				if (ap == NULL) {
					return MQT_RET_MALLOC_FAILED;
				}
				if ((ret = mqtAddAtomPackageToTree(schp, ap)) != MQT_RET_OK) {
					return ret;
				}
				styp = (MqtSigSchmAtom *)ap->atom;
				styp->size = sizeof(MqtSigSchmAtom);
				styp->type = atype;
				styp->Version = 0;
				mqtSetFlags(styp->Flags, 0, 0, 0);
				styp->SigSchmType = MQT_SCHEME_OMGT;
			}

			{
				u_int32_t atype = MQT_TYPE_TRGT;
				MqtSigTargetAtom *trgt;
				u_int32_t ntargets;
				u_int32_t j;

				ap = mqtNewAtomPackage(atype, schp);
				if (ap == NULL) {
					return MQT_RET_MALLOC_FAILED;
				}
				if ((ret = mqtAddAtomPackageToTree(schp, ap)) != MQT_RET_OK) {
					return ret;
				}
				trgt = (MqtSigTargetAtom *)ap->atom;
				ntargets = ((MqtUdtaSigEnt *)ent)->entity[i].NumberOfTargets;
				trgt->size = ntargets * sizeof(u_int32_t) + 16;
				trgt->type = atype;
				trgt->Version = 0;
				mqtSetFlags(trgt->Flags, 0, 0, 0);
				trgt->TargetSubtype = MQT_TYPE_UDTA;
				trgt->TargetEntryList = malloc(ntargets * sizeof(u_int32_t));
				if (trgt->TargetEntryList == NULL) {
					return MQT_RET_MALLOC_FAILED;
				}
				for (j = 0; j < ntargets; j++) {
					trgt->TargetEntryList[j] = ((MqtUdtaSigEnt *)ent)->entity[i].TargetList[j];
				}
			}

			{
				u_int32_t atype = MQT_TYPE_SGNR;
				MqtSignerAtom *sgnr;

				ap = mqtNewAtomPackage(atype, schp);
				if (ap == NULL) {
					return MQT_RET_MALLOC_FAILED;
				}
				if ((ret = mqtAddAtomPackageToTree(schp, ap)) != MQT_RET_OK) {
					return ret;
				}
				sgnr = (MqtSignerAtom *)ap->atom;
				sgnr->size = sizeof(MqtSignerAtom);
				sgnr->type = atype;
				sgnr->Version = 0;
				mqtSetFlags(sgnr->Flags, 0, 0, 0);
				bytencpy(sgnr->Data, ((MqtUdtaSigEnt *)ent)->entity[i].EntityId, 8);
			}

			{
				MqtAtomPackage *sigs;
				u_int32_t nsigs;
				u_int32_t j;

				sigs = mqtNewAtomPackage(MQT_TYPE_SIGS, schp);
				if (sigs == NULL) {
					return MQT_RET_MALLOC_FAILED;
				}
				if ((ret = mqtAddAtomPackageToTree(schp, sigs)) != MQT_RET_OK) {
					return ret;
				}
				nsigs = ((MqtUdtaSigEnt *)ent)->entity[i].NumberOfSigEnt;
				for (j = 0; j < nsigs; j++) {
					u_int32_t atype = MQT_TYPE_DSIG;
					MqtDigitSigAtom *dsig;
					u_int32_t len;

					ap = mqtNewAtomPackage(atype, sigs);
					if (ap == NULL) {
						return MQT_RET_MALLOC_FAILED;
					}
					if ((ret = mqtAddAtomPackageToTree(sigs, ap)) != MQT_RET_OK) {
						return ret;
					}
					dsig = (MqtDigitSigAtom *)ap->atom;
					len = ((MqtUdtaSigEnt *)ent)->entity[i].sig[j].size - 8;
					dsig->size = ((MqtUdtaSigEnt *)ent)->entity[i].sig[j].size + 8;
					dsig->type = atype;
					dsig->Version = 0;
					mqtSetFlags(dsig->Flags, 0, 0, 0);
					dsig->AlgorithmID = ((MqtUdtaSigEnt *)ent)->entity[i].sig[j].AlgoId;
					dsig->SigData = malloc(len);
					if (dsig->SigData == NULL) {
						return MQT_RET_MALLOC_FAILED;
					}
					bytencpy(dsig->SigData, ((MqtUdtaSigEnt *)ent)->entity[i].sig[j].sigdata, len);
				}
			}
		}
	} else if (type == MQT_TYPE_TKPT) {
		MqtAtomPackage *mqds;

		mqds = mqtNewAtomPackage(MQT_TYPE_MQDS, udta);
		if (mqds == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
		if ((ret = mqtAddAtomPackageToTree(udta, mqds)) != MQT_RET_OK) {
			return ret;
		}
		ap = mqtNewAtomPackage(MQT_TYPE_TKPT, mqds);
		if (ap == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
		if ((ret = mqtAddAtomPackageToTree(mqds, ap)) != MQT_RET_OK) {
			return ret;
		}
	} else {
		dmsg("ERROR:mqtAddUserDataEnt:malformed atom type.\n");
		return MQT_RET_MALFORMED_ATOM_TYPE;
	}

	if (mqtIsTextUserDataType(type)) {
		MqtUdtaTxtEnt *txt;
		u_int32_t i;

		txt = (MqtUdtaTxtEnt *)ap->atom;
		txt->size = ((MqtUdtaTxtEnt *)ent)->size;
		txt->type = ((MqtUdtaTxtEnt *)ent)->type;
		txt->NumberOfEntries = ((MqtUdtaTxtEnt *)ent)->NumberOfEntries;
		txt->unit = malloc(txt->NumberOfEntries * sizeof(MqtUdtaTxtEntUnit));
		if (txt->unit == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
		for (i = 0; i < txt->NumberOfEntries; i++) {
			txt->unit[i].len = ((MqtUdtaTxtEnt *)ent)->unit[i].len;
			txt->unit[i].lang = ((MqtUdtaTxtEnt *)ent)->unit[i].lang;
			txt->unit[i].data = malloc(txt->unit[i].len);
			if (txt->unit[i].data == NULL) {
				return MQT_RET_MALLOC_FAILED;
			}
			bytencpy(txt->unit[i].data, ((MqtUdtaTxtEnt *)ent)->unit[i].data, txt->unit[i].len);
		}
	} else if (type == MQT_TYPE_CDUR) {
		MqtUdtaContDurEnt *cdur;

		cdur = (MqtUdtaContDurEnt *)ap->atom;
		cdur->size = ((MqtUdtaContDurEnt *)ent)->size;
		cdur->type = ((MqtUdtaContDurEnt *)ent)->type;
		cdur->ContentDuration = ((MqtUdtaContDurEnt *)ent)->ContentDuration;
	} else if (type == MQT_TYPE_SIGN) {
		/* the atoms of the signatures are set above */
	} else if (type == MQT_TYPE_TKPT) {
		MqtTrackPropertyAtom *tkpt;

		tkpt = (MqtTrackPropertyAtom *)ap->atom;
		tkpt->size = ((MqtTrackPropertyAtom *)ent)->size;
		tkpt->type = ((MqtTrackPropertyAtom *)ent)->type;
		tkpt->Version = ((MqtTrackPropertyAtom *)ent)->Version;
		bytencpy(tkpt->Flags, ((MqtTrackPropertyAtom *)ent)->Flags, 3);
		tkpt->PresentationType = ((MqtTrackPropertyAtom *)ent)->PresentationType;
		tkpt->Priority = ((MqtTrackPropertyAtom *)ent)->Priority;
	}
	return MQT_RET_OK;
}

/* Returns in *size_p the size of the user data udta. */
mqt_ret_t mqtGetUserDataSize(MqtAtomPackage *udta, u_int32_t *size_p)
{
	mqt_ret_t ret;

	ret = mqtApplyFuncToTree(udta, NULL, MQT_EXEC_CALC_SIZE, MQT_ORDER_POST);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	*size_p = udta->atom->size;
	return MQT_RET_OK;
}

/* Writes the user data udta to buf. */
mqt_ret_t mqtGetUserData(MqtAtomPackage *udta, u_char *buf)
{
	MqtExecArgs args;

	args.fd = 0;
	args.buf = buf;
	return mqtApplyFuncToTree(udta, &args, MQT_EXEC_WRITE, MQT_ORDER_PRE);
}

static void mqtSetDefaultFileTypeCompAtom(MqtFileTypeCompAtom *ftyp)
{
	ftyp->size = sizeof(MqtFileTypeCompAtom);
	ftyp->type = MQT_TYPE_FTYP;
	ftyp->MajorBrand = MQT_BRAND_MQT;
	ftyp->MinorVersion = 0x00470001;
	ftyp->CompatibleBrand1 = MQT_BRAND_MQT;
	ftyp->CompatibleBrand2 = MQT_BRAND_QT;
}

/* Writes the default file type atom to buf. */
static mqt_ret_t mqtGetDefaultFileTypeCompAtom(u_char *buf)
{
	MqtAtomPackage *ap;
	u_char *p;
	mqt_ret_t ret;

	ap = mqtNewAtomPackage(MQT_TYPE_FTYP, NULL);
	if (ap == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	mqtSetDefaultFileTypeCompAtom((MqtFileTypeCompAtom *)ap->atom);
	ap->calc_size(ap);
	p = buf;
	ret = ap->write(0, &p, ap->atom);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	mqtDelAtomPackage(ap);
	return MQT_RET_OK;
}

/* Sets the profile atom prfl, whose one entry is allocated: the default profile ID of the file. */
static void mqtSetDefaultProfileAtom(MqtProfileAtom *prfl)
{
	prfl->size = MQT_PRFL_SIZE;
	prfl->type = MQT_TYPE_PRFL;
	prfl->Version = 0;
	mqtSetFlags(prfl->Flags, 0, 0, 0);
	prfl->FeatureRecordCount = 1;
	prfl->FeatureRecordList->TrackID = 0;
	prfl->FeatureRecordList->SubPartID = MQT_BRAND_MQT;
	prfl->FeatureRecordList->Feature = MQT_FEATURE_PRID;
	prfl->FeatureRecordList->Value = MQT_PRID_DEFAULT;
}

/* Writes the default profile atom to buf. */
static mqt_ret_t mqtGetDefaultProfileAtom(u_char *buf)
{
	MqtAtomPackage *ap;
	MqtProfileAtom *prfl;
	u_char *p;
	mqt_ret_t ret;

	ap = mqtNewAtomPackage(MQT_TYPE_PRFL, NULL);
	if (ap == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	prfl = (MqtProfileAtom *)ap->atom;
	prfl->FeatureRecordList = malloc(sizeof(FeatureRecord));
	if (prfl->FeatureRecordList == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	mqtSetDefaultProfileAtom(prfl);
	p = buf;
	ret = ap->write(0, &p, ap->atom);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	mqtDelAtomPackage(ap);
	return MQT_RET_OK;
}

/*
 * Copies the media data of media chunk by chunk from enc_fd to mqt_fd at *offset_p and sets the offset of each
 * chunk; *offset_p is left at the end of the data written.
 */
static mqt_ret_t mqtFWriteMediaData(int enc_fd, int mqt_fd, MqtAtomPackage *media, off_t *offset_p)
{
	MqtAtomPackage *ap;
	u_int32_t size;
	MqtChunkOffsetAtom *stco;
	MqtSampleSizeAtom *stsz;
	u_char *buf;
	u_int32_t i;
	int n;
	mqt_ret_t ret;

	lseek(enc_fd, 0, SEEK_SET);
	if (lseek(mqt_fd, *offset_p, SEEK_SET) < 0) {
		return MQT_RET_FILE_SEEK_ERR;
	}
	ret = mqtFindAtomPackageByPath(media, "minf/stbl/stco;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	stco = (MqtChunkOffsetAtom *)ap->atom;
	ret = mqtFindAtomPackageByPath(media, "minf/stbl/stsz;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	stsz = (MqtSampleSizeAtom *)ap->atom;
	ret = mqtFindAtomPackageByPath(media, "minf/stbl/stsc;", &ap);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	buf = malloc(mqtGetMaxChunkSize((MqtSampleToChunkAtom *)ap->atom, stsz, stco));
	if (buf == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	for (i = 0; i < stco->NumberOfEntries; i++) {
		ret = mqtGetChunkSize(media, i, &size);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		n = mqtRead(enc_fd, buf, size);
		*offset_p = lseek(mqt_fd, 0, SEEK_CUR);
		ret = mqtSetChunkOffset(media, i, *offset_p);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		write(mqt_fd, buf, n);
	}
	*offset_p = lseek(mqt_fd, 0, SEEK_CUR);
	free(buf);
	return MQT_RET_OK;
}

/* Sets the movie header at a time scale of 600. */
static mqt_ret_t mqtSetDefaultMovieResourceParams(MqtAtomPackage *movie)
{
	MqtMovieResourceParams params;

	/* NOTE: bug: the creation and modification times are not set */
	params.TimeScale = 600;
	return mqtSetMovieResourceParams(movie, &params);
}

/* Sets the header of the first track, at full volume. */
static mqt_ret_t mqtSetDefaultTrackParams(MqtAtomPackage *track)
{
	MqtTrackParams params;

	/* NOTE: bug: the flags and the creation and modification times are not set */
	params.TrackID = 1;
	params.Volume = 0x100;
	params.TrackWidth = 0;
	params.TrackHeight = 0;
	params.Reserved[0] = 0;
	params.Reserved[1] = 0;
	params.Reserved[2] = 0;
	params.Reserved[3] = 0;
	return mqtSetTrackParams(track, &params);
}

/* Sets the header and handlers of a sound media at 44.1 kHz. */
static mqt_ret_t mqtSetDefaultMediaParams(MqtAtomPackage *media)
{
	MqtMediaParams params;
	char media_handler_name[] = "Sound Media Handler";
	char data_handler_name[] = "URL Data Handler";

	/* NOTE: bug: the creation and modification times are not set */
	params.MediaType = MQT_MEDIA_TYPE_SOUN;
	params.TimeScale = MQT_SAMPLING_RATE;
	params.MediaHandlerSubType = MQT_TYPE_SOUN;
	params.MediaHandlerName = media_handler_name;
	params.DataHandlerSubType = MQT_TYPE_URL;
	params.DataHandlerName = data_handler_name;
	return mqtSetMediaParams(media, &params);
}

/* Sets the sound description desc of protected ATRAC3 data: stereo, 16 bits at 44.1 kHz, with stsd. */
static mqt_ret_t mqtSetDefaultSounParams(MqtSampleDescriptionTable *desc, mqt_stsd_t *stsd)
{
	MqtSoundParams params;

	params.dataFormat = MQT_TYPE_DRMA;
	params.numChannels = 2;
	params.sampleSize = 16;
	mqtSetFixed(MQT_SAMPLING_RATE, 0, &params.sampleRate);
	params.samplesPerPacket = MQT_AT3_SAMPLES_PER_SU;
	params.bytesPerPacket = 0;
	params.bytesPerFrame = 0;
	params.bytesPerSample = 2;
	return mqtSetSampleDescATR3(desc, &params, stsd);
}

/*
 * Makes the MQT file mqt_fd of the ATRAC3 data in enc_fd, of the mode and bit rate of stsd: the movie resource of a
 * sound track with the sample description stsd, then the media data atom with the data.
 */
mqt_ret_t mqtConvEncAt3ToMqt(int enc_fd, mqt_stsd_t *stsd, int mqt_fd)
{
	Atr3Inf inf;
	MqtMediaDataSet set;
	u_int32_t movie_size;
	off_t offset;
	off_t mdat;
	MqtAtomPackage *movie;
	MqtAtomPackage *track;
	MqtAtomPackage *media;
	MqtSampleDescriptionTable *desc;
	u_int32_t nsamples;
	u_int32_t i;
	u_int32_t flags;
	u_char *buf;
	mqt_ret_t ret;

	if (stsd == NULL) {
		return MQT_RET_MALFORMED_INPUT;
	}
	movie = mqtNewMovieResource(NULL);
	if (movie == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	ret = mqtSetDefaultMovieResourceParams(movie);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	track = mqtNewTrack(movie, NULL);
	if (track == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	ret = mqtSetDefaultTrackParams(track);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	media = mqtNewMedia(track, MQT_MEDIA_TYPE_SOUN);
	if (media == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	ret = mqtSetDefaultMediaParams(media);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	desc = mqtNewSampleDescATR3(media, NULL);
	if (desc == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	ret = mqtSetDefaultSounParams(desc, stsd);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtBeginMediaDataSet(media, &set, 0);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	/* NOTE: bug: a mono track (bit 0 clear) leaves the mode unset */
	if (stsd->at3_mode & 1) {
		if (stsd->at3_mode & 2) {
			inf.mode = 2;
		} else {
			inf.mode = 3;
		}
	}
	ret = mqtGetAtr3Inf(inf.mode, stsd->bitrate / 1000, &inf);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	offset = lseek(enc_fd, 0, SEEK_END);
	nsamples = offset / inf.bytesPerSU;
	for (i = 0; i < nsamples; i++) {
		if (mqtIsAtr3LastSampleInChunk(i + 1, &inf) || i == nsamples - 1) {
			flags = MQT_SAMPLE_LAST_IN_CHUNK;
		} else {
			flags = 0;
		}
		ret = mqtAddMediaSample(&set, i + 1, inf.bytesPerSU, MQT_AT3_SAMPLES_PER_SU, 1, flags);
		if (ret != MQT_RET_OK) {
			return ret;
		}
	}
	ret = mqtEndMediaDataSet(media, &set, 0);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtGetMovieResourceSize(movie, &movie_size);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	/* the media data atom follows the movie resource, written last */
	mdat = movie_size;
	lseek(mqt_fd, mdat, SEEK_SET);
	mqtWriteUInt32(mqt_fd, NULL, 0);
	mqtWriteUInt32(mqt_fd, NULL, MQT_TYPE_MDAT);
	offset = lseek(mqt_fd, 0, SEEK_CUR);
	ret = mqtFWriteMediaData(enc_fd, mqt_fd, media, &offset);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	lseek(mqt_fd, mdat, SEEK_SET);
	mqtWriteUInt32(mqt_fd, NULL, offset - mdat);
	lseek(mqt_fd, 0, SEEK_SET);
	buf = malloc(movie_size);
	if (buf == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	ret = mqtGetMovieResource(movie, buf);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	write(mqt_fd, buf, movie_size);
	free(buf);
	ret = mqtDisposeMovieResource(movie);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	return MQT_RET_OK;
}

/* Sets the pixel aspect ratio extension of a video sample description. */
static void mqtSetPixAspRatioAtom(MqtPixAspRatioAtom *atom, u_int32_t h_spacing, u_int32_t v_spacing)
{
	atom->size = sizeof(MqtPixAspRatioAtom);
	atom->type = MQT_TYPE_PASP;
	atom->hSpacing = h_spacing;
	atom->vSpacing = v_spacing;
}
