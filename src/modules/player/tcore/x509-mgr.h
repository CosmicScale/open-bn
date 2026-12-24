/*
 * Printing of the X.509 module of the OpenMG certificates (x509-mgr.c). Its types, encoders, decoders and releases
 * are declared in asn_x509.h, the snacc runtime in snacc.h.
 */
#ifndef X509_MGR_H
#define X509_MGR_H

#include <stdio.h>
#include <setjmp.h>

#include "snacc.h"
#include "asn_x509.h"

void PrintAlgorithmIdentifier(FILE *f, AlgorithmIdentifier *v, unsigned short indent);
void PrintTime(FILE *f, Time *v, unsigned short indent);
void PrintExtension(FILE *f, Extension *v, unsigned short indent);
void PrintAttributeSetOf(FILE *f, AttributeSetOf *v, unsigned short indent);
void PrintAttributeTypeAndValue(FILE *f, AttributeTypeAndValue *v, unsigned short indent);
void PrintValidity(FILE *f, Validity *v, unsigned short indent);
void PrintSubjectPublicKeyInfo(FILE *f, SubjectPublicKeyInfo *v, unsigned short indent);
void PrintExtensions(FILE *f, Extensions *v, unsigned short indent);
void PrintRelativeDistinguishedName(FILE *f, RelativeDistinguishedName *v, unsigned short indent);
void PrintRDNSequence(FILE *f, RDNSequence *v, unsigned short indent);
void PrintName(FILE *f, Name *v, unsigned short indent);
void PrintTBSCertificate(FILE *f, TBSCertificate *v, unsigned short indent);
void PrintCertificate(FILE *f, Certificate *v, unsigned short indent);
void PrintAttribute(FILE *f, Attribute *v, unsigned short indent);
void PrintECDSA_Sig_Value(FILE *f, struct ECDSA_Sig_Value *v, unsigned short indent);

#endif /* X509_MGR_H */
