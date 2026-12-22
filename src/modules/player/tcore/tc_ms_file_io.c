/*
 * The files of a memory stick, read and written through a temporary copy on the hard disk: mcopy copies the file
 * out at the opening and, for a file opened to be written, back at the closing.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <signal.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/time.h>

#include "tc_msio_sub.h"
#include "tc_ms_file_io.h"

/*
 * Opens the file path of the memory stick unit with flags (TC_MS_O_*) and returns it in *file. The time of the
 * opening is kept: the calls that follow check that the file has not been changed when more than a second has
 * passed since the last check.
 */
int tc_ms_open_file(int unit, const char *path, int flags, tc_ms_file_t **file)
{
	char *argv[10];
	char cmd[512];
	char mspath[TC_MSSUB_PATH_MAX + 1];
	char tempfile[PATH_MAX + 1];
	char name[18];
	char parent[TC_MSSUB_PATH_MAX + 1];
	struct timeval now;
	int attr;
	int size;
	int msec;
	FILE *fp;
	int parent_attr;
	tc_ms_file_t *f;
	char *p;
	int mode;
	int create;
	int fd = 0;
	int ret;

	mode = flags & TC_MS_O_ACCMODE;
	create = flags & (TC_MS_O_CREAT | TC_MS_O_TRUNC);
	if (mode < 0 || mode > 2) {
		return 1;
	}
	if (mode != TC_MS_O_RDWR && create != 0) {
		return 1;
	}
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
		if (ret != 4) {
			return ret;
		}
		if (mode == TC_MS_O_RDONLY || mode == TC_MS_O_STREAM
		    || (mode == TC_MS_O_RDWR && (create & TC_MS_O_CREAT) == 0)) {
			tc_mssub_perror("tc_ms_open_file", 4, "Can't get file info");
			return 4;
		}
		attr = 0;
	}
	if (attr & TC_MSSUB_ATTR_DIR) {
		tc_mssub_perror("tc_ms_open_file", 1, "Can't Open Directory");
		return 1;
	}
	if (ret != 4) {
		ret = tc_mssub_getfileinfo(mspath, name, &size);
		switch (ret) {
		case 0:
			break;
		case 4:
			tc_mssub_perror("tc_ms_open_file", 4, "Can't get file info");
			return 4;
		default:
			return ret;
		}
	} else {
		name[0] = '\0';
		size = 0;
	}
	ret = tc_mssub_chk_lapsedtime(0, &now, &msec);
	if (ret != 0) {
		return ret;
	}

	switch (mode) {
	case TC_MS_O_RDONLY:
		sprintf(cmd, "mcopy %s -", mspath);
		ret = tc_mssub_popen(cmd, "r", &fp);
		if (ret != 0) {
			return ret;
		}
		strcpy(tempfile, TC_MS_TEMPFILE);
		fd = open(tempfile, O_RDWR | O_CREAT);
		if (fd == -1) {
			tc_mssub_perror("tc_ms_open_file", 1, "Temp File Open Error");
			tc_mssub_pclose(fp, 1);
			return 1;
		}
		if (unlink(tempfile) == -1) {
			tc_mssub_perror("tc_ms_open_file", 1, "unlink error");
		}
		break;
	case TC_MS_O_RDWR:
		if ((create & TC_MS_O_CREAT) == 0) {
			if (attr & (TC_MSSUB_ATTR_READONLY | TC_MSSUB_ATTR_SYSTEM)) {
				tc_mssub_perror("tc_ms_open_file", 2, "Can't Open for Attribute");
				return 2;
			}
		} else {
			if (attr == TC_MSSUB_ATTR_DIR) {
				tc_mssub_perror("tc_ms_open_file", 1, "Can't Open Directory");
				return 1;
			}
			if (attr & (TC_MSSUB_ATTR_READONLY | TC_MSSUB_ATTR_SYSTEM)) {
				tc_mssub_perror("tc_ms_open_file", 2, "Can't Open File for Attribute");
				return 2;
			}
		}
		if ((create & TC_MS_O_CREAT) && name[0] == '\0') {
			strcpy(parent, mspath);
			p = strrchr(parent, '/');
			if (p == NULL || (*p = '\0', strlen(parent) < 3)) {
				parent[2] = '/';
				parent[3] = '\0';
			}
			ret = tc_mssub_getattr(parent, &parent_attr);
			if (ret != 0) {
				if (ret != 4) {
					return ret;
				}
				tc_mssub_perror("tc_ms_open_file", 4, "Not found parent directory");
				return 4;
			}
			if (!(parent_attr & TC_MSSUB_ATTR_DIR)) {
				tc_mssub_perror("tc_ms_open_file", 4, "Not found Parent Directory");
				return 4;
			}
		}
		strcpy(tempfile, TC_MS_TEMPFILE);
		if (name[0] != '\0') {
			argv[0] = "mcopy";
			argv[1] = "-n";
			argv[2] = mspath;
			argv[3] = tempfile;
			argv[4] = NULL;
			ret = tc_mssub_exec(argv);
			if (ret != 0) {
				return ret;
			}
		}
		fd = open(tempfile,
		    ((create & TC_MS_O_CREAT) ? O_RDWR | O_CREAT : O_RDWR) | ((create & TC_MS_O_TRUNC) ? O_TRUNC : 0));
		if (fd == -1) {
			tc_mssub_perror("tc_ms_open_file", 1, "Temp File Open Error");
			return 1;
		}
		if (unlink(tempfile) == -1) {
			tc_mssub_perror("tc_ms_open_file", 1, "unlink error");
		}
		fp = NULL;
		break;
	case TC_MS_O_STREAM:
		sprintf(cmd, "mcopy %s -", mspath);
		ret = tc_mssub_popen(cmd, "r", &fp);
		if (ret != 0) {
			return ret;
		}
		tempfile[0] = '\0';
		fd = -1;
		break;
	}

	f = malloc(sizeof(tc_ms_file_t));
	if (f == NULL) {
		ret = 1;
		switch (mode) {
		case TC_MS_O_RDONLY:
			tc_mssub_pclose(fp, 1);
			/* fall through */
		case TC_MS_O_RDWR:
			close(fd);
			break;
		case TC_MS_O_STREAM:
			tc_mssub_pclose(fp, 1);
			break;
		}
		tc_mssub_perror("tc_ms_open_file", ret, "memory allocate error");
		return ret;
	}
	strcpy(f->path, mspath);
	f->mode = mode;
	f->fd = fd;
	f->fp = fp;
	f->attr = attr;
	strcpy(f->name, name);
	f->size = size;
	if (mode == TC_MS_O_RDWR
	    && (((create & TC_MS_O_CREAT) && name[0] == '\0') || ((create & TC_MS_O_TRUNC) && name[0] != '\0'))) {
		f->written = 1;
	} else {
		f->written = 0;
	}
	f->error = 0;
	f->pos = 0;
	f->copied = 0;
	*file = f;
	f->time = now;
	return 0;
}

/* Reads up to *size bytes of file into data and returns in *size the bytes read. */
int tc_ms_read_file(tc_ms_file_t *file, void *data, int *size)
{
	char name[18];
	int msec;
	int cur_size;
	int total = 0;
	int fd = 0;
	int len;
	int pipe_len;
	int rest;
	int n;
	int ret;

	if (file->error != 0) {
		return file->error;
	}
	if (file->mode < 0 || file->mode > 2) {
		return 1;
	}
	switch (file->mode) {
	case TC_MS_O_RDONLY:
		if (file->fp == NULL) {
			return 1;
		}
		fd = file->fd;
		break;
	case TC_MS_O_RDWR:
		fd = file->fd;
		break;
	case TC_MS_O_STREAM:
		if (file->fp == NULL) {
			return 1;
		}
		fd = fileno(file->fp);
		break;
	}
	if (fd == -1) {
		return 1;
	}
	ret = tc_mssub_chk_lapsedtime(1, &file->time, &msec);
	if (ret != 0) {
		return ret;
	}
	if (msec >= 1000) {
		memset(name, 0, sizeof(name));
		cur_size = 0;
		ret = tc_mssub_getfileinfo(file->path, name, &cur_size);
		if (ret != 0 && ret != 4) {
			file->error = ret;
			return ret;
		}
		if ((file->name[0] == '\0' && ret == 0) || (file->name[0] != '\0' && ret == 4)
		    || strcmp(file->name, name) != 0 || file->size != cur_size) {
			tc_mssub_perror("tc_ms_read_file", 6, "file status dont match open status");
			file->error = 6;
			return 6;
		}
		ret = tc_mssub_chk_lapsedtime(0, &file->time, &msec);
		if (ret != 0) {
			return ret;
		}
	}

	switch (file->mode) {
	case TC_MS_O_RDONLY:
		if (file->pos + *size <= file->copied) {
			len = *size;
			pipe_len = 0;
		} else {
			len = file->copied - file->pos;
			pipe_len = *size - len;
		}
		if (len != 0) {
			total = read(fd, data, len);
			if (total == -1) {
				tc_mssub_perror("tc_ms_read_file", 1, "Read Error(tmp)");
				file->error = 1;
				return 1;
			}
			if (total != len) {
				tc_mssub_perror("tc_ms_read_file", 1, "Read Size Error(tmp)");
				file->error = 1;
				return 1;
			}
		}
		total = len;
		rest = pipe_len;
		while (rest != 0) {
			n = read(fileno(file->fp), (char *)data + total, rest);
			if (n == -1) {
				tc_mssub_perror("tc_ms_read_file", 1, "Read Error");
				file->error = 1;
				return 1;
			}
			if (n == 0) {
				break;
			}
			if (write(fd, (char *)data + total, n) == -1) {
				tc_mssub_perror("tc_ms_read_file", 1, "Write Error(tmp)");
				file->error = 1;
				return 1;
			}
			rest -= n;
			total += n;
		}
		file->pos += total;
		file->copied += total - len;
		break;
	case TC_MS_O_RDWR:
		total = read(fd, data, *size);
		if (total == -1) {
			tc_mssub_perror("tc_ms_read_file", 1, "Read Error");
			file->error = 1;
			return 1;
		}
		break;
	case TC_MS_O_STREAM:
		total = 0;
		rest = *size;
		while (rest != 0) {
			n = read(fd, (char *)data + total, rest);
			if (n == -1) {
				tc_mssub_perror("tc_ms_read_file", 1, "Read Error");
				file->error = 1;
				return 1;
			}
			if (n == 0) {
				break;
			}
			rest -= n;
			total += n;
		}
		break;
	}
	*size = total;
	return 0;
}

/* Writes the *size bytes of data to file, opened with TC_MS_O_RDWR, and returns in *size the bytes written. */
int tc_ms_write_file(tc_ms_file_t *file, const void *data, int *size)
{
	char name[18];
	int msec;
	int cur_size;
	int attr;
	int ret;

	if (file->error != 0) {
		return file->error;
	}
	if (file->mode < 0 || file->mode > 2) {
		return 1;
	}
	if (file->mode != TC_MS_O_RDWR) {
		tc_mssub_perror("tc_ms_write_file", 1, "Can't write ReadOnly Open File");
		file->error = 1;
		return 1;
	}
	if (file->fd == -1) {
		return 1;
	}
	ret = tc_mssub_chk_lapsedtime(1, &file->time, &msec);
	if (ret != 0) {
		return ret;
	}
	if (msec >= 1000) {
		if (file->name[0] != '\0') {
			memset(name, 0, sizeof(name));
			cur_size = 0;
			ret = tc_mssub_getfileinfo(file->path, name, &cur_size);
			if (ret != 0 && ret != 4) {
				file->error = ret;
				return ret;
			}
			if ((file->name[0] == '\0' && ret == 0) || (file->name[0] != '\0' && ret == 4)
			    || strcmp(file->name, name) != 0 || file->size != cur_size) {
				tc_mssub_perror("tc_ms_write_file", 6, "file status dont match open status");
				file->error = 6;
				return 6;
			}
			ret = tc_mssub_getattr(file->path, &attr);
			if (ret != 0) {
				file->error = ret;
				return ret;
			}
			if (attr & (TC_MSSUB_ATTR_READONLY | TC_MSSUB_ATTR_SYSTEM)) {
				tc_mssub_perror("tc_ms_write_file", 2, "Can't write readonly or system fiel");
				file->error = 2;
				return 2;
			}
			if (attr & TC_MSSUB_ATTR_HIDDEN) {
				file->attr |= TC_MSSUB_ATTR_HIDDEN;
			} else {
				file->attr &= ~TC_MSSUB_ATTR_HIDDEN;
			}
		}
		ret = tc_mssub_chk_lapsedtime(0, &file->time, &msec);
		if (ret != 0) {
			return ret;
		}
	}
	ret = write(file->fd, data, *size);
	if (ret == -1) {
		tc_mssub_perror("tc_ms_write_file", 1, "Write Error");
		file->error = 1;
		return 1;
	}
	*size = ret;
	file->written = 1;
	return 0;
}

/*
 * Moves the position of file, opened with TC_MS_O_RDONLY or TC_MS_O_RDWR, to *offset from whence (TC_MS_SEEK_*) and
 * returns the new position in *offset. With TC_MS_O_RDONLY the temporary copy is first completed up to it.
 */
int tc_ms_seek_file(tc_ms_file_t *file, int *offset, tc_ms_whence_t whence)
{
	char name[18];
	char buf[4096];
	int msec;
	int cur_size;
	int sys_whence = SEEK_SET;
	int pos = 0;
	int total;
	int pipe_len;
	int rest;
	int n;
	int ret;

	if (file->error != 0) {
		return file->error;
	}
	if (file->mode != TC_MS_O_RDONLY && file->mode != TC_MS_O_RDWR) {
		return 1;
	}
	if (whence > TC_MS_SEEK_END) {
		return 1;
	}
	if (file->fd == -1) {
		return 1;
	}
	switch (whence) {
	case TC_MS_SEEK_SET:
		sys_whence = SEEK_SET;
		break;
	case TC_MS_SEEK_CUR:
		sys_whence = SEEK_CUR;
		break;
	case TC_MS_SEEK_END:
		sys_whence = SEEK_END;
		break;
	}
	ret = tc_mssub_chk_lapsedtime(1, &file->time, &msec);
	if (ret != 0) {
		return ret;
	}
	if (msec >= 1000) {
		memset(name, 0, sizeof(name));
		cur_size = 0;
		ret = tc_mssub_getfileinfo(file->path, name, &cur_size);
		if (ret != 0 && ret != 4) {
			file->error = ret;
			return ret;
		}
		if ((file->name[0] == '\0' && ret == 0) || (file->name[0] != '\0' && ret == 4)
		    || strcmp(file->name, name) != 0 || file->size != cur_size) {
			tc_mssub_perror("tc_ms_seek_file", 6, "file status dont match open status");
			file->error = 6;
			return 6;
		}
		ret = tc_mssub_chk_lapsedtime(0, &file->time, &msec);
		if (ret != 0) {
			return ret;
		}
	}

	if (file->mode == TC_MS_O_RDONLY) {
		switch (whence) {
		case TC_MS_SEEK_SET:
			pos = *offset;
			if (pos > file->size) {
				pos = file->size;
				*offset = pos;
			}
			break;
		case TC_MS_SEEK_CUR:
			pos = file->pos + *offset;
			if (pos > file->size) {
				pos = file->size;
				*offset = file->size - file->pos;
			}
			break;
		case TC_MS_SEEK_END:
			pos = file->size + *offset;
			if (pos > file->size) {
				pos = file->size;
				*offset = 0;
			}
			break;
		}
		if (pos > file->copied) {
			pipe_len = pos - file->copied;
			if (lseek(file->fd, 0, SEEK_END) == -1) {
				tc_mssub_perror("tc_ms_seek_file", 1, "Seek Error(tmp)");
				file->error = 1;
				return 1;
			}
			total = 0;
			rest = pipe_len;
			while (rest != 0) {
				if (rest < sizeof(buf)) {
					n = rest;
				} else {
					n = sizeof(buf);
				}
				n = read(fileno(file->fp), buf, n);
				if (n == -1) {
					tc_mssub_perror("tc_ms_seek_file", 1, "Read Error");
					file->error = 1;
					return 1;
				}
				if (n == 0) {
					break;
				}
				if (write(file->fd, buf, n) == -1) {
					tc_mssub_perror("tc_ms_seek_file", 1, "Write Error(tmp)");
					file->error = 1;
					return 1;
				}
				rest -= n;
				total += n;
			}
			file->copied += total;
			if (lseek(file->fd, file->pos, SEEK_SET) == -1) {
				tc_mssub_perror("tc_ms_seek_file", 1, "Seek Error");
				file->error = 1;
				return 1;
			}
		}
		if (whence == TC_MS_SEEK_END) {
			*offset += file->size - file->copied;
		}
	}
	ret = lseek(file->fd, *offset, sys_whence);
	if (ret == -1) {
		tc_mssub_perror("tc_ms_seek_file", 1, "Seek Error");
		file->error = 1;
		return 1;
	}
	*offset = ret;
	file->pos = ret;
	return 0;
}

/* Closes file, writing the temporary copy back to the memory stick when it has been written, and frees it. */
int tc_ms_close_file(tc_ms_file_t *file)
{
	char name[18];
	char buf[4096];
	char cmd[TC_MSSUB_PATH_MAX + 64];
	int cur_size;
	int attr;
	FILE *fp;
	void (*handler)(int);
	int piped = 0;
	int n;
	int ret;

	if (file->error == 0 && file->name[0] != '\0') {
		memset(name, 0, sizeof(name));
		cur_size = 0;
		ret = tc_mssub_getfileinfo(file->path, name, &cur_size);
		if (ret == 0 || ret == 4) {
			if ((file->name[0] == '\0' && ret == 0) || (file->name[0] != '\0' && ret == 4)
			    || strcmp(file->name, name) != 0 || file->size != cur_size) {
				tc_mssub_perror("tc_ms_close_file", 6, "file status dont match open status");
				file->error = 6;
			}
		} else {
			file->error = ret;
		}
	}

	switch (file->mode) {
	case TC_MS_O_RDONLY:
		if (close(file->fd) == -1 && file->error == 0) {
			tc_mssub_perror("tc_ms_close_file", 1, "close error");
			file->error = 1;
		}
		ret = tc_mssub_pclose(file->fp, file->error);
		if (ret != 0 && file->error == 0) {
			file->error = ret;
		}
		break;
	case TC_MS_O_RDWR:
		if (file->error == 0 && file->name[0] != '\0') {
			ret = tc_mssub_getattr(file->path, &attr);
			if (ret == 0) {
				if (attr & (TC_MSSUB_ATTR_READONLY | TC_MSSUB_ATTR_SYSTEM)) {
					tc_mssub_perror("tc_ms_close_file", 2, "Can't write readonly or system fiel");
					file->error = 2;
				} else if (attr & TC_MSSUB_ATTR_HIDDEN) {
					file->attr |= TC_MSSUB_ATTR_HIDDEN;
				} else {
					file->attr &= ~TC_MSSUB_ATTR_HIDDEN;
				}
			} else {
				file->error = ret;
			}
		}
		if (file->written == 1) {
			if (file->error == 0 && lseek(file->fd, 0, SEEK_SET) == -1) {
				tc_mssub_perror("tc_ms_close_file", 1, "seek error");
				file->error = 1;
			}
			if (file->error == 0) {
				sprintf(cmd, "mcopy -o - %s", file->path);
				ret = tc_mssub_popen(cmd, "w", &fp);
				if (ret != 0) {
					file->error = ret;
				}
				piped = 1;
			}
			handler = signal(SIGPIPE, SIG_IGN);
			if (handler == SIG_ERR) {
				tc_mssub_perror("tc_ms_close", 1, "signal error");
				file->error = 1;
			}
			while (file->error == 0) {
				n = read(file->fd, buf, sizeof(buf));
				if (n == -1) {
					tc_mssub_perror("tc_ms_close", 1, "read error");
					file->error = 1;
					break;
				}
				if (n == 0) {
					break;
				}
				if (fwrite(buf, n, 1, fp) == 0) {
					tc_mssub_perror("tc_ms_close", 1, "write pipe error");
					file->error = 1;
					break;
				}
			}
			if (signal(SIGPIPE, handler) == SIG_ERR) {
				tc_mssub_perror("tc_ms_close", 1, "signal error");
				file->error = 1;
			}
			if (piped == 1) {
				ret = tc_mssub_pclose(fp, file->error);
				if (ret != 0 && file->error == 0) {
					file->error = ret;
				}
			}
			if (close(file->fd) == -1 && file->error == 0) {
				tc_mssub_perror("tc_ms_close_file", 1, "close error");
				file->error = 1;
			}
			if (file->error == 0) {
				ret = tc_mssub_setattr(file->path, file->attr);
				if (ret != 0) {
					file->error = ret;
				}
			}
		} else {
			if (close(file->fd) == -1 && file->error == 0) {
				tc_mssub_perror("tc_ms_close_file", 1, "close error");
				file->error = 1;
			}
		}
		break;
	case TC_MS_O_STREAM:
		ret = tc_mssub_pclose(file->fp, file->error);
		if (ret != 0 && file->error == 0) {
			file->error = ret;
		}
		break;
	}
	ret = file->error;
	free(file);
	return ret;
}
