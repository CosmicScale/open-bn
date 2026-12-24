/*
 * The MQT file of an import (tc_import_mqt.c): the movie resource of the new track, built with the composer of the
 * MQT library around the ATRAC3 data the encoder wrote.
 */
#ifndef TC_IMPORT_MQT_H
#define TC_IMPORT_MQT_H

#include <sys/types.h>

#include "tc_types.h"
#include "ri_mqt_params.h"
#include "tc_mqt_common.h"
#include "tc_import.h"
#include "qt/mqt_compose.h"
#include "qt/mqt_parse.h"
#include "qt/mqtcomp_api.h"
#include "qt/mqtext_comp/mqtext_c.h"
#include "qt/mqtext_prs/mqtext_p.h"

tc_result_t mqt_conv_enc_at3_to_mqt(int enc_fd, mqt_stsd_t *stsd, int mqt_fd, int bitrate);
tc_result_t make_mqt_file(tc_import_context_t import_context);

#endif /* TC_IMPORT_MQT_H */
