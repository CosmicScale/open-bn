/*
 * Printing of the usage right wrapping (urwrap.c). The encoder, the decoder and the release are declared in asn_ur.h,
 * the snacc runtime in snacc.h.
 */
#ifndef URWRAP_H
#define URWRAP_H

#include <stdio.h>
#include <setjmp.h>

#include "snacc.h"
#include "asn_ur.h"
#include "ur.h"

void PrintUsageRightWrapping(FILE *f, UsageRightWrapping *v, unsigned short indent);

#endif /* URWRAP_H */
