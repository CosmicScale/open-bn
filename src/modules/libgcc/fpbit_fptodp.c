/*
 * fptodp: float -> double conversion, the float copy of fp-bit.c (L_sf_to_df), goFast name.
 *
 * FINE_GRAINED_LIBRARIES and the L_ macro are the -D options of the libgcc build; the lines
 * after them are those config/mips/t-eelinux writes at the head of the generated fp-bit.c.
 */

#define FINE_GRAINED_LIBRARIES
#define L_sf_to_df
#define FLOAT
#ifdef __MIPSEL__
#define FLOAT_BIT_ORDER_MISMATCH
#endif
#define US_SOFTWARE_GOFAST
#include "../../../ref/gcc-2.95.2/fp-bit.c"
