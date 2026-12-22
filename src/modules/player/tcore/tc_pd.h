/*
 * The portable devices of the OpenMG core: check-out of a track to a device and check-in of the
 * tracks on it, dispatched to the implementation of each kind of device.
 */
#ifndef TC_PD_H
#define TC_PD_H

#include <sys/types.h>

#include "tc_types.h"
#include "tc_mqt.h"

typedef enum {
	TC_PD_NETMD = 0,
	TC_PD_MSWM = 1,
	TC_PD_FALCON = 2,
	TC_PD_VMC = 3
} tc_pd_type_t;

/* A portable device that is open. */
typedef struct {
	/* 0x00 */ tc_pd_type_t type;
	/* 0x04 */ int fd;
	/* 0x08 */ int unit; /* the unit of the memory stick reader */
} /* size = 0xC */ tc_pd_t;

typedef struct tc_checkout_context *tc_checkout_context_t;

/* The part every check-out context begins with; the rest belongs to the implementation of the device. */
struct tc_checkout_context {
	/* 0x00 */ tc_mqt_context_t mqt_context;
	/* 0x04 */ unsigned int track_no;
	/* 0x08 */ int unk_08;
	/* 0x0C */ tc_pd_t pd;
};

tc_result_t tc_checkout_init_context(tc_mqt_context_t mqt_context, unsigned int track_no, char *ur_path, tc_pd_t *pd_p,
    void *track_name_p, tc_checkout_context_t *checkout_context_p, unsigned int *total_p);
tc_result_t tc_checkout_progress(tc_checkout_context_t checkout_context, unsigned int *progress_p);
tc_result_t tc_checkout_get_checkout_info(tc_checkout_context_t checkout_context, void *checkout_info_p);
tc_result_t tc_checkout_fin_context(tc_checkout_context_t checkout_context, void *checkout_info_p, void *id_p);
tc_result_t tc_checkin(tc_pd_t *pd_p, int ntracks, void *tracks);

#endif /* TC_PD_H */
