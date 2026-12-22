/*
 * The atoms of the QT library: every atom of an MQT file and the user data entries, sample descriptions and tables
 * they hold, as the parser reads them into memory and the composer writes them out.
 */
#ifndef MQTINF_H
#define MQTINF_H

#include <sys/types.h>

#include "mqt_types.h"

/* The header of an atom, as read from the file. */
typedef struct _MqtBaseAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
} /* size = 0x8 */ MqtBaseAtom;

/* An entry of the profile atom ("prfl"): the value of a feature of a part of the file. */
typedef struct _FeatureRecord {
	/* 0x00 */ u_int32_t TrackID;
	/* 0x04 */ u_int32_t SubPartID;
	/* 0x08 */ u_int32_t Feature;
	/* 0x0C */ u_int32_t Value;
} /* size = 0x10 */ FeatureRecord;

/* The profile atom ("prfl"). */
typedef struct _MqtProfileAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int32_t FeatureRecordCount;
	/* 0x10 */ FeatureRecord *FeatureRecordList;
} /* size = 0x14 */ MqtProfileAtom;

/* The file type compatibility atom ("ftyp"). */
typedef struct _MqtFileTypeCompAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int32_t MajorBrand;
	/* 0x0C */ u_int32_t MinorVersion;
	/* 0x10 */ u_int32_t CompatibleBrand1;
	/* 0x14 */ u_int32_t CompatibleBrand2;
} /* size = 0x18 */ MqtFileTypeCompAtom;

/* The signature algorithms of the certificate and signature atoms. */
enum sig_algo_id {
	SIG_ALGO_ID_ECDSA = 1
};

/* One algorithm entry of an entity of the signature atom: its data, padded to 4 bytes. */
typedef struct _MqtSigEnt {
	/* 0x00 */ u_int32_t size; /* the data and the two fields before it */
	/* 0x04 */ u_int32_t AlgorithmID;
	/* 0x08 */ u_int8_t *data;
} /* size = 0xC */ MqtSigEnt;

/* One entity of the signature atom. */
typedef struct _MqtEntitySig {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int8_t EntityId[8];
	/* 0x0C */ u_int32_t NumberOfEntries;
	/* 0x10 */ MqtSigEnt *MqtSigEntList;
} /* size = 0x14 */ MqtEntitySig;

/* The signature atom ("csig"). */
typedef struct _MqtSigAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int32_t NumberOfEntries;
	/* 0x10 */ MqtEntitySig *MqtEntitySigList;
} /* size = 0x14 */ MqtSigAtom;

/* One algorithm entry of an entity of the certificate atom: its data, padded to 4 bytes. */
typedef struct _MqtCertEnt {
	/* 0x00 */ u_int32_t size; /* the data and the two fields before it */
	/* 0x04 */ u_int32_t AlgorithmID;
	/* 0x08 */ u_int8_t *data;
} /* size = 0xC */ MqtCertEnt;

/* One entity of the certificate atom. */
typedef struct _MqtEntityCert {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int8_t EntityId[8];
	/* 0x0C */ u_int32_t NumberOfEntries;
	/* 0x10 */ MqtCertEnt *MqtCertEntList;
} /* size = 0x14 */ MqtEntityCert;

/* The certificate atom ("cert"). */
typedef struct _MqtCertAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int32_t NumberOfEntries;
	/* 0x10 */ MqtEntityCert *MqtEntityCertList;
} /* size = 0x14 */ MqtCertAtom;

/* The attribute atom ("catb"), with its entries: an URL or up to 128 bytes of data. */
typedef struct _MqtUrlAttrEnt {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_char *url;
} /* size = 0xC */ MqtUrlAttrEnt;

typedef struct _MqtBaseAttrEnt {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int8_t data[128];
} /* size = 0x88 */ MqtBaseAttrEnt;

typedef union _MqtAttrEnt {
	MqtUrlAttrEnt turl;
	MqtBaseAttrEnt base;
} /* size = 0x88 */ MqtAttrEnt;

typedef struct _MqtAttributeAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int32_t NumberOfEntries;
	/* 0x0C */ MqtAttrEnt *AttrList;
} /* size = 0x10 */ MqtAttributeAtom;

/* One signature entry of an "ekbl" atom. */
typedef struct _EKBSigEnt {
	/* 0x00 */ u_int32_t EntrySize; /* the signature and the two fields before it */
	/* 0x04 */ u_int32_t AlgoID;
	/* 0x08 */ u_int8_t *SigData;
} /* size = 0xC */ EKBSigEnt;

/* An "ekbl" atom, with its parts in memory of their own. */
typedef struct _MqtEKBAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int32_t EKBVersion;
	/* 0x10 */ u_int32_t TagSize;
	/* 0x14 */ u_int32_t KeySize;
	/* 0x18 */ u_int32_t SigSize;
	/* 0x1C */ u_int8_t VersionCheckValue[24];
	/* 0x34 */ u_int8_t *tag;
	/* 0x38 */ u_int8_t *key;
	/* 0x3C */ u_int32_t NumberOfSigEnt;
	/* 0x40 */ EKBSigEnt *SigEntList;
} /* size = 0x44 */ MqtEKBAtom;

/* The algorithms of the key data atom: the encryption of the content key and of the data. */
enum {
	KEY_ENC_ALGO_ID_NO_CKEY = 0,
	KEY_ENC_ALGO_ID_3DES_CBC = 1,
	KEY_ENC_ALGO_ID_AES_CBC = 2
};

enum {
	DATA_ENC_ALGO_ID_NO_ENC = 0,
	DATA_ENC_ALGO_ID_DES_CBC_56 = 1,
	DATA_ENC_ALGO_ID_DES_ECB_56 = 2,
	DATA_ENC_ALGO_ID_AES_CBC_128 = 3,
	DATA_ENC_ALGO_ID_AES_ECB_128 = 4
};

/*
 * The key data atom ("ckdt"): the encrypted content key and the initialization vector, as long as the data
 * encryption algorithm needs them.
 */
typedef struct _MqtKeyDataAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int32_t DataEncAlgoID;
	/* 0x10 */ u_int32_t KeyEncAlgoID;
	/* 0x14 */ u_int8_t EncContKey[16];
	/* 0x24 */ u_int8_t iv[8];
} /* size = 0x2C */ MqtKeyDataAtom;

/* The scheme type atom ("schm"); the component location is there only with MQT_SCHM_FLAG_LOCATION. */
#define MQT_SCHM_FLAG_LOCATION 1

typedef struct _MqtSchemeTypeAtom {
	/* 0x000 */ u_int32_t size;
	/* 0x004 */ u_int32_t type;
	/* 0x008 */ u_int8_t Version;
	/* 0x009 */ u_int8_t Flags[3];
	/* 0x00C */ u_int32_t SchemeType;
	/* 0x010 */ u_int16_t SchemeVersion;
	/* 0x012 */ u_char ComponentLocation[2048];
} /* size = 0x814 */ MqtSchemeTypeAtom;

/* The security scheme information atom ("schi"). */
typedef struct _MqtSecSchmInfoAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ MqtKeyDataAtom ckdt;
	/* 0x34 */ MqtEKBAtom tekb;
	/* 0x78 */ MqtAttributeAtom catb;
	/* 0x88 */ MqtCertAtom cert;
	/* 0x9C */ MqtSigAtom csig;
} /* size = 0xB0 */ MqtSecSchmInfoAtom;

/* The security information description atom ("sinf"). */
typedef struct _MqtSecInfoDescAtom {
	/* 0x000 */ u_int32_t size;
	/* 0x004 */ u_int32_t type;
	/* 0x008 */ MqtSchemeTypeAtom schm;
	/* 0x81C */ MqtSecSchmInfoAtom schi;
} /* size = 0x8CC */ MqtSecInfoDescAtom;

/* The stream description atom ("strd"). */
typedef struct _MqtStreamDescAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int8_t AtracMode;
	/* 0x0D */ u_int8_t Reserved[3];
	/* 0x10 */ u_int32_t BitRate;
} /* size = 0x14 */ MqtStreamDescAtom;

/* The elementary stream description atom ("esds"): only its header. */
typedef struct _MqtESDescAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
} /* size = 0x8 */ MqtESDescAtom;

/* The stream type atom: the data format of a stream. */
typedef struct _MqtStreamTypeAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int32_t DataFormat;
} /* size = 0x10 */ MqtStreamTypeAtom;

/* The audio format atom ("frma"). */
typedef struct _MqtAudioFormatAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int32_t format;
} /* size = 0xC */ MqtAudioFormatAtom;

/* The terminator atom of the decompression parameters: a header of type 0. */
typedef struct _MqtAudioTerminatorAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
} /* size = 0x8 */ MqtAudioTerminatorAtom;

/* The decompression parameters atom ("wave"); the security information is there only for a protected track. */
typedef struct _MqtDecompParamsAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ MqtAudioFormatAtom frma;
	/* 0x14 */ MqtStreamDescAtom strd;
	/* 0x28 */ MqtSecInfoDescAtom *sinf;
	/* 0x2C */ MqtAudioTerminatorAtom aterm;
} /* size = 0x34 */ MqtDecompParamsAtom;

/* The pixel aspect ratio extension of a video sample description ("pasp"). */
typedef struct _MqtPixAspRatioAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int32_t hSpacing;
	/* 0x0C */ u_int32_t vSpacing;
} /* size = 0x10 */ MqtPixAspRatioAtom;

/* An entry of the time-to-sample atom: a run of samples of the same duration. */
typedef struct _MqtTimeToSampleTable {
	/* 0x00 */ u_int32_t SampleCount;
	/* 0x04 */ u_int32_t SampleDuration;
} /* size = 0x8 */ MqtTimeToSampleTable;

/* The time-to-sample atom ("stts"). */
typedef struct _MqtTimeToSampleAtom {
	/* 0x00 */ u_int32_t AtomSize;
	/* 0x04 */ u_int32_t AtomType;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int32_t NumberOfEntries;
	/* 0x10 */ MqtTimeToSampleTable *TimeToSampleTable;
} /* size = 0x14 */ MqtTimeToSampleAtom;

/* The sync sample atom ("stss"): the numbers of the key samples. */
typedef struct _MqtSyncSampleAtom {
	/* 0x00 */ u_int32_t AtomSize;
	/* 0x04 */ u_int32_t AtomType;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int32_t NumberOfEntries;
	/* 0x10 */ u_int32_t *SyncSampleTable;
} /* size = 0x14 */ MqtSyncSampleAtom;

/* An extension of a sample description, by its type. */
typedef union _MqtSampleDescriptionExt {
	MqtBaseAtom base;
	MqtDecompParamsAtom wave;
	MqtAudioFormatAtom frma;
	MqtESDescAtom esds;
	MqtSecInfoDescAtom sinf;
	MqtPixAspRatioAtom pasp;
} /* size = 0x8CC */ MqtSampleDescriptionExt;

/* The sound description of a sound track. */
typedef struct _MqtSoundDescription {
	/* 0x00 */ u_int32_t descSize;
	/* 0x04 */ u_int32_t dataFormat;
	/* 0x08 */ u_int32_t resvd1;
	/* 0x0C */ u_int16_t resvd2;
	/* 0x0E */ u_int16_t dataRefIndex;
	/* 0x10 */ u_int16_t version;
	/* 0x12 */ u_int16_t revlevel;
	/* 0x14 */ u_int32_t vendor;
	/* 0x18 */ u_int16_t numChannels;
	/* 0x1A */ u_int16_t sampleSize;
	/* 0x1C */ u_int16_t compressionID;
	/* 0x1E */ u_int16_t packetSize;
	/* 0x20 */ fixed_t sampleRate;
} /* size = 0x24 */ MqtSoundDescription;

/* A sound description of version 1, with the packet parameters and the extensions. */
typedef struct _MqtSoundDescriptionV1 {
	/* 0x00 */ MqtSoundDescription desc;
	/* 0x24 */ u_int32_t samplesPerPacket;
	/* 0x28 */ u_int32_t bytesPerPacket;
	/* 0x2C */ u_int32_t bytesPerFrame;
	/* 0x30 */ u_int32_t bytesPerSample;
	/* 0x34 */ u_int32_t NumberOfExtEntries;
	/* 0x38 */ MqtSampleDescriptionExt *sdex;
} /* size = 0x3C */ MqtSoundDescriptionV1;

/* The common part of the sample descriptions. */
typedef struct _MqtSampleDescriptionHeader {
	/* 0x00 */ u_int32_t DescSize;
	/* 0x04 */ u_int32_t DataFormat;
	/* 0x08 */ u_int32_t Reserved1;
	/* 0x0C */ u_int16_t Reserved2;
	/* 0x0E */ u_int16_t DataRefIndex;
} /* size = 0x10 */ MqtSampleDescriptionHeader;

/* The sample description of a video track. */
typedef struct _MqtSampleDescriptionVIDE {
	/* 0x00 */ u_int32_t DescSize;
	/* 0x04 */ u_int32_t DataFormat;
	/* 0x08 */ u_int32_t Reserved1;
	/* 0x0C */ u_int16_t Reserved2;
	/* 0x0E */ u_int16_t DataRefIndex;
	/* 0x10 */ u_int16_t Version;
	/* 0x12 */ u_int16_t RevisionLevel;
	/* 0x14 */ u_int32_t Vendor;
	/* 0x18 */ u_int32_t TemporalQuality;
	/* 0x1C */ u_int32_t SpatialQuality;
	/* 0x20 */ u_int16_t Width;
	/* 0x22 */ u_int16_t Height;
	/* 0x24 */ fixed_t HorizontalResolution;
	/* 0x28 */ fixed_t VerticalResolution;
	/* 0x2C */ u_int32_t DataSize;
	/* 0x30 */ u_int16_t FrameCount;
	/* 0x32 */ str255_t CompressorName[32];
	/* 0x52 */ u_int16_t Depth;
	/* 0x54 */ int16_t ColorTableID;
	/* 0x56 */ u_int8_t padding[2];
	/* 0x58 */ u_int32_t NumberOfExtEntries;
	/* 0x5C */ MqtSampleDescriptionExt *sdex;
} /* size = 0x60 */ MqtSampleDescriptionVIDE;

/* The sample description of an ATRAC3 track has only the common part. */
typedef MqtSampleDescriptionHeader MqtSampleDescriptionATR3;

/* The sample description of a hint track. */
typedef struct _MqtHintSampleDescription {
	/* 0x00 */ u_int32_t DescSize;
	/* 0x04 */ u_int32_t DataFormat;
	/* 0x08 */ u_int8_t Reserved[6];
	/* 0x0E */ u_int16_t DataRefIndex;
	/* 0x10 */ u_int16_t Version;
	/* 0x12 */ u_int16_t LastCompatiVersion;
	/* 0x14 */ u_int32_t MaxPacketSize;
	/* 0x18 */ u_int32_t AddDataSize;
	/* 0x1C */ u_char *AddDataTable;
} /* size = 0x20 */ MqtHintSampleDescription;

/* A color of the video and text media. */
typedef struct _MqtOpColor {
	/* 0x00 */ u_int16_t r;
	/* 0x02 */ u_int16_t g;
	/* 0x04 */ u_int16_t b;
} /* size = 0x6 */ MqtOpColor;

typedef struct _MqtRect {
	/* 0x00 */ u_int16_t top;
	/* 0x02 */ u_int16_t left;
	/* 0x04 */ u_int16_t bottom;
	/* 0x06 */ u_int16_t right;
} /* size = 0x8 */ MqtRect;

typedef u_int8_t MqtStyleField;

typedef struct _MqtScrpSTElement {
	/* 0x00 */ u_int32_t ScrpStartChar;
	/* 0x04 */ u_int16_t ScrpHeight;
	/* 0x06 */ u_int16_t ScrpAscent;
	/* 0x08 */ u_int16_t ScrpFont;
	/* 0x0A */ MqtStyleField ScrpFace;
	/* 0x0B */ u_int8_t TxFlags;
	/* 0x0C */ u_int16_t ScrpSize;
	/* 0x0E */ MqtOpColor ScrpColor;
} /* size = 0x14 */ MqtScrpSTElement;

/* The sample description of a text track. */
typedef struct _MqtTextSampleDescription {
	/* 0x000 */ u_int32_t DescSize;
	/* 0x004 */ u_int32_t DataFormat;
	/* 0x008 */ u_int32_t Reserved1;
	/* 0x00C */ u_int16_t Reserved2;
	/* 0x00E */ u_int16_t DataRefIndex;
	/* 0x010 */ u_int32_t DisplayFlags;
	/* 0x014 */ u_int32_t TextJustification;
	/* 0x018 */ MqtOpColor BGColor;
	/* 0x01E */ MqtRect DefaultTextBox;
	/* 0x028 */ MqtScrpSTElement DefaultStyle;
	/* 0x03C */ str255_t DefaultFontName[256];
} /* size = 0x13C */ MqtTextSampleDescription;

/* One entry of a sample description atom, by the handler of the track. */
typedef union _MqtSampleDescriptionTable {
	MqtSampleDescriptionHeader sdh;
	MqtSampleDescriptionVIDE vide;
	MqtSoundDescriptionV1 sdv1;
	MqtHintSampleDescription hint;
	MqtTextSampleDescription text;
} /* size = 0x13C */ MqtSampleDescriptionTable;

/* The sample description atom ("stsd"). */
typedef struct _MqtSampleDescriptionAtom {
	/* 0x00 */ u_int32_t AtomSize;
	/* 0x04 */ u_int32_t AtomType;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int32_t NumberOfEntries;
	/* 0x10 */ MqtSampleDescriptionTable *SampleDescriptionTable;
} /* size = 0x14 */ MqtSampleDescriptionAtom;

/* The sample size atom ("stsz"): the size of every sample, or a table of sizes if SampleSize is 0. */
typedef struct _MqtSampleSizeAtom {
	/* 0x00 */ u_int32_t AtomSize;
	/* 0x04 */ u_int32_t AtomType;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int32_t SampleSize;
	/* 0x10 */ u_int32_t NumberOfEntries; /* the number of samples */
	/* 0x14 */ u_int32_t *SampleSizeTable;
} /* size = 0x18 */ MqtSampleSizeAtom;

/* The chunk offset atom ("stco"): the offset of every chunk in the file. */
typedef struct _MqtChunkOffsetAtom {
	/* 0x00 */ u_int32_t AtomSize;
	/* 0x04 */ u_int32_t AtomType;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int32_t NumberOfEntries;
	/* 0x10 */ u_int32_t *ChunkOffsetTable;
} /* size = 0x14 */ MqtChunkOffsetAtom;

/* An entry of the sample-to-chunk atom: from FirstChunk (counted from 1) on, the chunks hold SamplePerChunk. */
typedef struct _MqtSampleToChunkTable {
	/* 0x00 */ u_int32_t FirstChunk;
	/* 0x04 */ u_int32_t SamplePerChunk;
	/* 0x08 */ u_int32_t SampleDescriptionID;
} /* size = 0xC */ MqtSampleToChunkTable;

/* The sample-to-chunk atom ("stsc"). */
typedef struct _MqtSampleToChunkAtom {
	/* 0x00 */ u_int32_t AtomSize;
	/* 0x04 */ u_int32_t AtomType;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int32_t NumberOfEntries;
	/* 0x10 */ MqtSampleToChunkTable *SampleToChunkTable;
} /* size = 0x14 */ MqtSampleToChunkAtom;

/* The sample table atom ("stbl"). */
typedef struct _MqtSampleTableAtom {
	/* 0x00 */ u_int32_t AtomSize;
	/* 0x04 */ u_int32_t AtomType;
	/* 0x08 */ MqtSampleDescriptionAtom stsd;
	/* 0x1C */ MqtTimeToSampleAtom stts;
	/* 0x30 */ MqtSyncSampleAtom stss;
	/* 0x44 */ MqtSampleToChunkAtom stsc;
	/* 0x58 */ MqtSampleSizeAtom stsz;
	/* 0x70 */ MqtChunkOffsetAtom stco;
} /* size = 0x84 */ MqtSampleTableAtom;

/* An entry of the data reference atom, by its type: the header, an alias, a resource or an URL. */
typedef struct _MqtDataReferenceHeader {
	/* 0x00 */ u_int32_t Size;
	/* 0x04 */ u_int32_t Type;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
} /* size = 0xC */ MqtDataReferenceHeader;

typedef struct _MqtDataReferenceAlis {
	/* 0x00 */ u_int32_t Size;
	/* 0x04 */ u_int32_t Type;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
} /* size = 0xC */ MqtDataReferenceAlis;

typedef struct _MqtDataReferenceRsrc {
	/* 0x00 */ u_int32_t Size;
	/* 0x04 */ u_int32_t Type;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
} /* size = 0xC */ MqtDataReferenceRsrc;

typedef struct _MqtDataReferenceUrl {
	/* 0x00 */ u_int32_t Size;
	/* 0x04 */ u_int32_t Type;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
} /* size = 0xC */ MqtDataReferenceUrl;

typedef union _MqtDataReference {
	MqtDataReferenceHeader drh;
	MqtDataReferenceAlis alis;
	MqtDataReferenceRsrc rsrc;
	MqtDataReferenceUrl url;
} /* size = 0xC */ MqtDataReference;

/* The data reference atom ("dref"). */
typedef struct _MqtDataReferenceAtom {
	/* 0x00 */ u_int32_t AtomSize;
	/* 0x04 */ u_int32_t AtomType;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int32_t NumberOfEntries;
	/* 0x10 */ MqtDataReference *DataReference;
} /* size = 0x14 */ MqtDataReferenceAtom;

/* The data information atom ("dinf"). */
typedef struct _MqtDataInformationAtom {
	/* 0x00 */ u_int32_t AtomSize;
	/* 0x04 */ u_int32_t AtomType;
	/* 0x08 */ MqtDataReferenceAtom dref;
} /* size = 0x1C */ MqtDataInformationAtom;

/* The handler reference atom ("hdlr") of a media or of its data. */
typedef struct _MqtHandlerReferenceAtom {
	/* 0x000 */ u_int32_t AtomSize;
	/* 0x004 */ u_int32_t AtomType;
	/* 0x008 */ u_int8_t Version;
	/* 0x009 */ u_int8_t Flags[3];
	/* 0x00C */ u_int8_t ComponentType[4]; /* big-endian */
	/* 0x010 */ u_int8_t ComponentSubType[4]; /* big-endian */
	/* 0x014 */ u_int8_t ComponentManufacturer[4];
	/* 0x018 */ u_int32_t ComponentFlags;
	/* 0x01C */ u_int32_t ComponentFlagsMask;
	/* 0x020 */ str255_t ComponentName[256];
} /* size = 0x120 */ MqtHandlerReferenceAtom;

/* The sound media information header atom ("smhd"). */
typedef struct _MqtSoundMediaInformationHeaderAtom {
	/* 0x00 */ u_int32_t AtomSize;
	/* 0x04 */ u_int32_t AtomType;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int16_t Balance;
	/* 0x0E */ u_int8_t Reserved[2];
} /* size = 0x10 */ MqtSoundMediaInformationHeaderAtom;

/* The video media information header atom ("vmhd"). */
typedef struct _MqtVideoMediaInformationHeaderAtom {
	/* 0x00 */ u_int32_t AtomSize;
	/* 0x04 */ u_int32_t AtomType;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int16_t GraphicsMode;
	/* 0x0E */ MqtOpColor Opcolor;
} /* size = 0x14 */ MqtVideoMediaInformationHeaderAtom;

/* The base media information atom ("gmin") of a text media. */
typedef struct _MqtBaseMediaInfoAtom {
	/* 0x00 */ u_int32_t AtomSize;
	/* 0x04 */ u_int32_t AtomType;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int16_t GraphicsMode;
	/* 0x0E */ MqtOpColor Opcolor;
	/* 0x14 */ u_int16_t Balance;
	/* 0x16 */ u_int8_t Reserved[2];
} /* size = 0x18 */ MqtBaseMediaInfoAtom;

/* The text media information atom ("text"). */
typedef struct _MqtTextAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ fixed_t Matrix[3][3];
} /* size = 0x2C */ MqtTextAtom;

/* The media information atom ("minf"). */
typedef struct _MqtMediaInformationAtom {
	/* 0x000 */ u_int32_t AtomSize;
	/* 0x004 */ u_int32_t AtomType;
	/* 0x008 */ MqtVideoMediaInformationHeaderAtom vmhd;
	/* 0x01C */ MqtSoundMediaInformationHeaderAtom smhd;
	/* 0x02C */ MqtHandlerReferenceAtom hdlr;
	/* 0x14C */ MqtDataInformationAtom dinf;
	/* 0x168 */ MqtSampleTableAtom stbl;
} /* size = 0x1EC */ MqtMediaInformationAtom;

/* The media header atom ("mdhd"). */
typedef struct _MqtMediaHeaderAtom {
	/* 0x00 */ u_int32_t AtomSize;
	/* 0x04 */ u_int32_t AtomType;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int32_t CreationTime;
	/* 0x10 */ u_int32_t ModificationTime;
	/* 0x14 */ u_int32_t TimeScale;
	/* 0x18 */ u_int32_t Duration;
	/* 0x1C */ u_int16_t Language;
	/* 0x1E */ u_int16_t Quality;
} /* size = 0x20 */ MqtMediaHeaderAtom;

/* The media atom ("mdia"). */
typedef struct _MqtMediaAtom {
	/* 0x000 */ u_int32_t AtomSize;
	/* 0x004 */ u_int32_t AtomType;
	/* 0x008 */ MqtMediaHeaderAtom mdhd;
	/* 0x028 */ MqtHandlerReferenceAtom hdlr;
	/* 0x148 */ MqtMediaInformationAtom minf;
} /* size = 0x334 */ MqtMediaAtom;

/* The track header atom ("tkhd"). */
typedef struct _MqtTrackHeaderAtom {
	/* 0x00 */ u_int32_t AtomSize;
	/* 0x04 */ u_int32_t AtomType;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int32_t CreationTime;
	/* 0x10 */ u_int32_t ModificationTime;
	/* 0x14 */ u_int32_t TrackID;
	/* 0x18 */ u_int8_t Reserved1[4];
	/* 0x1C */ u_int32_t Duration; /* in the time scale of the movie */
	/* 0x20 */ u_int8_t Reserved2[8];
	/* 0x28 */ u_int16_t Layer;
	/* 0x2A */ u_int16_t AlternateGroup;
	/* 0x2C */ u_int16_t Volume; /* 8.8 fixed point */
	/* 0x2E */ u_int8_t Reserved3[2];
	/* 0x30 */ fixed_t Matrix[3][3];
	/* 0x54 */ fixed_t TrackWidth;
	/* 0x58 */ fixed_t TrackHeight;
} /* size = 0x5C */ MqtTrackHeaderAtom;

/* An entry of the edit list atom: a run of the track that plays the media from MediaTime on. */
typedef struct _MqtEditListTable {
	/* 0x00 */ u_int32_t TrackDuration;
	/* 0x04 */ u_int32_t MediaTime;
	/* 0x08 */ fixed_t MediaRate;
} /* size = 0xC */ MqtEditListTable;

/* The edit list atom ("elst"). */
typedef struct _MqtEditListAtom {
	/* 0x00 */ u_int32_t AtomSize;
	/* 0x04 */ u_int32_t AtomType;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int32_t NumberOfEntries;
	/* 0x10 */ MqtEditListTable *EditListTable;
} /* size = 0x14 */ MqtEditListAtom;

/* The edit atom ("edts"). */
typedef struct _MqtEditAtom {
	/* 0x00 */ u_int32_t AtomSize;
	/* 0x04 */ u_int32_t AtomType;
	/* 0x08 */ MqtEditListAtom elst;
} /* size = 0x1C */ MqtEditAtom;

/* The track atom ("trak"). */
typedef struct _MqtTrackAtom {
	/* 0x000 */ u_int32_t AtomSize;
	/* 0x004 */ u_int32_t AtomType;
	/* 0x008 */ MqtTrackHeaderAtom tkhd;
	/* 0x064 */ MqtEditAtom edts;
	/* 0x080 */ MqtMediaAtom mdia;
} /* size = 0x3B4 */ MqtTrackAtom;

/* The body of the movie header atom ("mvhd"). */
typedef struct _MqtMovieHeader {
	/* 0x00 */ u_int8_t Version;
	/* 0x01 */ u_int8_t Flags[3];
	/* 0x04 */ u_int32_t CreationTime;
	/* 0x08 */ u_int32_t ModificationTime;
	/* 0x0C */ u_int32_t TimeScale;
	/* 0x10 */ u_int32_t Duration;
	/* 0x14 */ fixed_t PreferedRate;
	/* 0x18 */ u_int16_t PreferedVolume;
	/* 0x1A */ u_int8_t Reserved[10];
	/* 0x24 */ fixed_t Matrix[3][3];
	/* 0x48 */ u_int32_t PreviewTime;
	/* 0x4C */ u_int32_t PreviewDuration;
	/* 0x50 */ u_int32_t PosterTime;
	/* 0x54 */ u_int32_t SelectionTime;
	/* 0x58 */ u_int32_t SelectionDuration;
	/* 0x5C */ u_int32_t CurrentTime;
	/* 0x60 */ u_int32_t NextTrackID;
} /* size = 0x64 */ MqtMovieHeader;

/* The movie header atom ("mvhd"): the atom header and its body. */
typedef struct _MqtMovieHeaderAtom {
	/* 0x00 */ u_int32_t AtomSize;
	/* 0x04 */ u_int32_t AtomType;
	/* 0x08 */ MqtMovieHeader MovieHeader;
} /* size = 0x6C */ MqtMovieHeaderAtom;

/* A text user data entry: one string per language. */
typedef struct _MqtUdtaTxtEntUnit {
	/* 0x00 */ u_int16_t len;
	/* 0x02 */ u_int16_t lang;
	/* 0x04 */ u_int8_t *data;
} /* size = 0x8 */ MqtUdtaTxtEntUnit;

typedef struct _MqtUdtaTxtEnt {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int32_t NumberOfEntries;
	/* 0x0C */ MqtUdtaTxtEntUnit *unit;
} /* size = 0x10 */ MqtUdtaTxtEnt;

/* The content duration user data entry ("cdur"). */
typedef struct _MqtUdtaContDurEnt {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int16_t ContentDuration;
} /* size = 0xC */ MqtUdtaContDurEnt;

/* One signature of a signer of the signature user data entry. */
typedef struct _MqtUdtaSigUnit {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t AlgoId;
	/* 0x08 */ u_int8_t *sigdata;
} /* size = 0xC */ MqtUdtaSigUnit;

/* One signer of the signature user data entry: the types of the user data entries signed and the signatures. */
typedef struct _MqtUdtaSigEntity {
	/* 0x00 */ u_int32_t size; /* unused, but part of the layout */
	/* 0x04 */ u_int8_t EntityId[8];
	/* 0x0C */ u_int32_t NumberOfSigEnt;
	/* 0x10 */ u_int32_t NumberOfTargets;
	/* 0x14 */ u_int32_t *TargetList;
	/* 0x18 */ MqtUdtaSigUnit *sig;
} /* size = 0x1C */ MqtUdtaSigEntity;

/* The signature user data entry ("sign"). */
typedef struct _MqtUdtaSigEnt {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int32_t NumberOfEntries;
	/* 0x0C */ MqtUdtaSigEntity *entity;
} /* size = 0x10 */ MqtUdtaSigEnt;

/* The signature scheme atom ("styp") of a signature of the user data. */
typedef struct _MqtSigSchmAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int32_t SigSchmType;
} /* size = 0x10 */ MqtSigSchmAtom;

/* The signature target atom ("trgt"): the types of the signed atoms, as many as the size leaves room for. */
typedef struct _MqtSigTargetAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int32_t TargetSubtype; /* of the atom that holds the signed atoms */
	/* 0x10 */ u_int32_t *TargetEntryList;
} /* size = 0x14 */ MqtSigTargetAtom;

/* The signer atom ("sgnr"). */
typedef struct _MqtSignerAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int8_t Data[8];
} /* size = 0x14 */ MqtSignerAtom;

/* The digital signature atom ("dsig"): the signature data fill the rest of the atom. */
typedef struct _MqtDigitSigAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int32_t AlgorithmID;
	/* 0x10 */ u_int8_t *SigData;
} /* size = 0x14 */ MqtDigitSigAtom;

/* The track property atom ("tkpt"), a user data entry of a track. */
typedef struct _MqtTrackPropertyAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int8_t Version;
	/* 0x09 */ u_int8_t Flags[3];
	/* 0x0C */ u_int32_t PresentationType;
	/* 0x10 */ u_int32_t Priority;
} /* size = 0x14 */ MqtTrackPropertyAtom;

/* An entry of the color table atom. */
typedef struct _MqtColorSpec {
	/* 0x00 */ u_int16_t value;
	/* 0x02 */ u_int16_t r;
	/* 0x04 */ u_int16_t g;
	/* 0x06 */ u_int16_t b;
} /* size = 0x8 */ MqtColorSpec;

/* The color table atom ("ctab"). */
typedef struct _MqtColorTableAtom {
	/* 0x00 */ u_int32_t AtomSize;
	/* 0x04 */ u_int32_t AtomType;
	/* 0x08 */ u_int32_t ColorTableSpeed;
	/* 0x0C */ u_int16_t ColorTableFlags;
	/* 0x0E */ u_int16_t ColorTableSize;
	/* 0x10 */ MqtColorSpec *ColorArray;
} /* size = 0x14 */ MqtColorTableAtom;

/* The clipping region atom ("crgn"). */
typedef struct _MqtClippingRegionAtom {
	/* 0x00 */ u_int32_t AtomSize;
	/* 0x04 */ u_int32_t AtomType;
	/* 0x08 */ u_int16_t RegionSize;
	/* 0x10 */ u_int64_t RegionBoundaruBox;
	/* 0x18 */ u_int8_t *ClippingRegionData;
} /* size = 0x20 */ MqtClippingRegionAtom;

/* The session description atom ("sdp "): the text fills the rest of the atom. */
typedef struct _MqtSDPAtom {
	/* 0x00 */ u_int32_t AtomSize;
	/* 0x04 */ u_int32_t AtomType;
	/* 0x08 */ u_int8_t *data;
} /* size = 0xC */ MqtSDPAtom;

/* An atom of a type the library does not know, kept as its header and its body. */
typedef struct _MqtDefaultAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int32_t data_size; /* of the body */
	/* 0x0C */ u_char *data;
} /* size = 0x10 */ MqtDefaultAtom;

/* An atom that holds only other atoms. */
typedef struct _MqtContainerAtom {
	/* 0x00 */ u_int32_t size;
	/* 0x04 */ u_int32_t type;
} /* size = 0x8 */ MqtContainerAtom;

/* The media data atom ("mdat"): where its data is in the file it was read from. */
typedef struct _MqtMediaDataAtom {
	/* 0x00 */ u_int32_t size; /* 1 if the extended size follows */
	/* 0x04 */ u_int32_t type;
	/* 0x08 */ u_int32_t atom_size_ext_upper;
	/* 0x0C */ u_int32_t atom_size_ext_lower;
	/* 0x10 */ u_int64_t offset; /* of the atom in the file */
	/* 0x18 */ int infd; /* of the file */
} /* size = 0x20 */ MqtMediaDataAtom;

/* The size and type of an atom as they are in the file; the extended size follows a size of 1. */
typedef struct _AtomSizeAndType {
	/* 0x00 */ u_int32_t atom_size;
	/* 0x04 */ u_char atom_type[4]; /* big-endian */
	/* 0x08 */ u_int32_t atom_size_ext_upper;
	/* 0x0C */ u_int32_t atom_size_ext_lower;
} /* size = 0x10 */ AtomSizeAndType;
#endif /* MQTINF_H */
