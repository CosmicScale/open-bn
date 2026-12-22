/*
 * Public types of the OpenMG core (tcore): result codes, booleans, audio parameters, the MQT
 * file and track information and the status of a usage right.
 */
#ifndef TC_TYPES_H
#define TC_TYPES_H

#include <time.h>

#include "tc_base_types.h"
#include "tc_error.h"
#include "tc_mqt_types.h"

typedef struct {
	/* 0x00 */ tc_bool_t allow_checkout_netmd;
	/* 0x04 */ tc_bool_t allow_checkout_clockless_pd;
	/* 0x08 */ time_t play_period_start;
	/* 0x0C */ time_t play_period_end;
	/* 0x10 */ unsigned int play_total_times;
	/* 0x14 */ unsigned int play_remaining_times;
	/* 0x18 */ time_t checkout_period_start;
	/* 0x1C */ time_t checkout_period_end;
	/* 0x20 */ unsigned int checkout_total_times;
	/* 0x24 */ unsigned int checkout_remaining_times;
} /* size = 0x28 */ tc_right_status_t;

typedef struct {
	/* 0x00 */ tc_bool_t allow_checkout_netmd;
	/* 0x04 */ tc_bool_t allow_checkout_clockless_pd;
	/* 0x08 */ tc_bool_t allow_divide_combine;
	/* 0x0C */ time_t play_period_start;
	/* 0x10 */ time_t play_period_end;
	/* 0x14 */ unsigned int play_total_times;
	/* 0x18 */ unsigned int play_remaining_times;
	/* 0x1C */ time_t checkout_period_start;
	/* 0x20 */ time_t checkout_period_end;
	/* 0x24 */ unsigned int checkout_total_times;
	/* 0x28 */ unsigned int checkout_remaining_times;
} /* size = 0x2C */ tc_right_status2_t;

#endif /* TC_TYPES_H */
