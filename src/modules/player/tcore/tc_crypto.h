/*
 * DES-CBC encryption of the OpenMG core (tc_crypto.c).
 */
#ifndef TC_CRYPTO_H
#define TC_CRYPTO_H

#include "../../../../ref/d3des-5.09/d3des.h"

void tc_enc_des_cbc(unsigned char *key, char *buf, unsigned int len);

#endif /* TC_CRYPTO_H */
