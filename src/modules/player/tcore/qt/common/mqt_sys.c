/*
 * System calls of the QT library.
 */
#include <unistd.h>

#include "mqt_sys.h"

/* Reads size bytes from fd, retrying short reads; returns the bytes read (fewer at the end of the file) or the error
 * of read(). */
int mqtRead(int fd, char *buf, size_t size)
{
	size_t left = size;
	ssize_t n;

	if (size == 0) {
		return 0;
	}
	while (left > 0) {
		n = read(fd, buf, left);
		if (n < 0) {
			return n;
		}
		if (n == 0) {
			return size - left;
		}
		left -= n;
		buf += n;
	}
	return size;
}
