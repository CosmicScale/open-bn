/*
 * Tests of the sine table of the gm layer (src/gfx/gmtrig.cpp): the table
 * written by tools/gen_sin_table.py against the formula computed here with
 * the console's libm, bit for bit.
 */

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "unity.h"
#include "gfx/gmtrig.h"
#include "support/testutil.h"

static unsigned int bits(float f)
{
	unsigned int u;

	memcpy(&u, &f, sizeof(u));
	return u;
}

void setUp(void)
{}

void tearDown(void)
{}

/* The quarter wave: angles 0..0x4000 read the table entries 0..16384. */
static void test_table_matches_formula(void)
{
	int i;
	char msg[96];

	for (i = 0; i < 16385; i++) {
		float want = (float)sin((float)i * 1.5707963267948966 / 16385.0);
		float got = gmGetTableSin(i);

		if (bits(got) != bits(want)) {
			sprintf(msg, "entry %d: table %08x, formula %08x", i, bits(got), bits(want));
			TEST_FAIL_MESSAGE(msg);
		}
	}
}

/* The other quarters of the turn, negative angles and the cosine fold onto
   the same entries. */
static void test_other_quarters(void)
{
	TEST_ASSERT_EQUAL_HEX32(bits(gmGetTableSin(0x4000)), bits(gmGetTableSin(0x4000 + 0x10000)));
	TEST_ASSERT_EQUAL_HEX32(bits(gmGetTableSin(0x1234)), bits(gmGetTableSin(0x8000 - 0x1234)));
	TEST_ASSERT_EQUAL_HEX32(bits(-gmGetTableSin(0x1234)), bits(gmGetTableSin(0x8000 + 0x1234)));
	TEST_ASSERT_EQUAL_HEX32(bits(-gmGetTableSin(0x1234)), bits(gmGetTableSin(-0x1234)));
	TEST_ASSERT_EQUAL_HEX32(bits(gmGetTableSin(0x1234 + 0x4000)), bits(gmGetTableCos(0x1234)));
}

/* crt1 calls main, which is bn's: the link wraps it (ld --wrap main). */
extern "C" int __wrap_main(int, char **)
{
	startTests();
	UNITY_BEGIN();
	RUN_TEST(test_table_matches_formula);
	RUN_TEST(test_other_quarters);
	return UNITY_END();
}
