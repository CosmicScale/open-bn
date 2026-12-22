/*
 * The attributes and the removal of the files of a memory stick (tc_ms_file.c).
 */
#ifndef TC_MS_FILE_H
#define TC_MS_FILE_H

/* The attributes of tc_ms_setattr() and tc_ms_getattr(). */
#define TC_MS_ATTR_HIDDEN 0x01
#define TC_MS_ATTR_READONLY 0x02
#define TC_MS_ATTR_SYSTEM 0x04

int tc_ms_setattr(int unit, const char *path, int attr);
int tc_ms_getattr(int unit, const char *path, int *attr);
int tc_ms_rmfile(int unit, const char *path);

#endif /* TC_MS_FILE_H */
