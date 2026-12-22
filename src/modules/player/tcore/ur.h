/*
 * Printing of the usage right module (ur.c). Its types, encoders, decoders and releases are declared in asn_ur.h.
 */
#ifndef UR_H
#define UR_H

#include <stdio.h>

#include "snacc.h"
#include "asn_ur.h"

void PrintUsageRightSeqOf1(FILE *f, UsageRightSeqOf1 *v, unsigned short indent);
void PrintTSignaturePart(FILE *f, TSignaturePart *v, unsigned short indent);
void PrintUsageRulesSeqOf(FILE *f, UsageRulesSeqOf *v, unsigned short indent);
void PrintUsageRightSeqOf(FILE *f, UsageRightSeqOf *v, unsigned short indent);
void PrintValueTypeSeqOf(FILE *f, ValueTypeSeqOf *v, unsigned short indent);
void PrintValueType(FILE *f, ValueType *v, unsigned short indent);
void PrintAssocListSeq(FILE *f, AssocListSeq *v, unsigned short indent);
void PrintAssocList(FILE *f, AssocList *v, unsigned short indent);
void PrintUsageRules(FILE *f, UsageRules *v, unsigned short indent);
void PrintRightDataSeqOf(FILE *f, RightDataSeqOf *v, unsigned short indent);
void PrintRightData(FILE *f, RightData *v, unsigned short indent);
void PrintUsageRight(FILE *f, UsageRight *v, unsigned short indent);

#endif /* UR_H */
