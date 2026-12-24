/*
 * The atom functions of the QT library's parser: for each atom type, the functions that read the atom from an MQT
 * file into its structure, print it and free what the reading allocated.
 */
#ifndef MQTINF_P_H
#define MQTINF_P_H

#include <sys/types.h>

#include "mqt_compose.h"
#include "mqt_parse.h"

/* The kinds of handler reference given to mqtFGetHandlerReferenceAtom(). */
#define MQT_HDLR_MEDIA 1
#define MQT_HDLR_DATA 2

mqt_ret_t mqtFGetMovieHeaderAtom(int fd, MqtMovieHeaderAtom *atom);
void mqtPrintMovieHeaderAtom(MqtMovieHeaderAtom *atom);
mqt_ret_t mqtExtractMovieHeaderAtom(int fd, MqtMovieHeaderAtom *atom);
mqt_ret_t mqtExtractUdtaTxtEnt(int fd, u_int64_t offset, u_int32_t type, int index, MqtUdtaTxtEnt *ent);
mqt_ret_t mqtExtractUdtaTxtEnt0(int fd, MqtUdtaTxtEnt *ent);
void mqtPrintUdtaTxtEnt(MqtUdtaTxtEnt *ent);
void mqtFreeUdtaTxtEnt(MqtUdtaTxtEnt *ent);
mqt_ret_t mqtExtractUdtaContDurEnt(int fd, u_int64_t offset, int index, MqtUdtaContDurEnt *ent);
void mqtPrintUdtaContDurEnt(MqtUdtaContDurEnt *ent);
mqt_ret_t mqtReadSigSchmAtom(int fd, MqtSigSchmAtom *atom);
mqt_ret_t mqtExtractSigSchmAtom(int fd, u_int64_t offset, int index, MqtSigSchmAtom *atom);
void mqtPrintSigSchmAtom(MqtSigSchmAtom *atom);
mqt_ret_t mqtReadSigTargetAtom(int fd, MqtSigTargetAtom *atom);
mqt_ret_t mqtExtractSigTargetAtom(int fd, u_int64_t offset, int index, MqtSigTargetAtom *atom);
void mqtPrintSigTargetAtom(MqtSigTargetAtom *atom);
void mqtFreeSigTargetAtom(MqtSigTargetAtom *atom);
mqt_ret_t mqtReadSignerAtom(int fd, MqtSignerAtom *atom);
mqt_ret_t mqtExtractSignerAtom(int fd, u_int64_t offset, int index, MqtSignerAtom *atom);
void mqtPrintSignerAtom(MqtSignerAtom *atom);
mqt_ret_t mqtReadDigitSigAtom(int fd, MqtDigitSigAtom *atom);
mqt_ret_t mqtExtractDigitSigAtom(int fd, u_int64_t offset, int index, int sig_index, MqtDigitSigAtom *atom);
void mqtPrintDigitSigAtom(MqtDigitSigAtom *atom);
void mqtFreeDigitSigAtom(MqtDigitSigAtom *atom);
mqt_ret_t mqtExtractTrackPropertyAtom(int fd, u_int64_t offset, MqtTrackPropertyAtom *atom);
void mqtPrintTrackPropertyAtom(MqtTrackPropertyAtom *atom);
mqt_ret_t mqtFGetTrackHeaderAtom(int fd, u_int64_t offset, MqtTrackHeaderAtom *atom);
void mqtPrintTrackHeaderAtom(MqtTrackHeaderAtom *atom);
mqt_ret_t mqtExtractTrackHeaderAtom(int fd, u_int64_t offset, MqtTrackHeaderAtom *atom);
mqt_ret_t mqtFGetEditListCount(int fd, u_int64_t offset, u_int32_t *count);
mqt_ret_t mqtFGetEditListAtom(int fd, u_int64_t offset, MqtEditListAtom *atom);
void mqtPrintEditListAtom(MqtEditListAtom *atom);
mqt_ret_t mqtExtractEditListAtom(int fd, u_int64_t offset, MqtEditListAtom *atom);
void mqtFreeEditListAtom(MqtEditListAtom *atom);
mqt_ret_t mqtFGetMediaHeaderAtom(int fd, u_int64_t offset, MqtMediaHeaderAtom *atom);
void mqtPrintMediaHeaderAtom(MqtMediaHeaderAtom *atom);
mqt_ret_t mqtExtractMediaHeaderAtom(int fd, u_int64_t offset, MqtMediaHeaderAtom *atom);
mqt_ret_t mqtFGetHandlerReferenceAtom(int fd, u_int64_t offset, MqtHandlerReferenceAtom *atom, int kind);
void mqtPrintHandlerReferenceAtom(MqtHandlerReferenceAtom *atom);
mqt_ret_t mqtExtractMediaHandlerReferenceAtom(int fd, u_int64_t offset, MqtHandlerReferenceAtom *atom);
mqt_ret_t mqtExtractDataHandlerReferenceAtom(int fd, u_int64_t offset, MqtHandlerReferenceAtom *atom);
mqt_ret_t mqtFGetVideoMediaInformationHeaderAtom(int fd, u_int64_t offset, MqtVideoMediaInformationHeaderAtom *atom);
void mqtPrintVideoMediaInformationHeaderAtom(MqtVideoMediaInformationHeaderAtom *atom);
mqt_ret_t mqtExtractVideoMediaInformationHeaderAtom(int fd, u_int64_t offset, MqtVideoMediaInformationHeaderAtom *atom);
mqt_ret_t mqtFGetSoundMediaInformationHeaderAtom(int fd, u_int64_t offset, MqtSoundMediaInformationHeaderAtom *atom);
void mqtPrintSoundMediaInformationHeaderAtom(MqtSoundMediaInformationHeaderAtom *atom);
mqt_ret_t mqtExtractSoundMediaInformationHeaderAtom(int fd, u_int64_t offset, MqtSoundMediaInformationHeaderAtom *atom);
mqt_ret_t mqtFGetBaseMediaInfoAtom(int fd, u_int64_t offset, MqtBaseMediaInfoAtom *atom);
void mqtPrintBaseMediaInfoAtom(MqtBaseMediaInfoAtom *atom);
mqt_ret_t mqtExtractBaseMediaInfoAtom(int fd, u_int64_t offset, MqtBaseMediaInfoAtom *atom);
mqt_ret_t mqtFGetTextAtom(int fd, u_int64_t offset, MqtTextAtom *atom);
void mqtPrintTextAtom(MqtTextAtom *atom);
mqt_ret_t mqtExtractTextAtom(int fd, u_int64_t offset, MqtTextAtom *atom);
mqt_ret_t mqtFGetDataReferenceCount(int fd, u_int64_t offset, u_int32_t *count);
mqt_ret_t mqtFGetDataReferenceAtomHeader(int fd, u_int64_t offset, MqtDataReferenceAtom *atom);
mqt_ret_t mqtFGetDataReferenceHeader(int fd, MqtDataReferenceHeader *drh);
mqt_ret_t mqtFGetDataReferenceBody(int fd, MqtDataReference *dr, u_int32_t type);
void mqtPrintDataReferenceAtom(MqtDataReferenceAtom *atom);
mqt_ret_t mqtExtractDataReferenceAtom(int fd, u_int64_t offset, MqtDataReferenceAtom *atom);
void mqtFreeDataReferenceAtom(MqtDataReferenceAtom *atom);
mqt_ret_t mqtFGetSampleDescriptionAtomHeader(int fd, u_int64_t offset, MqtSampleDescriptionAtom *atom);
mqt_ret_t mqtFGetSampleDescriptionHeader(int fd, MqtSampleDescriptionHeader *sdh);
mqt_ret_t mqtFGetSampleDescriptionBody(int fd, MqtSampleDescriptionTable *sd, u_int32_t data_format);
void mqtPrintSampleDescriptionAtom(MqtSampleDescriptionAtom *atom);
mqt_ret_t mqtExtractSampleDescriptionAtom(int fd, u_int64_t offset, MqtSampleDescriptionAtom *atom);
void mqtFreeSampleDescriptionAtom(MqtSampleDescriptionAtom *atom);
void mqtGetPixAspRatioAtom(MqtPixAspRatioAtom *atom, u_int8_t **buf_p);
void mqtPrintPixAspRatioAtom(MqtPixAspRatioAtom *atom);
mqt_ret_t mqtFGetTimeToSampleCount(int fd, u_int64_t offset, u_int32_t *count);
mqt_ret_t mqtFGetTimeToSampleAtom(int fd, u_int64_t offset, MqtTimeToSampleAtom *atom);
void mqtPrintTimeToSampleAtom(MqtTimeToSampleAtom *atom);
mqt_ret_t mqtExtractTimeToSampleAtom(int fd, u_int64_t offset, MqtTimeToSampleAtom *atom);
void mqtFreeTimeToSampleAtom(MqtTimeToSampleAtom *atom);
mqt_ret_t mqtFGetSyncSampleCount(int fd, u_int64_t offset, u_int32_t *count);
mqt_ret_t mqtFGetSyncSampleAtom(int fd, u_int64_t offset, MqtSyncSampleAtom *atom);
void mqtPrintSyncSampleAtom(MqtSyncSampleAtom *atom);
mqt_ret_t mqtExtractSyncSampleAtom(int fd, u_int64_t offset, MqtSyncSampleAtom *atom);
void mqtFreeSyncSampleAtom(MqtSyncSampleAtom *atom);
mqt_ret_t mqtFGetSampleToChunkCount(int fd, u_int64_t offset, u_int32_t *count);
mqt_ret_t mqtFGetSampleToChunkAtom(int fd, u_int64_t offset, MqtSampleToChunkAtom *atom);
void mqtPrintSampleToChunkAtom(MqtSampleToChunkAtom *atom);
mqt_ret_t mqtExtractSampleToChunkAtom(int fd, u_int64_t offset, MqtSampleToChunkAtom *atom);
void mqtFreeSampleToChunkAtom(MqtSampleToChunkAtom *atom);
mqt_ret_t mqtFGetSampleSizeCount(int fd, u_int64_t offset, u_int32_t *count);
mqt_ret_t mqtFGetSampleSizeAtom(int fd, u_int64_t offset, MqtSampleSizeAtom *atom);
void mqtPrintSampleSizeAtom(MqtSampleSizeAtom *atom);
mqt_ret_t mqtExtractSampleSizeAtom(int fd, u_int64_t offset, MqtSampleSizeAtom *atom);
void mqtFreeSampleSizeAtom(MqtSampleSizeAtom *atom);
mqt_ret_t mqtFGetChunkOffsetCount(int fd, u_int64_t offset, u_int32_t *count);
mqt_ret_t mqtFGetChunkOffsetAtom(int fd, u_int64_t offset, MqtChunkOffsetAtom *atom);
void mqtPrintChunkOffsetAtom(MqtChunkOffsetAtom *atom);
mqt_ret_t mqtExtractChunkOffsetAtom(int fd, u_int64_t offset, MqtChunkOffsetAtom *atom);
void mqtFreeChunkOffsetAtom(MqtChunkOffsetAtom *atom);
mqt_ret_t mqtFGetSDPSize(int fd, u_int64_t offset, u_int32_t *size);
mqt_ret_t mqtFGetSDPAtom(int fd, u_int64_t offset, MqtSDPAtom *atom);
void mqtPrintSDPAtom(MqtSDPAtom *atom);
mqt_ret_t mqtExtractProfileAtom(int fd, MqtProfileAtom *atom);
void mqtFreeProfileAtom(MqtProfileAtom *atom);
void mqtPrintProfileAtom(MqtProfileAtom *atom);
mqt_ret_t mqtFGetFileTypeCompAtom(int fd, MqtFileTypeCompAtom *atom);
void mqtPrintFileTypeCompAtom(MqtFileTypeCompAtom *atom);
mqt_ret_t mqtExtractFileTypeCompAtom(int fd, MqtFileTypeCompAtom *atom);
mqt_ret_t mqtFGetDefaultAtom(int fd, MqtDefaultAtom *atom);
mqt_ret_t mqtPrintDefaultAtom(MqtDefaultAtom *atom);
mqt_ret_t mqtFGetContainerAtom(int fd, MqtBaseAtom *atom);
mqt_ret_t mqtPrintContainerAtom(MqtBaseAtom *atom);
mqt_ret_t mqtFGetMediaDataAtom(int fd, MqtMediaDataAtom *atom);
mqt_ret_t mqtPrintMediaDataAtom(MqtMediaDataAtom *atom);

#endif /* MQTINF_P_H */
