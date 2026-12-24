/*
 * The directories of a memory stick (tc_ms_directory.c).
 */
#ifndef TC_MS_DIRECTORY_H
#define TC_MS_DIRECTORY_H

/* An entry of the list of tc_ms_scandir(). */
typedef struct {
	/* 0x00 */ int is_dir;
	/* 0x04 */ char name[16]; /* 8.3 */
	/* 0x14 */ int size;
	/* 0x18 */ int attr; /* TC_MS_ATTR_* */
} tc_ms_dirent_t;

int tc_ms_mkdir(int unit, const char *path);
int tc_ms_rmdir(int unit, const char *path);
int tc_ms_scandir(int unit, const char *path, int *count, tc_ms_dirent_t **namelist);
int tc_ms_release_namelist(tc_ms_dirent_t *namelist);

#endif /* TC_MS_DIRECTORY_H */
