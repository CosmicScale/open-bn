/*
 * The context the core keeps for each track of an open MQT file: the security information of the
 * track and its content ID, both read from the file the first time they are asked for.
 */
#ifndef TRACK_CONTEXT_H
#define TRACK_CONTEXT_H

#include <sys/types.h>

#include "tc_types.h"
#include "tc_mqt.h"
#include "tc_cid.h"

struct tc_track_context {
	/* 0x00 */ char *secinfo;
	/* 0x04 */ size_t secinfo_size;
	/* 0x08 */ char *cid;
} /* size = 0xC */;

/* The largest security information of a track. */
#define TC_SECINFO_MAX_SIZE 10240

void fin_track_context(tc_mqt_context_t mqt_context, unsigned int track_no);
tc_result_t get_track(tc_mqt_context_t mqt_context, unsigned int track_no, tc_track_context_t *track_p);
tc_result_t get_track_secinfo(tc_mqt_context_t mqt_context, unsigned int track_no, char **secinfo_p,
    size_t *secinfo_size_p);

#endif /* TRACK_CONTEXT_H */
