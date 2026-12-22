/*
 * Big-endian reads and writes of the 16- and 32-bit values of the OpenMG data (tc_misc.c).
 */
#ifndef TC_MISC_H
#define TC_MISC_H

#include <sys/types.h>

u_short BE_Read2(u_char *p);
u_int BE_Read4(u_char *p);
void BE_Write2(u_char *p, u_short val);
void BE_Write4(u_char *p, u_int val);

#endif /* TC_MISC_H */
