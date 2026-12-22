/*
 * Big-endian reads and writes of the 16- and 32-bit values of the OpenMG data, on a little-endian host.
 */
#include <sys/types.h>

#include "tc_misc.h"

/* Copies the 2 bytes of src to dst in the reverse order. */
static void copy_reverse2(u_char *dst, u_char *src)
{
	dst[0] = src[1];
	dst[1] = src[0];
}

/* Copies the 4 bytes of src to dst in the reverse order. */
static void copy_reverse4(u_char *dst, u_char *src)
{
	dst[0] = src[3];
	dst[1] = src[2];
	dst[2] = src[1];
	dst[3] = src[0];
}

/* Reads the big-endian 16-bit value at p. */
u_short BE_Read2(u_char *p)
{
	u_short val;

	copy_reverse2((u_char *)&val, p);
	return val;
}

/* Reads the big-endian 32-bit value at p. */
u_int BE_Read4(u_char *p)
{
	u_int val;

	copy_reverse4((u_char *)&val, p);
	return val;
}

/* Writes val at p as a big-endian 16-bit value. */
void BE_Write2(u_char *p, u_short val)
{
	copy_reverse2(p, (u_char *)&val);
}

/* Writes val at p as a big-endian 32-bit value. */
void BE_Write4(u_char *p, u_int val)
{
	copy_reverse4(p, (u_char *)&val);
}
