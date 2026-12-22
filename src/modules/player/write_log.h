/* The encrypted log of the OpenMG core: messages go to syslog DES-encrypted and hex-encoded. */

#ifndef WRITE_LOG_H
#define WRITE_LOG_H

#include "tcore/tc_crypto.h"

void make_logkey(const unsigned char *src, unsigned int len, unsigned char *key);
void hex_enc(const unsigned char *src, unsigned int len, char *dst);
void write_log(int level, const char *format, ...);

#endif
