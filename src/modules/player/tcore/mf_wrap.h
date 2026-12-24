/* The wrapper of the MQT file layer around an open MQT file (mf_wrap.c). */
#ifndef MF_WRAP_H
#define MF_WRAP_H

#include "tc_types.h"
#include "tc_mqt.h"

tc_result_t mfCInit(int fd, tc_mqt_wrapper_t *wrapper_p);
void mfCRelease(tc_mqt_wrapper_t wrapper);

#endif /* MF_WRAP_H */
