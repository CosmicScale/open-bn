/*
 * The atom functions of the QT library's composer: for each atom type, the functions an atom package
 * (MqtAtomPackage) uses to read the atom from a file, show it, compute its size, write it and free it.
 */
#ifndef MQTINF_C_H
#define MQTINF_C_H

#include <sys/types.h>

#include "mqt_compose.h"
#include "mqtinf_p.h"

/* The functions of an atom type, with the types of the functions of an atom package. */
#define MQT_ATOM_FUNCS_NO_ABSTRACT(name) \
	void mqtShow##name(void *data); \
	void mqtCalcSize##name(MqtAtomPackage *ap); \
	mqt_ret_t mqtWrite##name(int fd, u_char **buf_p, void *data); \
	void mqtDel##name(void *data);
#define MQT_ATOM_FUNCS(name) \
	mqt_ret_t mqtAbstract##name(int fd, u_int64_t offset, void *data); \
	MQT_ATOM_FUNCS_NO_ABSTRACT(name)

MQT_ATOM_FUNCS(MovieHeaderAtom)
MQT_ATOM_FUNCS(UdtaTxtEnt)
MQT_ATOM_FUNCS(UdtaContDurEnt)
MQT_ATOM_FUNCS(SigSchmAtom)
MQT_ATOM_FUNCS(SigTargetAtom)
MQT_ATOM_FUNCS(SignerAtom)
MQT_ATOM_FUNCS(DigitSigAtom)
MQT_ATOM_FUNCS(TrackPropertyAtom)
MQT_ATOM_FUNCS(TrackHeaderAtom)
MQT_ATOM_FUNCS(EditListAtom)
MQT_ATOM_FUNCS(MediaHeaderAtom)
mqt_ret_t mqtAbstractMediaHandlerReferenceAtom(int fd, u_int64_t offset, void *data);
mqt_ret_t mqtAbstractDataHandlerReferenceAtom(int fd, u_int64_t offset, void *data);
MQT_ATOM_FUNCS_NO_ABSTRACT(HandlerReferenceAtom)
MQT_ATOM_FUNCS(VideoMediaInformationHeaderAtom)
MQT_ATOM_FUNCS(SoundMediaInformationHeaderAtom)
MQT_ATOM_FUNCS(BaseMediaInfoAtom)
MQT_ATOM_FUNCS(TextAtom)
MQT_ATOM_FUNCS(DataReferenceAtom)
mqt_ret_t mqtAbstractSampleDescriptionAtom(int fd, u_int64_t offset, void *data);
void mqtShowSampleDescriptionAtom(void *data);
void mqtCalcSizeSampleDescriptionAtom(MqtAtomPackage *ap);
mqt_ret_t mqtWritePixAspRatioAtom(int fd, u_char **buf_p, void *data);
mqt_ret_t mqtWriteSampleDescriptionAtom(int fd, u_char **buf_p, void *data);
void mqtDelSampleDescriptionAtom(void *data);
MQT_ATOM_FUNCS(TimeToSampleAtom)
MQT_ATOM_FUNCS(SyncSampleAtom)
MQT_ATOM_FUNCS(SampleToChunkAtom)
MQT_ATOM_FUNCS(SampleSizeAtom)
MQT_ATOM_FUNCS(ChunkOffsetAtom)
MQT_ATOM_FUNCS(SDPAtom)
MQT_ATOM_FUNCS(ProfileAtom)
MQT_ATOM_FUNCS(FileTypeCompAtom)
MQT_ATOM_FUNCS(DefaultAtom)
MQT_ATOM_FUNCS(ContainerAtom)
MQT_ATOM_FUNCS(MediaDataAtom)

#endif /* MQTINF_C_H */
