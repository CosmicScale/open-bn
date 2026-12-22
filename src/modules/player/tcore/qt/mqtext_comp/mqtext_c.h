/*
 * The composer of the MQT extension atoms of the QT library: the decompression parameters of an ATRAC3 sample
 * description ('wave') with its audio format, stream description and terminator, and the security information
 * ('sinf') with its scheme type, key data, EKB, attributes, certificate and signature.
 */
#ifndef MQTEXT_C_H
#define MQTEXT_C_H

#include <sys/types.h>

#include "../mqtparse_api.h"
#include "../utils/ekb.h"
#include "../../tc_mqt_common.h"

/* The writers take the atom as a void * like the write function of an atom package (MqtAtomPackage). */
mqt_ret_t mqtWriteStreamDescAtom(int fd, u_char **buf_p, void *data);
mqt_ret_t mqtWriteESDescAtom(int fd, u_char **buf_p, void *data);
mqt_ret_t mqtWriteSchemeTypeAtom(int fd, u_char **buf_p, void *data);
mqt_ret_t mqtWriteKeyDataAtom(int fd, u_char **buf_p, void *data);
mqt_ret_t mqtWriteEKBAtom(int fd, u_char **buf_p, void *data);
mqt_ret_t mqtWriteAttributeAtom(int fd, u_char **buf_p, void *data);
mqt_ret_t mqtWriteCertAtom(int fd, u_char **buf_p, void *data);
mqt_ret_t mqtWriteSigAtom(int fd, u_char **buf_p, void *data);
mqt_ret_t mqtWriteSecSchmInfoAtom(int fd, u_char **buf_p, void *data);
mqt_ret_t mqtWriteSecInfoDescAtom(int fd, u_char **buf_p, void *data);
mqt_ret_t mqtWriteAudioFormatAtom(int fd, u_char **buf_p, void *data);
mqt_ret_t mqtWriteAudioTerminatorAtom(int fd, u_char **buf_p, void *data);
mqt_ret_t mqtWriteDecompParamsAtom(int fd, u_char **buf_p, void *data, int secure);
void mqtSetAudioFormatAtom(MqtAudioFormatAtom *atom, u_int32_t format);
void mqtSetESDescAtom(MqtESDescAtom *atom);
mqt_ret_t mqtSetSecInfoDescAtom(MqtSecInfoDescAtom *atom, mqt_stsd_t *stsd);
mqt_ret_t mqtSetDecompParamsAtom(MqtDecompParamsAtom *atom, mqt_stsd_t *stsd, int secure);

#endif /* MQTEXT_C_H */
