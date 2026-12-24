/*
 * The memory stick seen through the mtools commands: each one runs in a child process, with its output read
 * through a pipe where the caller needs it.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/time.h>
#include <sys/resource.h>
#include <sys/wait.h>

#include "tc_msio_sub.h"

static const char drivename[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";

/* Reports an error of func (the messages are not printed in this build). */
void tc_mssub_perror(const char *func, int code, const char *msg)
{}

/* Runs the mtools command argv[0] of /usr/bin with the arguments argv and waits for its end. */
int tc_mssub_exec(char **argv)
{
	struct rusage usage;
	char path[PATH_MAX + 1];
	int status;
	pid_t pid;

	if (strlen(argv[0]) + 9 > PATH_MAX) {
		return 1;
	}
	switch (pid = fork()) {
	case 0:
		if ((stdout = freopen("/dev/null", "a", stdout)) == NULL) {
			exit(1);
		}
		if ((stderr = freopen("/dev/null", "a", stderr)) == NULL) {
			exit(1);
		}
		sprintf(path, "%s/%s", "/usr/bin", argv[0]);
		if (execvp(path, argv) == -1) {
			exit(1);
		}
		exit(0);
	case -1:
		tc_mssub_perror("tc_mssub_exec", 1, "fork Error");
		return 1;
	}
	if (wait4(pid, &status, 0, &usage) == -1) {
		tc_mssub_perror("tc_mssub_exec", 1, "wait4 Error");
		return 1;
	}
	if (WIFEXITED(status)) {
		if (WEXITSTATUS(status) != 0) {
			tc_mssub_perror("tc_mssub_exec", 1,
			    "\xb5\xaf\xc6\xb0\xa4\xb7\xa4\xbf\xbb\xd2\xa5\xd7\xa5\xed\xa5\xbb\xa5\xb9\xa4\xac\xa5\xa8"
			    "\xa5\xe9\xa1\xbc\xbd\xaa\xce\xbb\xa4\xb7\xa4\xde\xa4\xb7\xa4\xbf\xa1\xa3\n");
			return 1;
		}
	} else if (WIFSIGNALED(status)) {
		tc_mssub_perror("tc_mssub_exec", 1,
		    "\xb5\xaf\xc6\xb0\xa4\xb7\xa4\xbf\xbb\xd2\xa5\xd7\xa5\xed\xa5\xbb\xa5\xb9\xa4\xac"
		    "signal\xa4\xcb\xa4\xe8\xa4\xea\xbd\xaa\xce\xbb\xa4\xb7\xa4\xde\xa4\xb7\xa4\xbf\xa1\xa3\n");
		return 1;
	}
	return 0;
}

/* Opens a pipe from (type "r") or to (type "w") the mtools command line command, its errors discarded. */
int tc_mssub_popen(const char *command, const char *type, FILE **fp)
{
	char cmd[2 * PATH_MAX + 64];

	if ((type[0] != 'r' && type[0] != 'w') || type[1] != '\0') {
		return 1;
	}
	if (strlen(command) + 9 > PATH_MAX) {
		return 1;
	}
	sprintf(cmd, "%s/%s", "/usr/bin", command);
	if (strlen(cmd) + 13 > PATH_MAX) {
		return 1;
	}
	strcat(cmd, " 2> /dev/null");
	if ((*fp = popen(cmd, type)) == NULL) {
		tc_mssub_perror("tc_mssub_popen", 1, "popen error");
		return 1;
	}
	return 0;
}

/* Closes a pipe of tc_mssub_popen(); a command ended by a broken pipe is not an error. */
int tc_mssub_pclose(FILE *fp, int quiet)
{
	int status;

	status = pclose(fp);
	if (status == -1) {
		if (!quiet) {
			tc_mssub_perror("tc_mssub_pclose", 1, NULL);
		}
		return 1;
	}
	if (WIFEXITED(status)) {
		if (WEXITSTATUS(status) != 0 && WEXITSTATUS(status) - 128 != SIGPIPE) {
			tc_mssub_perror("tc_mssub_pclose", 1,
			    "\xbb\xd2\xa5\xd7\xa5\xed\xa5\xbb\xa5\xb9\xa5\xa8\xa5\xe9\xa1\xbc\xbd\xaa\xce\xbb");
			return 1;
		}
	} else if (WIFSIGNALED(status)) {
		if (WTERMSIG(status) != SIGPIPE) {
			tc_mssub_perror("tc_mssub_pclose", 1,
			    "\xbb\xd2\xa5\xd7\xa5\xed\xa5\xbb\xa5\xb9\xa4\xac\xa5\xb7\xa5\xb0\xa5\xca\xa5\xeb\xa4\xcb\xa4"
			    "\xe8\xa4\xea\xbd\xaa\xce\xbb");
			return 1;
		}
	}
	return 0;
}

/* Writes the drive of the memory stick unit ("A:" for unit 0) to drive. */
int tc_mssub_getdrive(int unit, char *drive)
{
	drive[0] = drivename[unit];
	drive[1] = ':';
	drive[2] = '\0';
	return 0;
}

/* Sets the attributes attr (TC_MSSUB_ATTR_*) of the file path ("A:..."). */
int tc_mssub_setattr(const char *path, int attr)
{
	char *argv[7];

	argv[0] = "mattrib";
	argv[1] = (attr & TC_MSSUB_ATTR_ARCHIVE) ? "+a" : "-a";
	argv[2] = (attr & TC_MSSUB_ATTR_HIDDEN) ? "+h" : "-h";
	argv[3] = (attr & TC_MSSUB_ATTR_READONLY) ? "+r" : "-r";
	argv[4] = (attr & TC_MSSUB_ATTR_SYSTEM) ? "+s" : "-s";
	argv[5] = (char *)path;
	argv[6] = NULL;
	return tc_mssub_exec(argv);
}

/* Reads the attributes of the file path ("A:...") to *attr; 4 if there is no such file. */
int tc_mssub_getattr(const char *path, int *attr)
{
	char cmd[TC_MSSUB_PATH_MAX + 64];
	char line[512];
	FILE *fp;
	int ret;
	int len;
	int i;

	if (strlen(path) > TC_MSSUB_PATH_MAX) {
		return 1;
	}
	sprintf(cmd, "mattrib -X %s", path);
	ret = tc_mssub_popen(cmd, "r", &fp);
	if (ret != 0) {
		return ret;
	}
	if (fgets(line, sizeof(line), fp) == NULL) {
		if (feof(fp)) {
			tc_mssub_pclose(fp, 4);
			return 4;
		}
		tc_mssub_perror("tc_mssub_getattr", 1, "Read error for pipe");
		tc_mssub_pclose(fp, 1);
		return 1;
	}
	*attr = 0;
	len = strlen(line);
	for (i = 0; i < len; i++) {
		switch (line[i]) {
		case 'R':
			*attr |= TC_MSSUB_ATTR_READONLY;
			break;
		case 'H':
			*attr |= TC_MSSUB_ATTR_HIDDEN;
			break;
		case 'S':
			*attr |= TC_MSSUB_ATTR_SYSTEM;
			break;
		case 'A':
			*attr |= TC_MSSUB_ATTR_ARCHIVE;
			break;
		case 'D':
			*attr |= TC_MSSUB_ATTR_DIR;
			break;
		}
	}
	for (;;) {
		if (fgets(line, sizeof(line), fp) == NULL) {
			if (feof(fp)) {
				break;
			}
			tc_mssub_perror("tc_mssub_getattr", 1, "Pipe read error");
			tc_mssub_pclose(fp, 1);
			return 1;
		}
	}
	ret = tc_mssub_pclose(fp, 0);
	return ret;
}

/*
 * Reads the name (up to 17 characters, as mdir shows it) and the size of the first entry of the listing of path
 * ("A:...") to name and *size; 4 if there is none.
 */
int tc_mssub_getfileinfo(const char *path, char *name, int *size)
{
	char cmd[TC_MSSUB_PATH_MAX + 64];
	char line[512];
	FILE *fp;
	int ret;

	if (strlen(path) > TC_MSSUB_PATH_MAX) {
		return 1;
	}
	sprintf(cmd, "mdir -a %s", path);
	if (tc_mssub_popen(cmd, "r", &fp) != 0) {
		return 1;
	}
	for (;;) {
		if (fgets(line, sizeof(line), fp) == NULL) {
			if (feof(fp)) {
				goto not_found;
			}
			tc_mssub_perror("tc_mssub_getfileinfo", 1, "Pipe read error");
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
		if (strncmp(&line[13], "<DIR>", 5) != 0) {
			sscanf(&line[13], "%d", size);
		} else {
			*size = 0;
		}
		strncpy(name, &line[23], 17);
		name[17] = '\0';
		break;
	}
	for (;;) {
		if (fgets(line, sizeof(line), fp) == NULL) {
			if (feof(fp)) {
				break;
			}
			tc_mssub_perror("tc_mssub_getfileinfo", 1, "Pipe read error");
			tc_mssub_pclose(fp, 1);
			return 1;
		}
	}
	ret = tc_mssub_pclose(fp, 0);
	if (ret != 0) {
		goto end;
	}
	return 0;

not_found:
	tc_mssub_pclose(fp, 4);
	ret = 4;
end:
	return ret;
}

/* Mode 0 starts a measure of time at *start; mode 1 writes the milliseconds elapsed since *start to *msec. */
int tc_mssub_chk_lapsedtime(int mode, struct timeval *start, int *msec)
{
	struct timeval now;

	switch (mode) {
	case 0:
		timerclear(start);
		if (gettimeofday(start, NULL) == -1) {
			tc_mssub_perror("tc_mssub_lapsedtime", 1, "start time get error");
			return 1;
		}
		*msec = 0;
		break;
	case 1:
		timerclear(&now);
		if (gettimeofday(&now, NULL) == -1) {
			tc_mssub_perror("tc_mssub_lapsedtime", 1, "start time get error");
			return 1;
		}
		*msec = (now.tv_sec - start->tv_sec) * 1000;
		*msec += (now.tv_usec - start->tv_usec) / 1000;
		break;
	default:
		return 1;
	}
	return 0;
}
