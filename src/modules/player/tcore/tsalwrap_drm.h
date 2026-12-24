/*
 * Usage-rule byte codes, the usage functions of the DRM SAL and the elements of a usage right as
 * the DRM wrapper sees them.
 */
#ifndef TSALWRAP_DRM_H
#define TSALWRAP_DRM_H

#include "tsalwrap.h"

enum tsal_ur_bc {
	UR_NOP = 0,
	UR_AND = 1,
	UR_OR = 2,
	UR_NOT = 3,
	UR_EQUAL = 4,
	UR_LESS = 5,
	UR_GREATER = 6,
	UR_LESSEQUAL = 7,
	UR_GREATEREQUAL = 8,
	UR_IN = 9,
};

enum sal_usage_func {
	SAL_USAGE_INIT_CREATE = 0,
	SAL_USAGE_CAN_PLAY = 1,
	SAL_USAGE_CAN_CHECKOUT = 2,
	SAL_USAGE_CAN_CHECKIN = 3,
	SAL_USAGE_CAN_MOVEOUT = 4,
	SAL_USAGE_CAN_IMPORT = 5,
	SAL_USAGE_UPDATE_PLAY = 6,
	SAL_USAGE_UPDATE_CHECKOUT = 7,
	SAL_USAGE_UPDATE_CHECKIN = 8,
	SAL_USAGE_UPDATE_MOVEOUT = 9,
	SAL_USAGE_UPDATE_MOVEIN = 10,
	SAL_USAGE_UPDATE_IMPORT_TO = 11,
	SAL_USAGE_UPDATE_IMPORT_FROM = 12,
	SAL_USAGE_GET_STATUS_BY_UID = 13,
	SAL_USAGE_GET_STATUS_BY_CID = 14,
	SAL_USAGE_CLEANUP = 15,
	SAL_RENDERER_UPDATE_PARAMS = 16,
	SAL_USAGE_CAN_RIPPING = 17,
	SAL_USAGE_UPDATE_EXPORT = 18,
};

typedef struct {
	/* 0x00 */ int numofparam;
	/* 0x04 */ int size;
	/* 0x08 */ rule_param_t data[0];
} /* size = 0x8 */ rule_params_set_t;

enum ur_whole_elements {
	UR_ELE_VERSION = 0,
	UR_ELE_PROFILE = 1,
	UR_ELE_RULEID = 2,
	UR_ELE_TIMESTAMP = 3,
	UR_ELE_VALIDITY = 4,
	UR_ELE_CONDITION = 5,
	UR_ELE_RULES = 6,
	UR_ELE_GLOBAL_VARS = 7,
};

enum ur_domain_id {
	UR_DOMAIN_DRM = 0,
	UR_DOMAIN_RENDERER = 1,
	UR_DOMAIN_RIPPER = 2,
	UR_DOMAIN_BURNER = 3,
	UR_DOMAIN_LCM1 = 4,
	UR_DOMAIN_LCM2 = 5,
	UR_DOMAIN_LCM3 = 6,
	UR_DOMAIN_LCM4 = 7,
	UR_DOMAIN_LCM5 = 8,
	UR_DOMAIN_EXPORTER = 9,
};

enum ur_domain_elements {
	UR_ELE_DOMAIN_ID = 0,
	UR_ELE_DOMAIN_RULE = 1,
	UR_ELE_DOMAIN_INVARS = 2,
	UR_ELE_DOMAIN_OVH = 3,
};

enum ur_lcm_condition_id {
	UR_LCM_CONDITION_CI = 0,
	UR_LCM_CONDITION_CO = 1,
	UR_LCM_CONDITION_MOVE = 2,
};

enum ur_exporter_condition_id {
	UR_EXPORTER_CONDITION_OMGII = 0,
};

enum ur_vars_element {
	UR_ELE_VAR_ID = 0,
	UR_ELE_VAR_VALUE = 1,
};

#endif /* TSALWRAP_DRM_H */
