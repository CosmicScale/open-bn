/*
 * BER length fields (X.690): short form below 128, long form 0x80 | n followed by n big-endian bytes.
 */
#ifndef BER_H
#define BER_H

#include <sys/types.h>

int get_ber_length(u_char **pp);
int set_ber_length(u_char *p, u_int len);

#endif
