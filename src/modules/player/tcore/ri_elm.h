/*
 * The elements the rule programs of the usage rights work on: the types of a rule parameter (rule_param_t.saltype)
 * and an element of the stack of ri_evaluate_rule.
 */
#ifndef RI_ELM_H
#define RI_ELM_H

#include "tsalwrap.h"

/* An element of the stack: a rule parameter, tagged in the top bit, or an immediate value. */
typedef unsigned int elm_t;

enum tc_elm_type {
	TC_ELM_TYPE_IMMEDIATE = 0,
	TC_ELM_TYPE_ARBITINT = 1,
	TC_ELM_TYPE_STRING = 2,
	TC_ELM_TYPE_VECTOR = 3
};

#endif /* RI_ELM_H */
