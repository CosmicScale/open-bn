/*
 * The memory stick as a device: its free space, from the last line of the listing of mdir.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tc_msio_sub.h"
#include "tc_ms_device.h"

/* Reads the free bytes of the memory stick unit to *free_size. */
int tc_ms_get_info(int unit, int *free_size)
{
	char drive[3];
	char cmd[64];
	char line[512];
	FILE *fp;
	int ret;
	int i;
	int j;

	ret = tc_mssub_getdrive(unit, drive);
	if (ret != 0) {
		return ret;
	}
	sprintf(cmd, "mdir %s/", drive);
	ret = tc_mssub_popen(cmd, "r", &fp);
	if (ret != 0) {
		return ret;
	}
	*free_size = 0;
	for (;;) {
		if (fgets(line, sizeof(line), fp) == NULL) {
			if (feof(fp)) {
				tc_mssub_perror("tc_ms_get_info", 1, "Not size date from mdir");
				tc_mssub_pclose(fp, 1);
				return 1;
			}
			tc_mssub_pclose(fp, 1);
			tc_mssub_perror("tc_ms_get_info", 1, "Pipe read error");
			return 1;
		}
		if (strncmp(line, "            ", 12) == 0) {
			break;
		}
	}
	for (i = 0, j = 0; line[i] != '\0'; i++) {
		if (line[i] == ' ') {
			continue;
		}
		if (line[i] < '0' || line[i] > '9') {
			break;
		}
		line[j++] = line[i];
	}
	line[j] = '\0';
	*free_size = atoi(line);
	return tc_mssub_pclose(fp, 0);
}
