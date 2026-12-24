/*
 * The check-out context of a Memory Card (VMC) or a Falcon device (vmc_co_context.c).
 */
#ifndef VMC_CO_CONTEXT_H
#define VMC_CO_CONTEXT_H

#include "tc_types.h"
#include "tc_mqt.h"
#include "tc_get_contents_info.h"
#include "tc_pd.h"
#include "vmc_utils.h"

/* What vmc_checkout_get_checkout_info returns about a check-out. */
typedef struct {
	/* 0x00 */ tc_pd_type_t pd_type;
	/* 0x04 */ u_int mgid[4];
	/* 0x14 */ u_int cid[5];
} /* size = 0x28 */ vmc_checkout_info_t;

tc_result_t vmc_checkout_init_context(tc_mqt_context_t mqt_context, unsigned int track_no, char *ur_path, tc_pd_t *pd_p,
    void *track_name_p, tc_checkout_context_t *checkout_context_p, unsigned int *total_p);
tc_result_t vmc_checkout_get_checkout_info(tc_checkout_context_t checkout_context, void *checkout_info_p);
tc_result_t vmc_checkout_fin_context(tc_checkout_context_t checkout_context, void *checkout_info_p, void *id_p);
tc_result_t vmc_check_mqt(tc_mqt_context_t mqt_context, unsigned int track_no, tc_at3_info_t *at3_info_p);

#endif /* VMC_CO_CONTEXT_H */
