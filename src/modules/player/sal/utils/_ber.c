/*
 * BER length fields, shared by the SAL sources that include this file.
 */

/* Reads the length field at *pp and advances *pp past it; returns -1 for the indefinite form. */
int get_ber_length(u_char **pp)
{
	u_char *p = *pp;
	int len = 0;
	int i, n;

	if (*p < 0x80) {
		len = *p++;
	} else if (*p == 0x80) {
		p++;
		len = -1;
	} else {
		n = *p++ & 0x7f;
		for (i = 0; i < n; i++) {
			len = (len << 8) + *p++;
		}
	}
	*pp = p;
	return len;
}

/* Writes the length field of len at p, if p is not NULL; returns its size in bytes. */
int set_ber_length(u_char *p, u_int len)
{
	int i, n;

	if (len < 0x80) {
		if (p != NULL) {
			*p = len;
		}
		return 1;
	} else {
		u_int v = len;
		u_int div;

		for (n = 0, div = 1; v / div != 0; n++) {
			div <<= 8;
		}
		if (p != NULL) {
			*p++ = n | 0x80;
			div >>= 8;
			for (i = n - 1; i >= 0; i--) {
				*p++ = v / div;
				div >>= 8;
			}
		}
		return n + 1;
	}
}
