/*
 * The memory stick seen through the mtools commands (mdir, mcopy, mattrib, ...) of /usr/bin (tc_msio_sub.c).
 */
#ifndef TC_MSIO_SUB_H
#define TC_MSIO_SUB_H

#include <stdio.h>
#include <limits.h>
#include <sys/time.h>

/* A path of the memory stick with its drive: "A:" and a path of up to PATH_MAX characters. */
#define TC_MSSUB_PATH_MAX (PATH_MAX + 2)

/* The attributes of a file of the memory stick, as mattrib shows them. */
#define TC_MSSUB_ATTR_HIDDEN 0x01
#define TC_MSSUB_ATTR_READONLY 0x02
#define TC_MSSUB_ATTR_SYSTEM 0x04
#define TC_MSSUB_ATTR_ARCHIVE 0x10
#define TC_MSSUB_ATTR_DIR 0x20

void tc_mssub_perror(const char *func, int code, const char *msg);
int tc_mssub_exec(char **argv);
int tc_mssub_popen(const char *command, const char *type, FILE **fp);
int tc_mssub_pclose(FILE *fp, int quiet);
int tc_mssub_getdrive(int unit, char *drive);
int tc_mssub_setattr(const char *path, int attr);
int tc_mssub_getattr(const char *path, int *attr);
int tc_mssub_getfileinfo(const char *path, char *name, int *size);
int tc_mssub_chk_lapsedtime(int mode, struct timeval *start, int *msec);

#endif /* TC_MSIO_SUB_H */
