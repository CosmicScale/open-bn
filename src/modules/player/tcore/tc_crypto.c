/*
 * DES-CBC encryption with a zero IV, in place, of a buffer of whole 8-byte blocks.
 */
#include <string.h>

#include "tc_crypto.h"

/* XORs the 8 bytes of src into dst. */
static void exclusive_or_block(unsigned char *src, unsigned char *dst)
{
	int i;

	for (i = 0; i < 8; i++)
		dst[i] ^= src[i];
}

/* Encrypts one block in place, chained to the previous one by iv, and makes it the next iv. */
static void enc_block_des_cbc(unsigned char *iv, unsigned char *block, unsigned long *ks)
{
	exclusive_or_block(iv, block);
	des(block, block, ks, EN0);
	memcpy(iv, block, 8);
}

/* Encrypts the len bytes of buf in place with key; len is a multiple of 8. */
void tc_enc_des_cbc(unsigned char *key, char *buf, unsigned int len)
{
	unsigned long ks[32];
	unsigned char iv[8];
	unsigned char *p;
	unsigned char *end;

	memset(iv, 0, sizeof(iv));
	deskey(key, ks);
	for (p = (unsigned char *)buf, end = p + len; p < end; p += 8)
		enc_block_des_cbc(iv, p, ks);
}
