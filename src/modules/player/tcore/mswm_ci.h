/*
 * Check-in of tracks from a Memory Stick Walkman (mswm_ci.c): the tracks found in the check-out list are checked in
 * with the LCM and their MSA files deleted from the memory stick.
 */
#ifndef MSWM_CI_H
#define MSWM_CI_H

#include <sys/types.h>

#include "tc_types.h"
#include "tc_pd.h"
#include "tsalwrap.h"
#include "pdlcm.h"
#include "mgrms.h"
#include "mswm_co_context.h"

tc_result_t mswm_ci(tc_pd_t *pd_p, int ntracks, void *tracks);
void mswm_ci_putMem(char *title, u_char *mem, char *format, int start, int end);

#endif /* MSWM_CI_H */
