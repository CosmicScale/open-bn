/*
 * The file system calls of the OpenMG core.
 */
#ifndef TC_SYSTEM_H
#define TC_SYSTEM_H

#include <sys/types.h>

int tc_open_rdonly(const char *path);
int tc_open_wronly(const char *path);
int tc_open_newwronly(const char *path);
int tc_open_rdwr(const char *path);
off_t tc_lseek_set(int fd, off_t offset);
off_t tc_lseek_cur(int fd, off_t offset);
off_t tc_lseek_end(int fd, off_t offset);
ssize_t tc_read(int fd, void *buf, size_t count);
ssize_t tc_write(int fd, const void *buf, size_t count);
int tc_close(int fd);
int tc_unlink(const char *path);

#endif /* TC_SYSTEM_H */
