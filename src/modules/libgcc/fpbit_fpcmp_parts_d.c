/*
 * __fpcmp_parts_d: comparison of two unpacked doubles, fp-bit.c (L_fpcmp_parts_df).
 *
 * FINE_GRAINED_LIBRARIES and the L_ macro are the -D options of the libgcc build; the lines
 * after them are those config/mips/t-eelinux writes at the head of the generated dp-bit.c.
 */

#define FINE_GRAINED_LIBRARIES
#define L_fpcmp_parts_df
#ifdef __MIPSEL__
#define FLOAT_BIT_ORDER_MISMATCH
#endif
#define US_SOFTWARE_GOFAST
#include "../../../ref/gcc-2.95.2/fp-bit.c"
