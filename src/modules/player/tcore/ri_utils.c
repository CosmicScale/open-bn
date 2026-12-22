/*
 * Utilities of the right interpreter.
 */
#include "tc_types.h"
#include "asn_ur.h"
#include "tc_log.h"
#include <string.h>

/*
 * Converts the ASN.1 GeneralizedTime *generalized_time_p to *time_p. The time is UTC, written
 * "YYYYMMDDHHMMSSZ" or, with a fraction of a second that is ignored, "YYYYMMDDHHMMSS.fffZ".
 * Returns TC_FALSE, logged with the line of the check that failed, if the time is malformed or
 * out of the range of time_t.
 *
 * Every check logs and returns on its own.
 */
tc_bool_t ri_decode_time(const GeneralizedTime *generalized_time_p, time_t *time_p)
{
	struct tm t;
	char *pos;
	int line;

/*
 * Decodes the len decimal digits at pos into field and moves pos past them; on a character that is
 * not a digit, logs the line of the field and returns TC_FALSE.
 */
#define ISDIGIT(c) ((unsigned char)(c) - '0' < 10U)
#define DECODE_FIELD(field, len)                                                              \
	{                                                                                     \
		off_t _offset;                                                                \
		line = __LINE__;                                                              \
		field = 0;                                                                    \
		for (_offset = 0; _offset < len; _offset++) {                                 \
			if (!ISDIGIT(pos[_offset])) {                                         \
				write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, line); \
				return TC_FALSE;                                              \
			}                                                                     \
			field *= 10;                                                          \
			field += pos[_offset] - '0';                                          \
		}                                                                             \
		pos += len;                                                                   \
	}

	if (generalized_time_p->octetLen != 15 && generalized_time_p->octetLen != 19) {
		/*
		 * Neither form.
		 */
		write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
		    /* the line of the failing check */
		    __LINE__);
		return TC_FALSE;
	}
	/* The date and the time proper are all digits. */
	for (pos = generalized_time_p->octs; pos < generalized_time_p->octs + 14; pos++) {
		if (!ISDIGIT(*pos)) {
			/* Not a digit. */

			write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
			    /* the line of the failing check */
			    __LINE__);
			return TC_FALSE;
		}
	}

	pos = generalized_time_p->octs;

	memset(&t, 0, sizeof(t));
	DECODE_FIELD(t.tm_year, 4);
	if (t.tm_year < 1900) {
		/* Before the epoch of struct tm. */

		write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
		    /* the line of the failing check */
		    __LINE__);
		return TC_FALSE;
	}
	t.tm_year -= 1900;
	DECODE_FIELD(t.tm_mon, 2);
	if (t.tm_mon <= 0) {
		/* Months count from 1. */

		write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
		    /* the line of the failing check */
		    __LINE__);
		return TC_FALSE;
	}
	t.tm_mon -= 1;
	DECODE_FIELD(t.tm_mday, 2);
	DECODE_FIELD(t.tm_hour, 2);
	DECODE_FIELD(t.tm_min, 2);
	DECODE_FIELD(t.tm_sec, 2);

	*time_p = timegm(&t);
	if (*time_p == (time_t)-1) {
		/* Out of the range of time_t. */

		write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
		    /* the line of the failing check */
		    __LINE__);
		return TC_FALSE;
	}

	return TC_TRUE;
}
