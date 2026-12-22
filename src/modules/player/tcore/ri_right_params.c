/*
 * The invariables of a usage right: rule parameters for ri_right_rule.c, and the status of the right.
 */
#include "tc_types.h"
#include "ri.h"
#include "ri_elm.h"
#include "tc_log.h"
#include "ri_status_types.h"
#include <string.h>

/* The types of a rule parameter. */
#define PARAM_TYPE_INT 1
#define PARAM_TYPE_STR 2

/* The invariables of a usage right that make its status information. */
#define INFO_COPY_CAPABILITY 0x72637063 /* 'rcpc' */
#define INFO_MAX_COUNT_PLAY 0x72656370 /* 'recp' */
#define INFO_MAX_COUNT_CO 0x72656363 /* 'recc' */
#define INFO_PERIOD_PLAY_START 0x72657370 /* 'resp' */
#define INFO_PERIOD_PLAY_END 0x72656570 /* 'reep' */
#define INFO_PERIOD_PLAY_FROM_DOWNLOAD 0x72656470 /* 'redp' */
#define INFO_PERIOD_CO_START 0x72657363 /* 'resc' */
#define INFO_PERIOD_CO_END 0x72656563 /* 'reec' */
#define INFO_PERIOD_CO_FROM_DOWNLOAD 0x72656463 /* 'redc' */
#define INFO_DISPLAY 0x72646973 /* 'rdis' */
#define INFO_LEAF_ID 0x726c6566 /* 'rlef' */
/* Two more that are skipped: the binary keeps only where their names sort, not the names. */
#define INFO_SKIPPED_1 0x72637078 /* between 'rcpc' and 'rdis' */
#define INFO_SKIPPED_2 0x726c6578 /* past 'rlef' */

/* The bit numbers in the copy capability, and an item of the status information the usage right does not set. */
#define COPY_CAP_NETMD 3
#define COPY_CAP_PD 5
#define NOT_SET 0x7fffffff

typedef struct {
	u_int copy_capability;
	u_int mark_max_count_play;
	u_int mark_max_count_co;
	time_t mark_period_play_start;
	time_t mark_period_play_end;
	u_int mark_period_play_end_from_download;
	time_t mark_period_co_start;
	time_t mark_period_co_end;
	u_int mark_period_co_end_from_download;
} i_ur_info_t;

static tc_bool_t i_get_ur_info(AssocList *invariables, i_ur_info_t *ur_info_p);
static void i_init_ur_info(i_ur_info_t *ur_info);
static tc_bool_t i_find_rule(UsageRightWrapping *ur_p, AsnInt domain_id, UsageRules **rule_pp);
static tc_bool_t is_always_true(UsageRulesSeqOf *predicatesPart, int n);
static tc_bool_t is_always_false(UsageRulesSeqOf *predicatesPart, int n);

/*
 * Appends the invariables to the rule parameters *param_set_p at the offset *offset_p of their data,
 * advanced past them. Returns TC_OK, or TC_ERR_RIGHT_CORRUPT, logged, if a time does not decode.
 */
tc_result_t ri_extract_right_params(AssocList *invariables, rule_params_set_t *param_set_p, off_t *offset_p)
{
	u_int param_size;
	rule_param_t param;
	AssocListSeq *elmt;
	time_t valTime;

	/*
	 * Every parameter is its header, then its value padded to four bytes: the header is
	 * built in param and copied, the value copied after it.
	 *
	 * The count of the parameters is set first, and corrected for the lists.
	 */

	param_set_p->numofparam += invariables->count;

	/* One parameter for each invariable. */
	FOR_EACH_LIST_ELMT (elmt, invariables) {
		/* The name of the invariable is the ID of the parameter. */
		param.id = elmt->name;
		memset(param.filler, 0, sizeof(param.filler));

		switch (elmt->value->choiceId) {
		case VALUETYPE_VALINTEGER:
			/* An integer of four bytes. */
			param.saltype = PARAM_TYPE_INT;
			param.size = sizeof(AsnInt);
			memcpy((char *)param_set_p->data + *offset_p, &param, RULE_PARAM_HEADER_SIZE);
			*offset_p += RULE_PARAM_HEADER_SIZE;
			param_size = (param.size + 3) / 4 * 4;
			memset((char *)param_set_p->data + *offset_p, 0, param_size);
			memcpy((char *)param_set_p->data + *offset_p, &elmt->value->a.valInteger, param.size);
			*offset_p += param_size;
			break;

		case VALUETYPE_VALOCTETSTRING:
			param.saltype = PARAM_TYPE_STR;
			param.size = elmt->value->a.valOctetString->octetLen;
			memcpy((char *)param_set_p->data + *offset_p, &param, RULE_PARAM_HEADER_SIZE);
			*offset_p += RULE_PARAM_HEADER_SIZE;
			param_size = (param.size + 3) / 4 * 4;
			memset((char *)param_set_p->data + *offset_p, 0, param_size);
			memcpy((char *)param_set_p->data + *offset_p, elmt->value->a.valOctetString->octs, param.size);
			*offset_p += param_size;
			break;

		case VALUETYPE_VALBOOLEAN:
			param.saltype = PARAM_TYPE_INT;
			param.size = sizeof(AsnBool);
			memcpy((char *)param_set_p->data + *offset_p, &param, RULE_PARAM_HEADER_SIZE);
			*offset_p += RULE_PARAM_HEADER_SIZE;
			param_size = (param.size + 3) / 4 * 4;
			memset((char *)param_set_p->data + *offset_p, 0, param_size);
			memcpy((char *)param_set_p->data + *offset_p, &elmt->value->a.valBoolean, param.size);
			*offset_p += param_size;
			break;

		case VALUETYPE_VALTIME:
			if (ri_decode_time(elmt->value->a.valTime, &valTime) == TC_FALSE) {
				/*
				 * ri_decode_time() has logged the reason; the parameters
				 * written so far are left as they are.
				 */
				write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_RIGHT_CORRUPT,
				    __LINE__);
				return TC_ERR_RIGHT_CORRUPT;
			}

			param.saltype = PARAM_TYPE_INT;
			param.size = sizeof(time_t);
			memcpy((char *)param_set_p->data + *offset_p, &param, RULE_PARAM_HEADER_SIZE);
			*offset_p += RULE_PARAM_HEADER_SIZE;
			param_size = (param.size + 3) / 4 * 4;
			memset((char *)param_set_p->data + *offset_p, 0, param_size);
			memcpy((char *)param_set_p->data + *offset_p, &valTime, param.size);
			*offset_p += param_size;
			break;

		case VALUETYPE_VALLIST:
			/* Not a parameter. */
			param_set_p->numofparam--;
			break;
		}
	}

	/*
	 * *offset_p is past the last parameter.
	 */

	return TC_OK;
}

/*
 * Reads the status information of the decoded usage right *ur_p into *right_status_p: the
 * copy capability and the items of the DRM domain, the periods and counts of play from the
 * renderer domain and those of checkout from the first LCM domain. A period counted from the
 * download starts at the time stamp of the usage right. A domain whose rule is always true
 * must leave its items unset, one whose rule is always false has no count left.
 *
 * Returns TC_FALSE, logged, if the usage right is malformed.
 */
tc_bool_t ri_extract_right_info(UsageRightWrapping *ur_p, tc_right_status_t *right_status_p)
{
	i_ur_info_t ur_info;
	i_ur_info_t ur_info_bk;
	UsageRules *rule_p;

	/*
	 * The items of every domain are read over those of the DRM domain, the
	 * defaults of the usage right: ur_info_bk keeps them for the next domain.
	 *
	 */

	i_init_ur_info(&ur_info);

	/* The items of the usage right itself. */
	if (i_get_ur_info(ur_p->usageRight->rightData->invariables, &ur_info) == TC_FALSE) {
		/*
		 * i_get_ur_info() has logged the reason; this logs the step
		 * that failed.
		 */

		write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
		return TC_FALSE;
	}

	/* The copy capability is mandatory. */
	if (ur_info.copy_capability == NOT_SET) {
		/*
		 * Without it the usage right says nothing about
		 * checkout.
		 */

		write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
		    /* the line of the failing check */
		    __LINE__);
		return TC_FALSE;
	} else {
		/* To a NetMD device. */
		right_status_p->allow_checkout_netmd = ((u_char)ur_info.copy_capability >> COPY_CAP_NETMD) & 1;
		/* To a portable device without a clock. */
		right_status_p->allow_checkout_clockless_pd = ((u_char)ur_info.copy_capability >> COPY_CAP_PD) & 1;
	}

	/* The DRM domain. */
	if (i_find_rule(ur_p, UR_DOMAIN_DRM, &rule_p) != TC_FALSE) {
		if (i_get_ur_info(rule_p->invariables, &ur_info) == TC_FALSE) {
			/*
			 * i_get_ur_info() has logged the reason; this logs the
			 * step that failed.
			 */

			write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
			return TC_FALSE;
		}
	}
	ur_info_bk = ur_info;

	/* Play: the renderer domain. */
	if (i_find_rule(ur_p, UR_DOMAIN_RENDERER, &rule_p) != TC_FALSE) {
		if (i_get_ur_info(rule_p->invariables, &ur_info) == TC_FALSE) {
			/*
			 * i_get_ur_info() has logged the reason; this logs the
			 * step that failed.
			 */

			write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
			return TC_FALSE;
		}
	}

	/* A period counted from the download excludes a fixed one. */
	if (ur_info.mark_period_play_end_from_download != NOT_SET) {
		/* The fixed period must be unset. */
		if (ur_info.mark_period_play_start != NOT_SET || ur_info.mark_period_play_end != NOT_SET) {
			/*
			 * The usage right gives the period twice.
			 *
			 *
			 *
			 */

			write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
			    /* the line of the failing check */
			    __LINE__);
			return TC_FALSE;
		}
		{
			time_t download_time;
			if (ri_decode_time(&ur_p->usageRight->rightData->timeStamp, &download_time) == TC_FALSE) {
				/*
				 * ri_decode_time() has logged the reason; this logs
				 * the step that failed.
				 *
				 */

				write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
				return TC_FALSE;
			}

			right_status_p->play_period_start = download_time;
			right_status_p->play_period_end = download_time + ur_info.mark_period_play_end_from_download;
			/*
			 * The end may be past the range of a time_t: it is not checked.
			 */
		}
	} else {
		/* A fixed period, or none. */
		right_status_p->play_period_start = ur_info.mark_period_play_start;
		right_status_p->play_period_end = ur_info.mark_period_play_end;
	}
	right_status_p->play_total_times = ur_info.mark_max_count_play;
	right_status_p->play_remaining_times = ur_info.mark_max_count_play;

	if (is_always_true(rule_p->predicatesPart, 0) != TC_FALSE) {
		/* An unconditional play has no period and no count. */

		if (right_status_p->play_period_start != NOT_SET || right_status_p->play_period_end != NOT_SET
		    || right_status_p->play_total_times != NOT_SET || right_status_p->play_remaining_times != NOT_SET) {
			/*
			 * The usage right limits a play it allows
			 * unconditionally.
			 *
			 *
			 *
			 */
			write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
			    /* the line of the failing check */
			    __LINE__);
			return TC_FALSE;
		}

	} else if (is_always_false(rule_p->predicatesPart, 0) != TC_FALSE) {
		/* No play is left. */

		right_status_p->play_total_times = 0;
		right_status_p->play_remaining_times = 0;
	}
	/* Checkout: the first LCM domain, over the defaults. */
	ur_info = ur_info_bk;

	if (i_find_rule(ur_p, UR_DOMAIN_LCM1, &rule_p) != TC_FALSE) {
		if (i_get_ur_info(rule_p->invariables, &ur_info) == TC_FALSE) {
			/*
			 * i_get_ur_info() has logged the reason; this logs the
			 * step that failed.
			 */

			write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
			return TC_FALSE;
		}
	}

	/* As for play. */
	if (ur_info.mark_period_co_end_from_download != NOT_SET) {
		if (ur_info.mark_period_co_start != NOT_SET || ur_info.mark_period_co_end != NOT_SET) {
			/*
			 * The usage right gives the period twice.
			 *
			 *
			 *
			 */

			write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
			    /* the line of the failing check */
			    __LINE__);
			return TC_FALSE;
		}
		{
			time_t download_time;
			if (ri_decode_time(&ur_p->usageRight->rightData->timeStamp, &download_time) == TC_FALSE) {
				/*
				 * ri_decode_time() has logged the reason; this logs
				 * the step that failed.
				 *
				 */

				write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
				return TC_FALSE;
			}

			right_status_p->checkout_period_start = download_time;
			right_status_p->checkout_period_end = download_time + ur_info.mark_period_co_end_from_download;

			/* As for play, the end is not checked. */
		}
	} else {
		right_status_p->checkout_period_start = ur_info.mark_period_co_start;
		right_status_p->checkout_period_end = ur_info.mark_period_co_end;
	}
	right_status_p->checkout_total_times = ur_info.mark_max_count_co;
	right_status_p->checkout_remaining_times = ur_info.mark_max_count_co;

	if (is_always_true(rule_p->predicatesPart, 1) != TC_FALSE) {
		/* An unconditional checkout has no period and no count. */

		if (right_status_p->checkout_period_start != NOT_SET || right_status_p->checkout_period_end != NOT_SET
		    || right_status_p->checkout_total_times != NOT_SET
		    || right_status_p->checkout_remaining_times != NOT_SET) {
			/*
			 * The usage right limits a checkout it allows
			 * unconditionally.
			 *
			 *
			 */
			write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
			    /* the line of the failing check */
			    __LINE__);
			return TC_FALSE;
		}

	} else if (is_always_false(rule_p->predicatesPart, 1) != TC_FALSE) {
		/* No checkout is left. */

		right_status_p->checkout_total_times = 0;
		right_status_p->checkout_remaining_times = 0;
	}

	/*
	 * *right_status_p holds the status information.
	 */

	return TC_TRUE;
}

/*
 * Reads the status information in the invariables over *ur_info_p. Returns TC_FALSE, logged, if malformed.
 */
static tc_bool_t i_get_ur_info(AssocList *invariables, i_ur_info_t *ur_info_p)
{
	AssocListSeq *elmt;

	/* Other invariables are rule parameters only. */

	FOR_EACH_LIST_ELMT (elmt, invariables) {
		/* Every item is checked for its type. */
		switch (elmt->name) {
		case INFO_DISPLAY:
		case INFO_LEAF_ID:
		case INFO_SKIPPED_1:
		case INFO_SKIPPED_2:
			/*
			 * Invariables of the usage right that are not part
			 * of the status information.
			 */
			break;

		case INFO_COPY_CAPABILITY:
			/*
			 * An octet string of one byte, a set of bits: see
			 * ri_extract_right_info().
			 *
			 *
			 *
			 */

			if (elmt->value->choiceId != VALUETYPE_VALOCTETSTRING) {
				/* Another type. */

				write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
				    /* the line of the failing check */
				    __LINE__);
				return TC_FALSE;
			}

			if (elmt->value->a.valOctetString->octetLen != 1) {
				/* Another length. */

				write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
				    /* the line of the failing check */
				    __LINE__);
				return TC_FALSE;
			}

			ur_info_p->copy_capability = elmt->value->a.valOctetString->octs[0];
			break;

		case INFO_MAX_COUNT_PLAY:
			/* An integer. */
			if (elmt->value->choiceId != VALUETYPE_VALINTEGER) {
				/* Another type. */

				write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
				    /* the line of the failing check */
				    __LINE__);
				return TC_FALSE;
			}

			ur_info_p->mark_max_count_play = elmt->value->a.valInteger;
			break;

		case INFO_MAX_COUNT_CO:
			if (elmt->value->choiceId != VALUETYPE_VALINTEGER) {
				/* Another type. */

				write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
				    /* the line of the failing check */
				    __LINE__);
				return TC_FALSE;
			}

			ur_info_p->mark_max_count_co = elmt->value->a.valInteger;
			break;

		case INFO_PERIOD_PLAY_START:
			if (elmt->value->choiceId != VALUETYPE_VALTIME) {
				/* Another type. */

				write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
				    /* the line of the failing check */
				    __LINE__);
				return TC_FALSE;
			}

			if (ri_decode_time(elmt->value->a.valTime, &ur_info_p->mark_period_play_start) == TC_FALSE) {
				/* ri_decode_time() has logged the reason. */

				write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
				return TC_FALSE;
			}
			break;

		case INFO_PERIOD_PLAY_END:
			/* A time. */
			if (elmt->value->choiceId != VALUETYPE_VALTIME) {
				/* Another type. */

				write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
				    /* the line of the failing check */
				    __LINE__);
				return TC_FALSE;
			}

			if (ri_decode_time(elmt->value->a.valTime, &ur_info_p->mark_period_play_end) == TC_FALSE) {
				/* ri_decode_time() has logged the reason. */

				write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
				return TC_FALSE;
			}
			break;

		case INFO_PERIOD_PLAY_FROM_DOWNLOAD:
			/* An integer, in seconds. */
			if (elmt->value->choiceId != VALUETYPE_VALINTEGER) {
				/* Another type. */

				write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
				    /* the line of the failing check */
				    __LINE__);
				return TC_FALSE;
			}

			ur_info_p->mark_period_play_end_from_download = elmt->value->a.valInteger;
			/* Counted from the time stamp of the usage right. */
			break;

		case INFO_PERIOD_CO_START:
			if (elmt->value->choiceId != VALUETYPE_VALTIME) {
				/* Another type. */

				write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
				    /* the line of the failing check */
				    __LINE__);
				return TC_FALSE;
			}

			if (ri_decode_time(elmt->value->a.valTime, &ur_info_p->mark_period_co_start) == TC_FALSE) {
				/* ri_decode_time() has logged the reason. */

				write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
				return TC_FALSE;
			}
			break;

		case INFO_PERIOD_CO_END:
			/* A time. */
			if (elmt->value->choiceId != VALUETYPE_VALTIME) {
				/* Another type. */

				write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
				    /* the line of the failing check */
				    __LINE__);
				return TC_FALSE;
			}

			if (ri_decode_time(elmt->value->a.valTime, &ur_info_p->mark_period_co_end) == TC_FALSE) {
				/* ri_decode_time() has logged the reason. */

				write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
				return TC_FALSE;
			}
			break;

		case INFO_PERIOD_CO_FROM_DOWNLOAD:
			/* An integer, in seconds. */
			if (elmt->value->choiceId != VALUETYPE_VALINTEGER) {
				/* Another type. */

				write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
				    /* the line of the failing check */
				    __LINE__);
				return TC_FALSE;
			}

			ur_info_p->mark_period_co_end_from_download = elmt->value->a.valInteger;
			break;
		}
	}

	/*
	 * Nothing else is part of the status information.
	 */
	return TC_TRUE;
}

/* Sets every item of the status information *ur_info to unset, for i_get_ur_info() and the
   domains to read over. */
static void i_init_ur_info(i_ur_info_t *ur_info)
{
	/* The copy capability is mandatory: it stays unset only in a malformed usage right. */
	ur_info->copy_capability = NOT_SET;

	/* The others are optional. */
	ur_info->mark_max_count_play = NOT_SET;
	ur_info->mark_max_count_co = NOT_SET;
	ur_info->mark_period_play_start = NOT_SET;
	ur_info->mark_period_play_end = NOT_SET;
	ur_info->mark_period_play_end_from_download = NOT_SET;
	ur_info->mark_period_co_start = NOT_SET;
	ur_info->mark_period_co_end = NOT_SET;
	ur_info->mark_period_co_end_from_download = NOT_SET;
}

/*
 * Finds the rule of the domain domain_id in the usage right *ur_p, into *rule_pp. Returns TC_FALSE,
 * logged, if there is none; *rule_pp is then left as it is.
 */
static tc_bool_t i_find_rule(UsageRightWrapping *ur_p, AsnInt domain_id, UsageRules **rule_pp)
{
	UsageRules *elmt;

	/* At most one rule for each domain. */

	FOR_EACH_LIST_ELMT (elmt, ur_p->usageRight->rightData->usageRules) {
		/* Found. */
		if (elmt->domainID == domain_id) {
			*rule_pp = elmt;
			return TC_TRUE;
		}
	}

	/* No rule. */

	write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
	    /* the line of the failing check */
	    __LINE__);
	return TC_FALSE;
}

/*
 * Tells whether the predicate n of a rule (past the last, the last one) is the expression "true".
 */
static tc_bool_t is_always_true(UsageRulesSeqOf *predicatesPart, int n)
{
	Expression *elmt = NULL;

	/*
	 * The predicates are counted from 0.
	 */
	FOR_EACH_LIST_ELMT (elmt, predicatesPart) {
		if (n == 0)
			break;
		n--;
	}

	if (elmt->octetLen == 4 && memcmp(elmt->octs, "true", 4) == 0)
		return TC_TRUE;

	return TC_FALSE;
}

/*
 * The same for the expression "false", which the usage rules write "flse".
 */
static tc_bool_t is_always_false(UsageRulesSeqOf *predicatesPart, int n)
{
	Expression *elmt = NULL;

	/*
	 * The predicates are counted from 0.
	 */
	FOR_EACH_LIST_ELMT (elmt, predicatesPart) {
		if (n == 0)
			break;
		n--;
	}

	if (elmt->octetLen == 4 && memcmp(elmt->octs, "flse", 4) == 0)
		return TC_TRUE;

	return TC_FALSE;
}
