/*
 * The usage status of a usage right as the SAL keeps it: the status data of a DNK, the content attributes the
 * conditions are checked on and the overhead of a rule (its period and counters).
 */
#ifndef RI_STATUS_TYPES_H
#define RI_STATUS_TYPES_H

#include <sys/types.h>

#include "tsalwrap.h"

enum stat_param_type {
	US_WHOLE_PARAM = 1,
	US_INDIVIDUAL_PARAM = 2
};

/* What a usage right is checked for. */
enum check_cond_type {
	CK_LICENSE_VALID = 0,
	CK_CONTENT_VALID = 1,
	CK_DRM_POSSIBILITY = 2,
	CK_PLAY_POSSIBILITY = 3,
	CK_CO_POSSIBILITY = 4,
	CK_CI_POSSIBILITY = 5,
	CK_RIPPING_POSSIBILITY = 6,
	CK_EXPORT_OMGII_POSSIBILITY = 7
};

typedef struct {
	/* 0x00 */ int version;
	/* 0x04 */ int reserved;
	/* 0x08 */ char dnkid[8];
	/* 0x10 */ char muid[8];
	/* 0x18 */ int numofustat;
	/* 0x1C */ int size;
	/* 0x20 */ usage_status_t data[0];
} /* size = 0x20 */ statusdata_t;

typedef struct {
	/* 0x00 */ u_int size;
	/* 0x04 */ u_int id;
	/* 0x08 */ union {
		u_char dptr[4];
		u_int value;
	} data;
} /* size = 0xC */ cattr_param_t;

typedef struct {
	/* 0x00 */ int id;
	/* 0x04 */ int size;
	/* 0x08 */ int rule_no;
	/* 0x0C */ time_t start_time;
	/* 0x10 */ time_t period_time;
	/* 0x14 */ time_t end_time;
	/* 0x18 */ int max_co_count;
	/* 0x1C */ int t_current_co_count;
	/* 0x20 */ int max_play_count;
	/* 0x24 */ int default_play_count;
	/* 0x28 */ int t_current_play_count;
	/* 0x2C */ int copy_capability;
	/* 0x30 */ char extention[128];
} /* size = 0xB0 */ overhead_t;

#endif /* RI_STATUS_TYPES_H */
