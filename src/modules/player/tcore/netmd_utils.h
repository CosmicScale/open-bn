/*
 * Helpers of the check-out to a Net MD recorder and the check-in from it (netmd_utils.c): the EKBs it takes and
 * the tracks it can play.
 */
#ifndef NETMD_UTILS_H
#define NETMD_UTILS_H

#include <sys/types.h>

#include "tc_types.h"
#include "tc_mqt.h"

/* The capability of the EKBs of the Net MD recorders. */
#define NETMD_EKB_CAPABILITY 3

/* The part of the context of a Net MD recorder these helpers use. */
struct netmd_context {
	/* 0x00 */ u_char unk_00[0x64];
	/* 0x64 */ int fd; /* the usbpd device */
};

tc_result_t get_and_check_ekb(u_char cap1, u_char cap2, unsigned char *ekb, size_t *size);
tc_result_t netmd_send_local_ekb(struct netmd_context *netmd_context);
tc_result_t check_mqt_netmd(tc_mqt_context_t mqt_context, unsigned int track_no, tc_at3_info_t *at3_info_p);

#endif /* NETMD_UTILS_H */
