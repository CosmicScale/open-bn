/*
 * The attributes and the removal of the files of a memory stick, with the mtools commands of tc_msio_sub.c.
 */
#include <stdio.h>
#include <string.h>
#include <limits.h>

#include "tc_msio_sub.h"
#include "tc_ms_file.h"

/* Sets the attributes attr (TC_MS_ATTR_*) of the file path of the memory stick unit. */
int tc_ms_setattr(int unit, const char *path, int attr)
{
	char mspath[TC_MSSUB_PATH_MAX + 1];
	char *argv[6];
	int cur;
	int ret;

	if (strlen(path) > PATH_MAX) {
		return 1;
	}
	ret = tc_mssub_getdrive(unit, mspath);
	if (ret != 0) {
		return ret;
	}
	strcat(mspath, path);
	ret = tc_mssub_getattr(mspath, &cur);
	if (ret != 0) {
		if (ret == 4) {
			tc_mssub_perror("tc_ms_setattr", 4, NULL);
			return 4;
		}
		return ret;
	}
	argv[0] = "mattrib";
	argv[1] = (attr & TC_MS_ATTR_HIDDEN) ? "+h" : "-h";
	argv[2] = (attr & TC_MS_ATTR_READONLY) ? "+r" : "-r";
	argv[3] = (attr & TC_MS_ATTR_SYSTEM) ? "+s" : "-s";
	argv[4] = mspath;
	argv[5] = NULL;
	return tc_mssub_exec(argv);
}

/* Reads the attributes (TC_MS_ATTR_*) of the file path of the memory stick unit to *attr. */
int tc_ms_getattr(int unit, const char *path, int *attr)
{
	char mspath[TC_MSSUB_PATH_MAX + 1];
	int ret;

	if (strlen(path) > PATH_MAX) {
		return 1;
	}
	ret = tc_mssub_getdrive(unit, mspath);
	if (ret != 0) {
		return ret;
	}
	strcat(mspath, path);
	ret = tc_mssub_getattr(mspath, attr);
	if (ret != 0) {
		if (ret == 4) {
			tc_mssub_perror("tc_ms_getattr", 4, NULL);
			return 4;
		}
		return ret;
	}
	*attr &= TC_MS_ATTR_HIDDEN | TC_MS_ATTR_READONLY | TC_MS_ATTR_SYSTEM;
	return 0;
}

/* Removes the file path of the memory stick unit: 2 if it is read-only or a system file. */
int tc_ms_rmfile(int unit, const char *path)
{
	char mspath[TC_MSSUB_PATH_MAX + 1];
	char *argv[3];
	int attr;
	int ret;

	if (strlen(path) > PATH_MAX) {
		return 1;
	}
	ret = tc_mssub_getdrive(unit, mspath);
	if (ret != 0) {
		return ret;
	}
	strcat(mspath, path);
	ret = tc_mssub_getattr(mspath, &attr);
	if (ret != 0) {
		if (ret == 4) {
			tc_mssub_perror("tc_ms_rmfile", 4, NULL);
			return 4;
		}
		return ret;
	}
	if (attr & TC_MSSUB_ATTR_DIR) {
		tc_mssub_perror("tc_ms_rmfile", 1, "Can't Delete Dirctory");
		return 1;
	}
	if (attr & (TC_MSSUB_ATTR_READONLY | TC_MSSUB_ATTR_SYSTEM)) {
		tc_mssub_perror("tc_ms_rmfile", 2, "Can't delete readonly or system file");
		return 2;
	}
	argv[0] = "mdel";
	argv[1] = mspath;
	argv[2] = NULL;
	return tc_mssub_exec(argv);
}
