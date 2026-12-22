/*
 * The evaluation of the condition of a usage right: a program of the stack machine of the SAL over the
 * rule parameters of the usage right and of the track.
 */
#include <netinet/in.h>
#include "tc_types.h"
#include "tsalwrap_drm.h"
#include "ri_elm.h"
#include "tc_log.h"
#include "ri_status_types.h"
#include <string.h>
#include <stdio.h>

#define ELM_PARAM_TAG 0x80000000
#define RP_TO_ELM(p_rp) (((elm_t)(p_rp) >> 2) | ELM_PARAM_TAG)
#define ELM_TO_RP(elm) ((rule_param_t *)((elm) << 2))

/* The IDs of the parameters the program makes, of the current time, and the two booleans. */
#define PARAM_ID_TEMP ntohl(0x4c544d50) /* 'PMTL' */
#define PARAM_ID_CURRENT_TIME 0x75636474 /* 'ucdt' */
#define PARAM_ID_TRUE 0x74727565 /* 'true' */
#define PARAM_ID_FALSE 0x666c7365 /* 'flse' */

static rule_param_t *i_find_param(u_int32_t id, rule_params_set_t *p_rps);

/* Makes p_rp the next integer parameter of rpbuff. */
#define NEW_INT_PARAM()                               \
	{                                             \
		p_rp = &rpbuff[rp_point++];           \
		p_rp->id = PARAM_ID_TEMP;             \
		p_rp->saltype = TC_ELM_TYPE_ARBITINT; \
		p_rp->size = sizeof(p_rp->data.value); \
	}

/*
 * Pops the two integer operands of a binary operator into p_rp_param0 and p_rp_param1, and pushes the result of
 * expr as a new integer parameter. The current time is read when it is used.
 */
#define BINARY_INT_OP(expr)                                                                                    \
	line = __LINE__;                                                                                       \
	p_rp_param0 = ELM_TO_RP(*--sp);                                                                        \
	p_rp_param1 = ELM_TO_RP(tos);                                                                          \
	if (p_rp_param0->saltype != TC_ELM_TYPE_ARBITINT || p_rp_param1->saltype != TC_ELM_TYPE_ARBITINT) {    \
		write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, line);                       \
		return TC_FALSE;                                                                               \
	}                                                                                                      \
	NEW_INT_PARAM();                                                                                       \
	if (p_rp_param0->id == PARAM_ID_CURRENT_TIME) {                                                        \
		p_rp_param0->data.value = time(NULL);                                                          \
	}                                                                                                      \
	if (p_rp_param1->id == PARAM_ID_CURRENT_TIME) {                                                        \
		p_rp_param1->data.value = time(NULL);                                                          \
	}                                                                                                      \
	p_rp->data.value = (expr);                                                                             \
	tos = RP_TO_ELM(p_rp)

/*
 * Runs the program p_cond (cond_siz bytes) over the rule parameters p_rps. Returns TC_TRUE if it leaves the
 * integer TC_TRUE on the stack, TC_FALSE, logged with the line, otherwise or if it is malformed.
 */
tc_bool_t ri_evaluate_rule(u_char *p_cond, size_t cond_siz, rule_params_set_t *p_rps)
{
	int i;

	int rp_point = 0;
	elm_t stack[64];
	elm_t *sp = stack;
	elm_t tos = 0;
	u_int *s;
	u_int *seqend;
	rule_param_t rpbuff[64];
	rule_param_t *p_rp;
	rule_param_t *p_rp_param0;
	rule_param_t *p_rp_param1;
	int line;

	s = (u_int *)p_cond;
	seqend = (u_int *)(p_cond + cond_siz);
	while (s < seqend) {
		/*
		 * The byte code is big-endian: an operator, or the ID of an operand.
		 * Every operator leaves its result in tos.
		 */
		switch (ntohl(*s)) {
		case UR_NOP:
			break;
		case UR_AND:
			BINARY_INT_OP(p_rp_param0->data.value & p_rp_param1->data.value);
			break;
		case UR_OR:
			BINARY_INT_OP(p_rp_param0->data.value | p_rp_param1->data.value);
			break;
		case UR_EQUAL:
			p_rp_param0 = ELM_TO_RP(*--sp);
			p_rp_param1 = ELM_TO_RP(tos);
			if (p_rp_param0->saltype != p_rp_param1->saltype) {
				/* The operands of an equality have the same type. */

				write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
				return TC_FALSE;
			}

			p_rp = &rpbuff[rp_point++];
			p_rp->id = PARAM_ID_TEMP;
			p_rp->saltype = TC_ELM_TYPE_ARBITINT;
			p_rp->size = sizeof(p_rp->data.value);
			if (p_rp_param0->saltype == TC_ELM_TYPE_STRING) {
				p_rp->data.value =
				    memcmp(p_rp_param0->data.p_str, p_rp_param1->data.p_str, p_rp_param0->size) == 0;
				/* strings of the same size */
			} else {
				/* integers */
				p_rp->data.value = p_rp_param0->data.value == p_rp_param1->data.value;
			}

			tos = RP_TO_ELM(p_rp);
			break;
		case UR_LESS:
			BINARY_INT_OP(p_rp_param0->data.value < p_rp_param1->data.value);
			break;
		case UR_GREATER:
			BINARY_INT_OP(p_rp_param0->data.value > p_rp_param1->data.value);
			break;
		case UR_LESSEQUAL:
			BINARY_INT_OP(p_rp_param0->data.value <= p_rp_param1->data.value);
			break;
		case UR_GREATEREQUAL:
			BINARY_INT_OP(p_rp_param0->data.value >= p_rp_param1->data.value);
			break;
		case UR_IN: {
			int datawidth;
			int r;
			/* An integer: whether tos is one of the entries of the string below it. */
			p_rp = &rpbuff[rp_point++];
			p_rp->id = PARAM_ID_TEMP;
			p_rp->saltype = TC_ELM_TYPE_ARBITINT;
			p_rp->size = sizeof(p_rp->data.value);
			p_rp_param0 = ELM_TO_RP(*--sp);
			p_rp_param1 = ELM_TO_RP(tos);
			if (ntohl(*s) == UR_IN)
				datawidth = 8;
			else
				datawidth = 8;
			for (i = 0; i < p_rp_param0->size / datawidth; i++) {
				/* compare one entry */
				r = memcmp(p_rp_param0->data.p_str + i * datawidth, p_rp_param1->data.p_str, datawidth);
				if (r == 0) {
					p_rp->data.value = TC_TRUE;
					break;
				}
			}
			if (i >= p_rp_param0->size / datawidth)
				p_rp->data.value = TC_FALSE; /* not found */
			tos = RP_TO_ELM(p_rp);
			break;
		}

		default:
			/*
			 * An operand: tos is pushed and the operand becomes tos.
			 */
			*sp++ = tos;
			if (ntohl(*s) == PARAM_ID_TRUE
			    || ntohl(*s) == PARAM_ID_FALSE) { /* A boolean is pushed as an integer. */
				p_rp = &rpbuff[rp_point++];
				p_rp->id = PARAM_ID_TEMP;
				p_rp->saltype = TC_ELM_TYPE_ARBITINT;
				p_rp->size = sizeof(p_rp->data.value);
				if (ntohl(*s) == PARAM_ID_TRUE)
					p_rp->data.value = TC_TRUE;
				else {
					/* 'flse' */
					p_rp->data.value = TC_FALSE;
				}

			} else if (ntohl(*s) == PARAM_ID_CURRENT_TIME) {
				p_rp = &rpbuff[rp_point++];
				p_rp->id = PARAM_ID_TEMP;
				p_rp->saltype = TC_ELM_TYPE_ARBITINT;
				p_rp->size = sizeof(p_rp->data.value);
				p_rp->data.value = time(NULL);
			} else {
				/* A parameter of the usage right or of the track. */
				p_rp = i_find_param(ntohl(*s), p_rps);
				if (p_rp == NULL) {
					/* An unknown parameter. */

					write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
					return TC_FALSE;
				}
			}

			tos = RP_TO_ELM(p_rp);

			break;
		}
		s++;
	}
	p_rp = ELM_TO_RP(tos);
	/*
	 * The program has run: its result, an integer, is the parameter on top of the stack.
	 */
	if (p_rp->saltype != TC_ELM_TYPE_ARBITINT) {
		/* Not an integer. */

		write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
		return TC_FALSE;
	}

	if (p_rp->data.value == TC_TRUE) {
		/*
		 * The condition holds.
		 *
		 * Nothing is left to release: the parameters the program
		 * made are in rpbuff, on the stack of this call, and the
		 * others belong to p_rps.
		 */

		return TC_TRUE;
	}

	/* The condition does not hold. */
	write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
	return TC_FALSE;
}

/*
 * Returns the parameter id of p_rps, or NULL.
 */
static rule_param_t *i_find_param(u_int32_t id, rule_params_set_t *p_rps)
{
	int i;
	int pos;
	rule_param_t *p_rp;

	pos = 0;
	for (i = 0; i < p_rps->numofparam; i++) {
		p_rp = (rule_param_t *)((char *)p_rps->data + pos);
		if (p_rp->id == id) {
			return p_rp;
		}
		/*
		 * The next parameter follows the data of this one, padded to four bytes.
		 */
		pos += (p_rp->size + RULE_PARAM_HEADER_SIZE + 3) / 4 * 4;
	}

	/* no parameter has the ID */

	return NULL;
}
