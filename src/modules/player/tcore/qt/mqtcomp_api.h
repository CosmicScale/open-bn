/*
 * The composer API of the QT library: the movie resource of an MQT file built as an atom tree, with its tracks,
 * media, sample descriptions, sample tables and user data, written to a buffer.
 */
#ifndef MQTCOMP_API_H
#define MQTCOMP_API_H

#include <sys/types.h>

#include "mqt_compose.h"
#include "mqt_parse.h"
#include "mqtinf_c.h"
#include "mqtext_comp/mqtext_c.h"

/* The media types of mqtNewMedia() and of the media parameters. */
#define MQT_MEDIA_TYPE_VIDE 1
#define MQT_MEDIA_TYPE_SOUN 2
#define MQT_MEDIA_TYPE_TEXT 3

/* The sampling rate of an MQT sound track, also the time scale of its movie and media. */
#define MQT_SAMPLING_RATE 44100

/* The flag of mqtAddMediaSample() that says the sample is the last one of its chunk. */
#define MQT_SAMPLE_LAST_IN_CHUNK 0x1

/* The parameters of the movie header. */
typedef struct {
	/* 0x00 */ u_int32_t CreationTime;
	/* 0x04 */ u_int32_t ModificationTime;
	/* 0x08 */ u_int32_t TimeScale;
	/* 0x0C */ u_int32_t Duration; /* unused, but part of the layout */
} /* size = 0x10 */ MqtMovieResourceParams;

/* The parameters of the track header. */
typedef struct {
	/* 0x00 */ u_int8_t Flags[3];
	/* 0x04 */ u_int32_t CreationTime;
	/* 0x08 */ u_int32_t ModificationTime;
	/* 0x0C */ u_int32_t TrackID;
	/* 0x10 */ u_int16_t Volume;
	/* 0x14 */ fixed_t TrackWidth;
	/* 0x18 */ fixed_t TrackHeight;
	/* 0x1C */ u_int32_t Reserved[4]; /* unused, but part of the layout */
} /* size = 0x2C */ MqtTrackParams;

/* The parameters of the media header and of its handlers. */
typedef struct {
	/* 0x00 */ u_int32_t MediaType; /* MQT_MEDIA_TYPE_* */
	/* 0x04 */ u_int32_t CreationTime;
	/* 0x08 */ u_int32_t ModificationTime;
	/* 0x0C */ u_int32_t TimeScale;
	/* 0x10 */ u_int32_t MediaHandlerSubType;
	/* 0x14 */ char *MediaHandlerName;
	/* 0x18 */ u_int32_t DataHandlerSubType; /* unused, but part of the layout */
	/* 0x1C */ char *DataHandlerName; /* unused, but part of the layout */
} /* size = 0x20 */ MqtMediaParams;

/* The parameters of an ATRAC3 sound description. */
typedef struct {
	/* 0x00 */ u_int32_t dataFormat;
	/* 0x04 */ u_int16_t numChannels;
	/* 0x06 */ u_int16_t sampleSize;
	/* 0x08 */ fixed_t sampleRate;
	/* 0x0C */ u_int32_t samplesPerPacket;
	/* 0x10 */ u_int32_t bytesPerPacket;
	/* 0x14 */ u_int32_t bytesPerFrame;
	/* 0x18 */ u_int32_t bytesPerSample;
} /* size = 0x1C */ MqtSoundParams;

/* The parameters of an MPEG-4 or JPEG video sample description. */
typedef struct {
	/* 0x00 */ u_int32_t DataFormat;
	/* 0x04 */ u_int32_t Vendor;
	/* 0x08 */ u_int16_t Width;
	/* 0x0A */ u_int16_t Height;
	/* 0x0C */ fixed_t HorizontalResolution;
	/* 0x10 */ fixed_t VerticalResolution;
	/* 0x14 */ char *CompressorName;
} /* size = 0x18 */ MqtVideoDescParams;

/* The parameters of a text sample description. */
typedef struct {
	/* 0x00 */ u_int32_t DataFormat;
	/* 0x04 */ u_int32_t DisplayFlags;
	/* 0x08 */ u_int32_t TextJustification;
	/* 0x0C */ MqtOpColor BGColor;
	/* 0x12 */ MqtOpColor FGColor;
} /* size = 0x18 */ MqtTextParams;

/* The sample tables of a media while its samples are added. */
typedef struct {
	/* 0x00 */ u_int32_t HandlerType;
	/* 0x04 */ u_int32_t DataFormat; /* of the first sample description */
	/* 0x08 */ u_int32_t NumberOfSamples; /* in the chunk being filled */
	/* 0x0C */ u_int32_t NumberOfChunks;
	/* 0x10 */ MqtTimeToSampleAtom *stts;
	/* 0x14 */ u_int32_t Reserved1; /* unused, but part of the layout */
	/* 0x18 */ MqtSampleToChunkAtom *stsc;
	/* 0x1C */ MqtSampleSizeAtom *stsz;
	/* 0x20 */ MqtChunkOffsetAtom *stco;
	/* 0x24 */ u_int32_t Reserved2[3]; /* unused, but part of the layout */
} /* size = 0x30 */ MqtMediaDataSet;

MqtAtomPackage *mqtNewMovieResource(MqtAtomPackage *parent);
mqt_ret_t mqtDisposeMovieResource(MqtAtomPackage *movie);
mqt_ret_t mqtSetMovieResourceParams(MqtAtomPackage *movie, MqtMovieResourceParams *params);
MqtAtomPackage *mqtNewTrack(MqtAtomPackage *movie, MqtAtomPackage *ref);
mqt_ret_t mqtDisposeTrack(MqtAtomPackage *track);
mqt_ret_t mqtSetTrackParams(MqtAtomPackage *track, MqtTrackParams *params);
MqtAtomPackage *mqtNewMedia(MqtAtomPackage *track, u_int32_t media_type);
mqt_ret_t mqtDisposeMedia(MqtAtomPackage *media);
mqt_ret_t mqtSetMediaParams(MqtAtomPackage *media, MqtMediaParams *params);
MqtSampleDescriptionTable *mqtNewSampleDescATR3(MqtAtomPackage *media, MqtAtomPackage *ref);
void mqtDisposeSampleDescATR3(MqtSampleDescriptionTable *desc);
mqt_ret_t mqtSetSampleDescATR3(MqtSampleDescriptionTable *desc, MqtSoundParams *params, mqt_stsd_t *stsd);
MqtSampleDescriptionTable *mqtNewSampleDescMP4V(MqtAtomPackage *media, MqtAtomPackage *ref);
void mqtDisposeSampleDescMP4V(MqtSampleDescriptionTable *desc);
mqt_ret_t mqtSetSampleDescMP4V(MqtSampleDescriptionTable *desc, MqtVideoDescParams *params, mqt_stsd_t *stsd);
MqtSampleDescriptionTable *mqtNewSampleDescText(MqtAtomPackage *media, MqtAtomPackage *ref);
void mqtDisposeSampleDescText(MqtSampleDescriptionTable *desc);
mqt_ret_t mqtSetSampleDescText(MqtSampleDescriptionTable *desc, MqtTextParams *params);
mqt_ret_t mqtBeginMediaDataSet(MqtAtomPackage *media, MqtMediaDataSet *set, u_int32_t flags);
mqt_ret_t mqtAddMediaSample(MqtMediaDataSet *set, u_int32_t sample_no, u_int32_t sample_size, u_int32_t sample_duration,
    u_int32_t sd_id, u_int32_t flags);
mqt_ret_t mqtEndMediaDataSet(MqtAtomPackage *media, MqtMediaDataSet *set, u_int32_t flags);
mqt_ret_t mqtGetChunkSize(MqtAtomPackage *media, u_int32_t chunk_no, u_int32_t *size_p);
mqt_ret_t mqtSetChunkOffset(MqtAtomPackage *media, u_int32_t chunk_no, u_int32_t offset);
mqt_ret_t mqtCompleteMovieResource(MqtAtomPackage *movie);
mqt_ret_t mqtGetMovieResourceSize(MqtAtomPackage *movie, u_int32_t *size_p);
mqt_ret_t mqtGetMovieResource(MqtAtomPackage *movie, u_char *buf);
mqt_ret_t mqtAddExtAtom(MqtAtomPackage *parent, MqtBaseAtom *atom);
MqtAtomPackage *mqtNewUserData(MqtAtomPackage *parent);
mqt_ret_t mqtAddUserDataEnt(MqtAtomPackage *udta, void *ent);
mqt_ret_t mqtGetUserDataSize(MqtAtomPackage *udta, u_int32_t *size_p);
mqt_ret_t mqtGetUserData(MqtAtomPackage *udta, u_char *buf);
mqt_ret_t mqtConvEncAt3ToMqt(int enc_fd, mqt_stsd_t *stsd, int mqt_fd);

#endif /* MQTCOMP_API_H */
