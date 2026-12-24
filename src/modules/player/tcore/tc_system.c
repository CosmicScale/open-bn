/*
 * The file system calls of the OpenMG core: open, seek, read, write, close and unlink, each logging
 * errno when it fails and returning the result of the call with errno preserved.
 */
#include <errno.h>
#include <fcntl.h>
#include <sys/types.h>
#include <unistd.h>

#include "tc_log.h"
#include "tc_system.h"

int tc_open_rdonly(const char *path)
{
	int fd;
	int saved_errno;

	if ((fd = open(path, O_RDONLY, 0)) == -1) {
		saved_errno = errno;
		write_log(TC_LOG_ERR, "%s() errno = [%d]", __FUNCTION__, errno);
		errno = saved_errno;
	}
	return fd;
}

int tc_open_wronly(const char *path)
{
	int fd;
	int saved_errno;

	if ((fd = creat(path, 0666)) == -1) {
		saved_errno = errno;
		write_log(TC_LOG_ERR, "%s() errno = [%d]", __FUNCTION__, errno);
		errno = saved_errno;
	}
	return fd;
}

/* Creates the file, failing if it exists. */
int tc_open_newwronly(const char *path)
{
	int fd;
	int saved_errno;

	if ((fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_TRUNC, 0666)) == -1) {
		saved_errno = errno;
		write_log(TC_LOG_ERR, "%s() errno = [%d]", __FUNCTION__, errno);
		errno = saved_errno;
	}
	return fd;
}

/* Opens the file for reading and writing, created or truncated to empty. */
int tc_open_rdwr(const char *path)
{
	int fd;
	int saved_errno;

	if ((fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0666)) == -1) {
		saved_errno = errno;
		write_log(TC_LOG_ERR, "%s() errno = [%d]", __FUNCTION__, errno);
		errno = saved_errno;
	}
	return fd;
}

off_t tc_lseek_set(int fd, off_t offset)
{
	off_t pos;
	int saved_errno;

	if ((pos = lseek(fd, offset, SEEK_SET)) == -1) {
		saved_errno = errno;
		write_log(TC_LOG_ERR, "%s() errno = [%d]", __FUNCTION__, errno);
		errno = saved_errno;
	}
	return pos;
}

off_t tc_lseek_cur(int fd, off_t offset)
{
	off_t pos;
	int saved_errno;

	if ((pos = lseek(fd, offset, SEEK_CUR)) == -1) {
		saved_errno = errno;
		write_log(TC_LOG_ERR, "%s() errno = [%d]", __FUNCTION__, errno);
		errno = saved_errno;
	}
	return pos;
}

off_t tc_lseek_end(int fd, off_t offset)
{
	off_t pos;
	int saved_errno;

	if ((pos = lseek(fd, offset, SEEK_END)) == -1) {
		saved_errno = errno;
		write_log(TC_LOG_ERR, "%s() errno = [%d]", __FUNCTION__, errno);
		errno = saved_errno;
	}
	return pos;
}

ssize_t tc_read(int fd, void *buf, size_t count)
{
	ssize_t ret;
	int saved_errno;

	if ((ret = read(fd, buf, count)) == -1) {
		saved_errno = errno;
		write_log(TC_LOG_ERR, "%s() errno = [%d]", __FUNCTION__, errno);
		errno = saved_errno;
	}
	return ret;
}

ssize_t tc_write(int fd, const void *buf, size_t count)
{
	ssize_t ret;
	int saved_errno;

	if ((ret = write(fd, buf, count)) == -1) {
		saved_errno = errno;
		write_log(TC_LOG_ERR, "%s() errno = [%d]", __FUNCTION__, errno);
		errno = saved_errno;
	}
	return ret;
}

int tc_close(int fd)
{
	int ret;
	int saved_errno;

	if ((ret = close(fd)) == -1) {
		saved_errno = errno;
		write_log(TC_LOG_ERR, "%s() errno = [%d]", __FUNCTION__, errno);
		errno = saved_errno;
	}
	return ret;
}

int tc_unlink(const char *path)
{
	int ret;
	int saved_errno;

	if ((ret = unlink(path)) == -1) {
		saved_errno = errno;
		write_log(TC_LOG_ERR, "%s() errno = [%d]", __FUNCTION__, errno);
		errno = saved_errno;
	}
	return ret;
}
