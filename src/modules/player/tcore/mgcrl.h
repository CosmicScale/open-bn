/*
 * The MagicGate CRL file of a memory stick (/HIFI/MGCRL.MSF).
 */
#ifndef MGCRL_H
#define MGCRL_H

#include <sys/types.h>

#include "tc_types.h"

/* The CRL file of the memory stick in the drive unit. */
typedef struct {
	/* 0x00 */ int unit;
} /* size = 0x4 */ MGCRL;

void MGCRL_create(MGCRL *mgcrl, int unit);
tc_bool_t MGCRL_IsExist(MGCRL *mgcrl);
tc_bool_t MGCRL_Write(MGCRL *mgcrl, tc_bool_t overwrite);

#endif /* MGCRL_H */
