/*
 * The directories of a memory stick: creation, removal and listing, with the mtools commands of tc_msio_sub.c.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

#include "tc_msio_sub.h"
#include "tc_ms_directory.h"

/* Creates the directory path of the memory stick unit; 3 if it exists, 4 if its parent does not. */
int tc_ms_mkdir(int unit, const char *path)
{
	char mspath[TC_MSSUB_PATH_MAX + 1];
	char parent[TC_MSSUB_PATH_MAX + 1];
	char *argv[3];
	char *p;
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
	switch (ret) {
	case 4:
		break;
	case 0:
		tc_mssub_perror("tc_ms_mkdir", 3, NULL);
		return 3;
	default:
		return ret;
	}
	strcpy(parent, mspath);
	p = strrchr(parent, '/');
	if (p == NULL || (*p = '\0', strlen(parent) < 3)) {
		parent[2] = '/';
		parent[3] = '\0';
	}
	ret = tc_mssub_getattr(parent, &attr);
	if (ret != 0) {
		if (ret == 4) {
			tc_mssub_perror("tc_ms_mkdir", 4, "Not found parent directory");
			return 4;
		}
		return ret;
	}
	if (!(attr & TC_MSSUB_ATTR_DIR)) {
		tc_mssub_perror("tc_ms_mkdir", 4, "Not found Parent Directory");
		return 4;
	}
	argv[0] = "mmd";
	argv[1] = mspath;
	argv[2] = NULL;
	return tc_mssub_exec(argv);
}

/* Removes the empty directory path of the memory stick unit; 5 if it is not empty. */
int tc_ms_rmdir(int unit, const char *path)
{
	char mspath[TC_MSSUB_PATH_MAX + 1];
	char pattern[TC_MSSUB_PATH_MAX + 1];
	char *argv[3];
	char name[18];
	int attr;
	int size;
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
			tc_mssub_perror("tc_ms_rmdir", 4, "Not found parent directory");
			return 4;
		}
		return ret;
	}
	if (!(attr & TC_MSSUB_ATTR_DIR)) {
		tc_mssub_perror("tc_ms_rmdir", 1, "Can't Delete file");
		return 1;
	}
	if (attr & (TC_MSSUB_ATTR_READONLY | TC_MSSUB_ATTR_SYSTEM)) {
		tc_mssub_perror("tc_ms_rmdir", 2, "Can't delete readonly or system directory");
		return 2;
	}
	strcpy(pattern, mspath);
	strcat(pattern, "/*");
	ret = tc_mssub_getfileinfo(pattern, name, &size);
	switch (ret) {
	case 4:
		break;
	case 0:
		tc_mssub_perror("tc_ms_rmdir", 5, NULL);
		return 5;
	default:
		return ret;
	}
	argv[0] = "mrd";
	argv[1] = mspath;
	argv[2] = NULL;
	return tc_mssub_exec(argv);
}

/*
 * Lists the directory path of the memory stick unit, without "." and "..": *namelist (to free with
 * tc_ms_release_namelist()) gets the *count entries.
 */
int tc_ms_scandir(int unit, const char *path, int *count, tc_ms_dirent_t **namelist)
{
	char mspath[TC_MSSUB_PATH_MAX + 1];
	char fullpath[TC_MSSUB_PATH_MAX + 1];
	char cmd[TC_MSSUB_PATH_MAX + 64];
	char line[512];
	char name[13];
	tc_ms_dirent_t *list;
	FILE *fp;
	char *p;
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
			tc_mssub_perror("tc_ms_scandir", 4, "Not found directory");
			return 4;
		}
		return ret;
	}
	if (!(attr & TC_MSSUB_ATTR_DIR)) {
		tc_mssub_perror("tc_ms_scandir", 1, "Not directory");
		return 1;
	}
	sprintf(cmd, "mdir -a %s", mspath);
	ret = tc_mssub_popen(cmd, "r", &fp);
	if (ret != 0) {
		return ret;
	}
	*count = 0;
	*namelist = NULL;
	for (;;) {
		if (fgets(line, sizeof(line), fp) == NULL) {
			if (feof(fp)) {
				break;
			}
			tc_mssub_perror("tc_ms_scandir", 1, "Pipe read error");
			tc_mssub_pclose(fp, 1);
			return 1;
		}
		if (line[8] != ' ' || line[0] == '\n' || line[0] == '\0') {
			continue;
		}
		if (strncmp(line, "            ", 12) == 0 || strncmp(line, ".           ", 12) == 0
		    || strncmp(line, "..          ", 12) == 0) {
			continue;
		}
		strncpy(name, line, 9);
		p = strchr(name, ' ');
		if (p != NULL) {
			*p = '\0';
		} else {
			name[8] = '\0';
		}
		if (strncmp(&line[9], "   ", 3) != 0) {
			strcat(name, ".");
			strncat(name, &line[9], 3);
			p = strchr(name, ' ');
			if (p != NULL) {
				*p = '\0';
			}
		}
		strcpy(fullpath, mspath);
		if (fullpath[strlen(fullpath) - 1] != '/') {
			strcat(fullpath, "/");
		}
		strcat(fullpath, name);
		ret = tc_mssub_getattr(fullpath, &attr);
		if (ret != 0) {
			if (ret == 4) {
				tc_mssub_perror("tc_ms_scandir", 1, "Can't Get Attribute of Directory Entry");
				continue;
			}
			return ret;
		}
		if (*namelist == NULL) {
			list = malloc(sizeof(tc_ms_dirent_t));
		} else {
			list = realloc(*namelist, (*count + 1) * sizeof(tc_ms_dirent_t));
		}
		if (list == NULL) {
			tc_mssub_perror("tc_ms_scandir", 1, "Memory allocate error");
			tc_mssub_pclose(fp, 1);
			return 1;
		}
		*namelist = list;
		if (strncmp(&line[13], "<DIR>", 5) != 0) {
			(*namelist)[*count].is_dir = 0;
			sscanf(&line[13], "%d", &(*namelist)[*count].size);
		} else {
			(*namelist)[*count].is_dir = 1;
			(*namelist)[*count].size = 0;
		}
		strcpy((*namelist)[*count].name, name);
		(*namelist)[*count].attr =
		    attr & (TC_MSSUB_ATTR_HIDDEN | TC_MSSUB_ATTR_READONLY | TC_MSSUB_ATTR_SYSTEM);
		(*count)++;
	}
	return tc_mssub_pclose(fp, 0);
}

/* Frees a list of tc_ms_scandir(). */
int tc_ms_release_namelist(tc_ms_dirent_t *namelist)
{
	if (namelist == NULL) {
		return 1;
	}
	free(namelist);
	return 0;
}
