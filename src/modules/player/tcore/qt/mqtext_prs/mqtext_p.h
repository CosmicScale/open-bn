/*
 * The parser of the MQT extension atoms of the QT library: the counterpart of mqtext_comp, which reads the
 * decompression parameters of an ATRAC3 sample description and its security information back into memory.
 */
#ifndef MQTEXT_P_H
#define MQTEXT_P_H

#include <sys/types.h>

#include "../mqtext_comp/mqtext_c.h"

void mqtGetESDescAtom(MqtESDescAtom *atom, u_int8_t **buf_p);
void mqtGetStreamDescAtom(MqtStreamDescAtom *atom, u_int8_t **buf_p);
void mqtGetAudioFormatAtom(MqtAudioFormatAtom *atom, u_int8_t **buf_p);
void mqtGetAudioTerminatorAtom(MqtAudioTerminatorAtom *atom, u_int8_t **buf_p);
mqt_ret_t mqtGetSchemeTypeAtom(MqtSchemeTypeAtom *atom, u_int8_t **buf_p);
mqt_ret_t mqtGetKeyDataAtom(MqtKeyDataAtom *atom, u_int8_t **buf_p);
mqt_ret_t mqtGetEKBAtom(MqtEKBAtom *atom, u_int8_t **buf_p);
mqt_ret_t mqtGetAttributeAtom(MqtAttributeAtom *atom, u_int8_t **buf_p);
void mqtFreeAttributeAtom(MqtAttributeAtom *atom);
mqt_ret_t mqtGetCertAtom(MqtCertAtom *atom, u_int8_t **buf_p);
mqt_ret_t mqtGetSigAtom(MqtSigAtom *atom, u_int8_t **buf_p);
mqt_ret_t mqtGetSecSchmInfoAtom(MqtSecSchmInfoAtom *atom, u_int8_t **buf_p);
mqt_ret_t mqtGetSecInfoDescAtom(MqtSecInfoDescAtom *atom, u_int8_t **buf_p);
mqt_ret_t mqtGetDecompParamsAtom(MqtDecompParamsAtom *atom, u_int8_t **buf_p, u_int32_t data_format);
void mqtPrintESDescAtom(MqtESDescAtom *atom);
void mqtPrintStreamDescAtom(MqtStreamDescAtom *atom);
void mqtPrintAudioFormatAtom(MqtAudioFormatAtom *atom);
void mqtPrintAudioTerminatorAtom(MqtAudioTerminatorAtom *atom);
void mqtPrintSchemeTypeAtom(MqtSchemeTypeAtom *atom);
void mqtPrintKeyDataAtom(MqtKeyDataAtom *atom);
void mqtPrintEKBAtom(MqtEKBAtom *atom);
void mqtPrintAttributeAtom(MqtAttributeAtom *atom);
void mqtPrintCertAtom(MqtCertAtom *atom);
void mqtPrintSigAtom(MqtSigAtom *atom);
void mqtPrintSecSchmInfoAtom(MqtSecSchmInfoAtom *atom);
void mqtPrintSecInfoDescAtom(MqtSecInfoDescAtom *atom);
void mqtPrintDecompParamsAtom(MqtDecompParamsAtom *atom, u_int32_t data_format);
void mqtFreeSecInfoDescAtom(MqtSecInfoDescAtom *atom);
void mqtFreeDecompParamsAtom(MqtDecompParamsAtom *atom);

#endif /* MQTEXT_P_H */
