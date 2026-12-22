/*
 * Restoration of the security files of the OpenMG core (system data and EKBs). Each file has a master and a previous
 * master in the system directory and a backup in the core directory; the copies are checked against each other and
 * the missing or broken ones are rebuilt from the good ones.
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "tsalwrap.h"
#include "tsalwrap_drm.h"
#include "tc_types.h"
#include "tc_log.h"
#include "pdlcm.h"
#include "tc_error_map.h"
#include "tc_icvman.h"
#include "tc_init.h"
#include "tc_mgekb_file.h"
#include "tc_restore.h"
#include "tc_setup.h"

/* The directories of the masters (and previous masters) and of the backups. */
#define SYSTEM_DIR "/opt1/MusicCh/openmg/etc/t/"
#define CORE_DIR "/opt1/MusicCh/openmg/lib/.core/"

/* The copies of a security file (master, previous master, backup) and the size of the buffer of each path. */
#define RESTORE_PATH_COUNT 3
#define RESTORE_PATH_SIZE 1024

/* What restore_file() does when none of the copies of a file exists. */
#define RESTORE_MODE_REQUIRED 0 /* logs it and fails with TC_ERR_SYSTEM_FILE_NOT_FOUND */
#define RESTORE_MODE_QUIET 1 /* fails with TC_ERR_SYSTEM_FILE_NOT_FOUND without logging */
#define RESTORE_MODE_OPTIONAL 2 /* succeeds: the file is optional */

/* Adds the service provider ID *id to the list of *count IDs unless it is already there. */
static tc_result_t reg_sp_id(char *id, int *count, char **list)
{
	int i;
	char *p;

	for (i = 0; i < *count; i++) {
		if ((*list)[i] == *id) {
			return TC_OK;
		}
	}
	(*count)++;
	if (*list == NULL) {
		*list = malloc(1);
		if (*list == NULL) {
			goto error;
		}
	} else {
		p = realloc(*list, *count);
		if (p == NULL) {
			goto error;
		}
		*list = p;
	}
	(*list)[*count - 1] = *id;
	return TC_OK;

error:
	write_log(TC_LOG_ERR, "%s(): Failed to allocate memory(%d).", __FUNCTION__, *count);
	return TC_ERR_OUT_OF_MEM;
}

/* Adds the 3-byte service ID at id to the list of *count IDs unless it is already there. */
static tc_result_t reg_svc_id(char *id, int *count, char **list)
{
	int i;
	char *p;

	for (i = 0; i < *count; i++) {
		if (memcmp(*list + i * 3, id, 3) == 0) {
			return TC_OK;
		}
	}
	(*count)++;
	if (*list == NULL) {
		*list = malloc(3);
		if (*list == NULL) {
			goto error;
		}
	} else {
		p = realloc(*list, *count * 3);
		if (p == NULL) {
			goto error;
		}
		*list = p;
	}
	memcpy(*list + (*count - 1) * 3, id, 3);
	return TC_OK;

error:
	write_log(TC_LOG_ERR, "%s(): Failed to allocate memory(%d).", __FUNCTION__, *count * 3);
	return TC_ERR_OUT_OF_MEM;
}

/* Returns 0 if c is a hexadecimal digit, else -1. */
static int is_hex_char(char c)
{
	if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) {
		return 0;
	}
	return -1;
}

static int is_hex_str(char *str, size_t len)
{
	size_t i;

	for (i = 0; i < len; i++) {
		if (is_hex_char(str[i]) < 0) {
			return -1;
		}
	}
	return 0;
}

static int hex_to_int(char c)
{
	if (c >= '0' && c <= '9') {
		return c - '0';
	}
	if (c >= 'a' && c <= 'f') {
		return c - 'a' + 10;
	}
	if (c >= 'A' && c <= 'F') {
		return c - 'A' + 10;
	}
	return 0;
}

static char hexhex_to_char(char *str)
{
	return (hex_to_int(str[0]) << 4) + hex_to_int(str[1]);
}

/* Reads the service ID from a file name that starts with 6 hex digits and contains ".da"; returns 0, else -1. */
static int get_svc_id_from_fname(char *fname, char *id)
{
	if (strstr(fname, ".da") == NULL || is_hex_str(fname, 6) < 0) {
		return -1;
	}
	id[0] = hexhex_to_char(fname);
	id[1] = hexhex_to_char(fname + 2);
	id[2] = hexhex_to_char(fname + 4);
	return 0;
}

/* Registers the services of the files in root/dir; a missing directory is not an error. */
static tc_result_t get_services_from_dir(int *sp_count, char **sp_list, int *svc_count, char **svc_list, char *root,
    char *dir)
{
	tc_result_t result;
	char path[1024];
	char id[3];
	DIR *dp;
	struct dirent *ent;

	strcpy(path, root);
	strcat(path, dir);
	dp = opendir(path);
	if (dp != NULL) {
		/* NOTE: bug: the directory stays open when a registration fails */
		while ((ent = readdir(dp)) != NULL) {
			if (get_svc_id_from_fname(ent->d_name, id) != 0) {
				continue;
			}
			result = reg_sp_id(id, sp_count, sp_list);
			if (result != TC_OK) {
				return result;
			}
			result = reg_svc_id(id, svc_count, svc_list);
			if (result != TC_OK) {
				return result;
			}
		}
		if (closedir(dp) < 0) {
			write_log(TC_LOG_WARNING, "%s(): Failed to close a directory(%s). [%d]", __FUNCTION__, path,
			    errno);
		}
		return TC_OK;
	}
	if (errno == ENOENT) {
		return TC_OK;
	}
	write_log(TC_LOG_ERR, "%s(): Failed to opendir(%s). [%d]", __FUNCTION__, path, errno);
	return TC_ERR_FATAL;
}

tc_result_t get_service_data(char **roots, u_int nroots, char **dirs, u_int ndirs, int *sp_count, char **sp_list,
    int *svc_count, char **svc_list)
{
	tc_result_t result;
	u_int i;
	u_int j;

	for (i = 0; i < nroots; i++) {
		for (j = 0; j < ndirs; j++) {
			result = get_services_from_dir(sp_count, sp_list, svc_count, svc_list, roots[i], dirs[j]);
			if (result != TC_OK) {
				write_log(TC_LOG_ERR, "%s(): Error occurred. [%d]", __FUNCTION__, result);
				return result;
			}
		}
	}
	return TC_OK;
}

static tc_result_t get_services(int *sp_count, char **sp_list, int *svc_count, char **svc_list)
{
	tc_result_t result;
	char *roots[] = { SYSTEM_DIR, CORE_DIR };
	char *dirs[] = { "dnk" };

	result = get_service_data(roots, 2, dirs, 1, sp_count, sp_list, svc_count, svc_list);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Error occurred. [%d]", __FUNCTION__, result);
		return result;
	}
	return TC_OK;
}

static tc_result_t malloc_and_load_file(char *path, size_t size, u_char **data_p)
{
	int fd;

	*data_p = malloc(size);
	if (*data_p == NULL) {
		write_log(TC_LOG_ERR, "%s(): Failed to allocate memory(%d).", __FUNCTION__, size);
		return TC_ERR_OUT_OF_MEM;
	}
	fd = open(path, O_RDONLY);
	if (fd < 0) {
		write_log(TC_LOG_ERR, "%s(): Failed to open a file. [%d]", __FUNCTION__, errno);
		goto error;
	}
	if (read(fd, *data_p, size) != size) {
		write_log(TC_LOG_ERR, "%s(): Failed to read a file. [%d]", __FUNCTION__, errno);
		goto error;
	}
	if (close(fd) < 0) {
		write_log(TC_LOG_WARNING, "%s(): Failed to close a file. [%d]", __FUNCTION__, errno);
	}
	return TC_OK;

error:
	if (fd >= 0) {
		if (close(fd) < 0) {
			write_log(TC_LOG_WARNING, "%s(): Failed to close a file. [%d]", __FUNCTION__, errno);
		}
	}
	free(*data_p);
	*data_p = NULL;
	return TC_ERR_FATAL;
}

/*
 * Loads a security file of at least min_size bytes. A missing, empty or too short file gives
 * TC_ERR_SYSTEM_FILE_NOT_FOUND (a corrupt one is removed), a hard-linked one TC_ERR_SYSTEM_FILE_TAMPERED.
 */
static tc_result_t get_data(char *path, struct stat *st, u_char **data_p, size_t *size_p, size_t min_size)
{
	if (stat(path, st) < 0) {
		if (errno == ENOENT) {
			return TC_ERR_SYSTEM_FILE_NOT_FOUND;
		}
		write_log(TC_LOG_ERR, "%s(): Failed to get a file status(%s). [%d]", __FUNCTION__, path, errno);
		return TC_ERR_FATAL;
	}
	if (st->st_nlink > 1) {
		write_log(TC_LOG_ERR, "%s(): Detected hard links(%s,%d).", __FUNCTION__, path, st->st_nlink);
		return TC_ERR_SYSTEM_FILE_TAMPERED;
	}
	if (st->st_size == 0) {
		if (unlink(path) < 0) {
			write_log(TC_LOG_ERR, "%s(): Failed to remove a corrupt file(%s). [%d]", __FUNCTION__, path,
			    errno);
			return TC_ERR_FATAL;
		}
		return TC_ERR_SYSTEM_FILE_NOT_FOUND;
	}
	if (st->st_size < min_size) {
		write_log(TC_LOG_ERR, "%s(): Detected a corrupt file(%s,%d).", __FUNCTION__, path, st->st_size);
		if (unlink(path) < 0) {
			write_log(TC_LOG_ERR, "%s(): Failed to remove a corrupt file(%s). [%d]", __FUNCTION__, path,
			    errno);
			return TC_ERR_FATAL;
		}
		return TC_ERR_SYSTEM_FILE_NOT_FOUND;
	}
	*size_p = st->st_size;
	return malloc_and_load_file(path, st->st_size, data_p);
}

/* Checks a master (format version 0, then contents with an ICV bound to inode ino) and returns its contents. */
static tc_result_t verify_master(u_char *data, size_t size, ino_t ino, u_char **out_p, int *out_size_p)
{
	tsalwrap_ret_code_t ret;
	tc_result_t result;
	int version;

	memcpy(&version, data, sizeof(version));
	if (version != 0) {
		write_log(TC_LOG_ERR, "%s(): Unsupported format version(%d).", __FUNCTION__, version);
		return TC_ERR_FATAL;
	}
	*out_p = malloc(size);
	if (*out_p == NULL) {
		write_log(TC_LOG_ERR, "%s(): Failed to allocate memory(%d).", __FUNCTION__, size);
		return TC_ERR_OUT_OF_MEM;
	}
	if ((ret = drm_icv_verify(data + 4, size - 4, ino, *out_p, out_size_p)) != TC_SUCCESS) {
		result = tc_error_map(ret, "drm_icv_verify()");
		if (ret != TC_NG) {
			write_log(TC_LOG_ERR, "%s(): Failed to verify icv. [%d]", __FUNCTION__, result);
		} else {
			result = TC_ERR_SYSTEM_DATA;
		}
		free(*out_p);
		*out_p = NULL;
		return result;
	}
	return TC_OK;
}

static tc_result_t get_master_data(char *path, struct stat *st, u_char **out_p, int *out_size_p)
{
	tc_result_t result;
	u_char *data = NULL;
	size_t size;

	result = get_data(path, st, &data, &size, 24);
	if (result != TC_OK) {
		if (result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
			write_log(TC_LOG_ERR, "%s(): Failed to get data(%s). [%d]", __FUNCTION__, path, result);
		}
		return result;
	}
	result = verify_master(data, size, st->st_ino, out_p, out_size_p);
	if (result != TC_OK) {
		if (result == TC_ERR_SYSTEM_DATA) {
			if (unlink(path) < 0) {
				write_log(TC_LOG_ERR, "%s(): Failed to remove a corrupt file(%s). [%d]", __FUNCTION__,
				    path, errno);
			}
			result = TC_ERR_SYSTEM_FILE_NOT_FOUND;
		} else {
			write_log(TC_LOG_ERR, "%s(): Failed to verify master(%s). [%d]", __FUNCTION__, path, result);
		}
	}
	if (data != NULL) {
		free(data);
	}
	return result;
}

/*
 * Checks a backup: the first ICV binds the inode of its master and its own ctime (a copied file has a newer
 * ctime), the second the contents, returned in *out_p.
 */
static tc_result_t verify_backup(u_char *data, size_t size, struct stat *st, u_char **out_p, int *out_size_p,
    ino_t *ino_p)
{
	tsalwrap_ret_code_t ret;
	tc_result_t result;
	int version;
	time_t ctime;

	memcpy(&version, data, sizeof(version));
	if (version != 0) {
		write_log(TC_LOG_ERR, "%s(): Unsupported format version(%d).", __FUNCTION__, version);
		return TC_ERR_FATAL;
	}
	*out_p = malloc(size);
	if (*out_p == NULL) {
		write_log(TC_LOG_ERR, "%s(): Failed to allocate memory(%d).", __FUNCTION__, size);
		return TC_ERR_OUT_OF_MEM;
	}
	if ((ret = drm_icv_verify(data + 4, 28, st->st_ino, *out_p, out_size_p)) != TC_SUCCESS) {
		result = tc_error_map(ret, "drm_icv_verify()");
		if (ret != TC_NG) {
			write_log(TC_LOG_ERR, "%s(): Failed to verify icv(inode). [%d]", __FUNCTION__, result);
		} else {
			result = TC_ERR_SYSTEM_DATA;
		}
		free(*out_p);
		*out_p = NULL;
		return result;
	}
	memcpy(&ctime, *out_p + 4, sizeof(ctime));
	if (st->st_ctime < ctime || ctime + 3 < st->st_ctime) {
		write_log(TC_LOG_ERR, "%s(): Detected illegal file copy(%d,%d).", __FUNCTION__, st->st_ctime, ctime);
		free(*out_p);
		*out_p = NULL;
		return TC_ERR_SYSTEM_FILE_TAMPERED;
	}
	memcpy(ino_p, *out_p, sizeof(*ino_p));
	if ((ret = drm_icv_verify(data + 32, size - 32, st->st_ino, *out_p, out_size_p)) != TC_SUCCESS) {
		result = tc_error_map(ret, "drm_icv_verify()");
		if (ret != TC_NG) {
			write_log(TC_LOG_ERR, "%s(): Failed to verify icv. [%d]", __FUNCTION__, result);
		} else {
			result = TC_ERR_SYSTEM_DATA;
		}
		free(*out_p);
		*out_p = NULL;
		return result;
	}
	return TC_OK;
}

static tc_result_t get_backup_data(char *path, struct stat *st, u_char **out_p, int *out_size_p, ino_t *ino_p)
{
	tc_result_t result;
	u_char *data = NULL;
	size_t size;

	result = get_data(path, st, &data, &size, 52);
	if (result != TC_OK) {
		if (result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
			write_log(TC_LOG_ERR, "%s(): Failed to get data(%s). [%d]", __FUNCTION__, path, result);
		}
		return result;
	}
	result = verify_backup(data, size, st, out_p, out_size_p, ino_p);
	if (result != TC_OK) {
		if (result == TC_ERR_SYSTEM_DATA) {
			if (unlink(path) < 0) {
				write_log(TC_LOG_ERR, "%s(): Failed to remove a corrupt file(%s). [%d]", __FUNCTION__,
				    path, errno);
			}
			result = TC_ERR_SYSTEM_FILE_NOT_FOUND;
		} else {
			write_log(TC_LOG_ERR, "%s(): Failed to verify backup(%s). [%d]", __FUNCTION__, path, result);
		}
	}
	if (data != NULL) {
		free(data);
	}
	return result;
}

static tc_result_t remove_file_if_existed(char *path)
{
	if (access(path, F_OK) < 0) {
		if (errno == ENOENT) {
			return TC_OK;
		}
		write_log(TC_LOG_ERR, "%s(): Failed to access a file(%s). [%d]", __FUNCTION__, path, errno);
		return TC_ERR_FATAL;
	}
	if (unlink(path) >= 0) {
		return TC_OK;
	}
	write_log(TC_LOG_ERR, "%s(): Failed to remove a file(%s). [%d]", __FUNCTION__, path, errno);
	return TC_ERR_FATAL;
}

/* Writes a new master: format version, then the contents with their ICV bound to the inode of the file. */
static tc_result_t make_master(char *path, u_char *data, size_t size)
{
	tc_result_t result;
	int fd = -1;
	u_char *icv;
	struct stat st;
	int version;
	int icv_size;

	result = remove_file_if_existed(path);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to remove a file(%s). [%d]", __FUNCTION__, path, result);
		return result;
	}
	icv = malloc(size + 20);
	if (icv == NULL) {
		write_log(TC_LOG_ERR, "%s(): Failed to allocate memory(%d).", __FUNCTION__, size + 20);
		result = TC_ERR_OUT_OF_MEM;
		goto end;
	}
	fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0644);
	if (fd < 0) {
		write_log(TC_LOG_ERR, "%s(): Failed to create a file(%s). [%d]", __FUNCTION__, path, errno);
		result = TC_ERR_FATAL;
		goto end;
	}
	if (fstat(fd, &st) < 0) {
		write_log(TC_LOG_ERR, "%s(): Failed to get a file status(%s). [%d]", __FUNCTION__, path, errno);
		result = TC_ERR_FATAL;
		goto end;
	}
	version = 0;
	if (write(fd, &version, sizeof(version)) != sizeof(version)) {
		write_log(TC_LOG_ERR, "%s(): Failed to write a file(%s). [%d]", __FUNCTION__, path, errno);
		result = TC_ERR_FATAL;
		goto end;
	}
	result = tc_error_map(drm_icv_make(data, size, st.st_ino, icv, &icv_size), "drm_icv_make()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to make icv. [%d]", __FUNCTION__, result);
		goto end;
	}
	if (write(fd, icv, icv_size) != icv_size) {
		write_log(TC_LOG_ERR, "%s(): Failed to write a file(%s). [%d]", __FUNCTION__, path, errno);
		result = TC_ERR_FATAL;
	}

end:
	if (icv != NULL) {
		free(icv);
	}
	if (fd >= 0) {
		if (close(fd) < 0) {
			write_log(TC_LOG_WARNING, "%s(): Failed to close a file(%s). [%d]", __FUNCTION__, path, errno);
		}
	}
	return result;
}

/* Writes a new backup of the master with inode master_ino (see verify_backup()). */
static tc_result_t make_backup(char *path, u_char *data, size_t size, ino_t master_ino)
{
	tc_result_t result;
	int fd = -1;
	u_char *icv;
	struct stat st;
	struct {
		ino_t ino;
		time_t ctime;
	} info;
	int version;
	int icv_size;

	result = remove_file_if_existed(path);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to remove a file(%s). [%d]", __FUNCTION__, path, result);
		return result;
	}
	icv = malloc(size + 20);
	if (icv == NULL) {
		write_log(TC_LOG_ERR, "%s(): Failed to allocate memory(%d).", __FUNCTION__, size + 20);
		result = TC_ERR_OUT_OF_MEM;
		goto end;
	}
	fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0644);
	if (fd < 0) {
		write_log(TC_LOG_ERR, "%s(): Failed to create a file(%s). [%d]", __FUNCTION__, path, errno);
		result = TC_ERR_FATAL;
		goto end;
	}
	if (fstat(fd, &st) < 0) {
		write_log(TC_LOG_ERR, "%s(): Failed to get a file status(%s). [%d]", __FUNCTION__, path, errno);
		result = TC_ERR_FATAL;
		goto end;
	}
	version = 0;
	if (write(fd, &version, sizeof(version)) != sizeof(version)) {
		write_log(TC_LOG_ERR, "%s(): Failed to write a file(%s). [%d]", __FUNCTION__, path, errno);
		result = TC_ERR_FATAL;
		goto end;
	}
	memset(&info, 0, sizeof(info));
	info.ino = master_ino;
	info.ctime = st.st_ctime;
	result = tc_error_map(drm_icv_make((u_char *)&info, sizeof(info), st.st_ino, icv, &icv_size), "drm_icv_make()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to make icv(inode). [%d]", __FUNCTION__, result);
		goto end;
	}
	if (write(fd, icv, icv_size) != icv_size) {
		write_log(TC_LOG_ERR, "%s(): Failed to write a file(%s). [%d]", __FUNCTION__, path, errno);
		result = TC_ERR_FATAL;
		goto end;
	}
	result = tc_error_map(drm_icv_make(data, size, st.st_ino, icv, &icv_size), "drm_icv_make()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to make icv. [%d]", __FUNCTION__, result);
		goto end;
	}
	if (write(fd, icv, icv_size) != icv_size) {
		write_log(TC_LOG_ERR, "%s(): Failed to write a file(%s). [%d]", __FUNCTION__, path, errno);
		result = TC_ERR_FATAL;
	}

end:
	if (icv != NULL) {
		free(icv);
	}
	if (fd >= 0) {
		if (close(fd) < 0) {
			write_log(TC_LOG_WARNING, "%s(): Failed to close a file(%s). [%d]", __FUNCTION__, path, errno);
		}
	}
	return result;
}

static tc_result_t make_master_and_backup(char *master_path, char *backup_path, u_char *data, size_t size)
{
	tc_result_t result;
	struct stat st;

	result = make_master(master_path, data, size);
	if (result != TC_OK) {
		/* NOTE: bug: the path is logged with %d */
		write_log(TC_LOG_ERR, "%s(): Failed to make master(%d). [%d]", __FUNCTION__, master_path, result);
		return result;
	}
	if (stat(master_path, &st) < 0) {
		write_log(TC_LOG_ERR, "%s(): Failed to get a file status(%s). [%d]", __FUNCTION__, master_path, errno);
		return TC_ERR_FATAL;
	}
	result = make_backup(backup_path, data, size, st.st_ino);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to make backup(%d). [%d]", __FUNCTION__, backup_path, result);
		return result;
	}
	return TC_OK;
}

/*
 * Checks the three copies of a security file (master, previous master, backup) and rebuilds the missing or
 * broken ones from the copies that agree. mode is one of RESTORE_MODE_*.
 */
static tc_result_t restore_file(char paths[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE], u_int mode)
{
	tc_result_t result;
	tc_bool_t has_master = TC_TRUE;
	tc_bool_t has_prvmst = TC_TRUE;
	tc_bool_t has_backup = TC_TRUE;
	struct stat master_st;
	struct stat prvmst_st;
	struct stat backup_st;
	u_char *master_data = NULL;
	int master_size;
	u_char *prvmst_data = NULL;
	int prvmst_size;
	u_char *backup_data = NULL;
	int backup_size;
	ino_t backup_ino;

	result = get_master_data(paths[0], &master_st, &master_data, &master_size);
	if (result != TC_OK) {
		if (result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
			write_log(TC_LOG_ERR, "%s(): Failed to get master data(%s). [%d]", __FUNCTION__, paths[0],
			    result);
			goto end;
		}
		has_master = TC_FALSE;
	}
	result = get_master_data(paths[1], &prvmst_st, &prvmst_data, &prvmst_size);
	if (result != TC_OK) {
		if (result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
			write_log(TC_LOG_ERR, "%s(): Failed to get prvmst data(%s). [%d]", __FUNCTION__, paths[1],
			    result);
			goto end;
		}
		has_prvmst = TC_FALSE;
	}
	result = get_backup_data(paths[2], &backup_st, &backup_data, &backup_size, &backup_ino);
	if (result != TC_OK) {
		if (result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
			write_log(TC_LOG_ERR, "%s(): Failed to get backup data(%s). [%d]", __FUNCTION__, paths[2],
			    result);
			goto end;
		}
		has_backup = TC_FALSE;
	}

	if (has_master == TC_TRUE) {
		if (has_prvmst == TC_TRUE) {
			if (has_backup == TC_TRUE) {
				if (master_st.st_ino == backup_ino) {
					if (master_size == backup_size
					    && memcmp(master_data, backup_data, master_size) == 0) {
						result = TC_OK;
					} else {
						write_log(TC_LOG_WARNING, "%s(): Backup differs from master(%s).",
						    __FUNCTION__, paths[2]);
						result = TC_OK;
					}
				} else if (prvmst_st.st_ino == backup_ino) {
					if (prvmst_size == backup_size
					    && memcmp(prvmst_data, backup_data, prvmst_size) == 0) {
						result =
						    make_backup(paths[2], master_data, master_size, master_st.st_ino);
						if (result != TC_OK) {
							write_log(TC_LOG_ERR,
							    "%s(): Failed to make backup from master(%s). [%d]",
							    __FUNCTION__, paths[2], result);
						}
					} else {
						write_log(TC_LOG_WARNING, "%s(): Backup differs from prvmst(%s).",
						    __FUNCTION__, paths[2]);
						result =
						    make_backup(paths[2], master_data, master_size, master_st.st_ino);
						if (result != TC_OK) {
							write_log(TC_LOG_ERR,
							    "%s(): Failed to make backup from master(%s). [%d]",
							    __FUNCTION__, paths[2], result);
						}
					}
				} else {
					write_log(TC_LOG_WARNING,
					    "%s(): Ino in backup differs from master and prvmst(%s).", __FUNCTION__,
					    paths[2]);
					if ((master_size == backup_size
					        && memcmp(master_data, backup_data, master_size) == 0)
					    || (prvmst_size == backup_size
					        && memcmp(prvmst_data, backup_data, prvmst_size) == 0)) {
						result =
						    make_backup(paths[2], master_data, master_size, master_st.st_ino);
						if (result != TC_OK) {
							write_log(TC_LOG_ERR,
							    "%s(): Failed to backup from master(%s). [%d]",
							    __FUNCTION__, paths[2], result);
						}
					} else {
						write_log(TC_LOG_ERR,
						    "%s(): Backup differs from master and prvmst(%s). Give up.",
						    __FUNCTION__, paths[2]);
						result = TC_ERR_SYSTEM_DATA;
					}
				}
			} else {
				result = make_backup(paths[2], master_data, master_size, master_st.st_ino);
				if (result != TC_OK) {
					write_log(TC_LOG_ERR, "%s(): Failed to make backup from master(%s). [%d]",
					    __FUNCTION__, paths[2], result);
				}
			}
		} else {
			if (has_backup == TC_TRUE) {
				if (master_st.st_ino == backup_ino) {
					if (master_size == backup_size
					    && memcmp(master_data, backup_data, master_size) == 0) {
						result = TC_OK;
					} else {
						write_log(TC_LOG_WARNING,
						    "%s(): Backup differs from master(%s). (no prvmst)", __FUNCTION__,
						    paths[2]);
						result = make_master(paths[1], backup_data, backup_size);
						if (result != TC_OK) {
							write_log(TC_LOG_ERR,
							    "%s(): Failed to make prvmst from backup(%s). [%d]",
							    __FUNCTION__, paths[1], result);
						}
					}
				} else {
					result = make_master(paths[1], backup_data, backup_size);
					if (result != TC_OK) {
						write_log(TC_LOG_ERR,
						    "%s(): Failed to make prvmst from backup(%s). [%d]", __FUNCTION__,
						    paths[1], result);
						goto end;
					}
					result = make_backup(paths[2], master_data, master_size, master_st.st_ino);
					if (result != TC_OK) {
						write_log(TC_LOG_ERR,
						    "%s(): Failed to make backup from master(%s). [%d]", __FUNCTION__,
						    paths[2], result);
					}
				}
			} else {
				result = make_backup(paths[2], master_data, master_size, master_st.st_ino);
				if (result != TC_OK) {
					write_log(TC_LOG_ERR, "%s(): Failed to make backup from master(%s). [%d]",
					    __FUNCTION__, paths[2], result);
				}
			}
		}
	} else {
		if (has_prvmst == TC_TRUE) {
			if (has_backup == TC_TRUE) {
				if (prvmst_st.st_ino == backup_ino) {
					if (prvmst_size == backup_size
					    && memcmp(prvmst_data, backup_data, prvmst_size) == 0) {
						if (rename(paths[1], paths[0]) < 0) {
							write_log(TC_LOG_ERR,
							    "%s(): Failed to rename a file(%s,%s). [%d]", __FUNCTION__,
							    paths[1], paths[0], errno);
							result = TC_ERR_FATAL;
						} else {
							result = TC_OK;
						}
					} else {
						write_log(TC_LOG_WARNING,
						    "%s(): Backup differs from prvmst(%s). (no master)", __FUNCTION__,
						    paths[2]);
						if (rename(paths[1], paths[0]) < 0) {
							write_log(TC_LOG_ERR,
							    "%s(): Failed to rename a file(%s,%s). [%d]", __FUNCTION__,
							    paths[1], paths[0], errno);
							result = TC_ERR_FATAL;
						} else {
							result = TC_OK;
						}
					}
				} else {
					result = make_master_and_backup(paths[0], paths[2], backup_data, backup_size);
					if (result != TC_OK) {
						write_log(TC_LOG_ERR,
						    "%s(): Failed to make master and backup(%s). [%d]", __FUNCTION__,
						    paths[0], result);
					}
				}
			} else {
				if (rename(paths[1], paths[0]) < 0) {
					write_log(TC_LOG_ERR, "%s(): Failed to rename a file(%s,%s). [%d]",
					    __FUNCTION__, paths[1], paths[0], errno);
					result = TC_ERR_FATAL;
					goto end;
				}
				result = make_backup(paths[2], prvmst_data, prvmst_size, prvmst_st.st_ino);
				if (result != TC_OK) {
					write_log(TC_LOG_ERR, "%s(): Failed to make backup from prvmst(%s). [%d]",
					    __FUNCTION__, paths[2], result);
				}
			}
		} else {
			if (has_backup == TC_TRUE) {
				result = make_master_and_backup(paths[0], paths[2], backup_data, backup_size);
				if (result != TC_OK) {
					write_log(TC_LOG_ERR, "%s(): Failed to make master and backup(%s). [%d]",
					    __FUNCTION__, paths[0], result);
				}
			} else {
				switch (mode) {
				case RESTORE_MODE_REQUIRED:
					write_log(TC_LOG_ERR, "%s(): Detected no correct file(%s).", __FUNCTION__,
					    paths[0]);
					result = TC_ERR_SYSTEM_FILE_NOT_FOUND;
					break;
				case RESTORE_MODE_QUIET:
					result = TC_ERR_SYSTEM_FILE_NOT_FOUND;
					break;
				case RESTORE_MODE_OPTIONAL:
					result = TC_OK;
					break;
				}
			}
		}
	}

end:
	if (master_data != NULL) {
		free(master_data);
	}
	if (prvmst_data != NULL) {
		free(prvmst_data);
	}
	if (backup_data != NULL) {
		free(backup_data);
	}
	return result;
}

static tc_result_t restore_smd(char sp_id)
{
	tc_result_t result;
	char paths[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE];

	make_paths_smd(sp_id, paths);
	result = restore_file(paths, RESTORE_MODE_REQUIRED);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to restore file(%02x). [%d]", __FUNCTION__, (u_char)sp_id, result);
	}
	return result;
}

static tc_result_t restore_icv(char sp_id)
{
	tc_result_t result;
	char paths[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE];

	make_paths_icv(sp_id, paths);
	result = restore_file(paths, RESTORE_MODE_REQUIRED);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to restore file(%02x). [%d]", __FUNCTION__, (u_char)sp_id, result);
	}
	return result;
}

static tc_result_t restore_colist(char sp_id)
{
	tc_result_t result;
	char paths[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE];

	make_paths_colist(sp_id, paths);
	result = restore_file(paths, RESTORE_MODE_OPTIONAL);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to restore file(%02x). [%d]", __FUNCTION__, (u_char)sp_id, result);
	}
	return result;
}

static tc_result_t restore_ustat(u_char *id)
{
	tc_result_t result;
	char paths[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE];

	make_paths_ustat(id, paths);
	result = restore_file(paths, RESTORE_MODE_REQUIRED);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to restore file(%02x%02x%02x). [%d]", __FUNCTION__, id[0], id[1],
		    id[2], result);
	}
	return result;
}

static tc_result_t restore_dnk(u_char *id)
{
	tc_result_t result;
	char paths[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE];

	make_paths_dnk(id, paths);
	result = restore_file(paths, RESTORE_MODE_REQUIRED);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to restore file(%02x%02x%02x). [%d]", __FUNCTION__, id[0], id[1],
		    id[2], result);
	}
	return result;
}

static tc_result_t restore_cert(u_char *id)
{
	tc_result_t result;
	char paths[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE];

	make_paths_cert_node(id, paths);
	result = restore_file(paths, RESTORE_MODE_REQUIRED);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to restore file(%02x%02x%02x(node)). [%d]", __FUNCTION__, id[0],
		    id[1], id[2], result);
		return result;
	}
	if (memcmp(id, "", 1) == 0) {
		return TC_OK;
	}
	make_paths_cert_sp(id, paths);
	result = restore_file(paths, RESTORE_MODE_REQUIRED);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to restore file(%02x%02x%02x(sp)). [%d]", __FUNCTION__, id[0],
		    id[1], id[2], result);
	}
	return result;
}

static tc_result_t restore_ekb(u_char *id)
{
	tc_result_t result;
	char paths[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE];

	if (memcmp(id, "", 1) != 0) {
		return TC_OK;
	}
	make_paths_ekb(id, paths);
	result = restore_file(paths, RESTORE_MODE_REQUIRED);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to restore file(%02x%02x%02x). [%d]", __FUNCTION__, id[0], id[1],
		    id[2], result);
	}
	return result;
}

/* Checks the system data of service index with the DRM: smd, icv and colist of the provider, ustat and dnk. */
static tc_result_t verify_combs(u_char **data, int *sizes, u_char *svc_id, int index)
{
	tc_result_t result;
	tc_result_t fin_result;
	drm_context_t drm_context;
	drm_file_table_t ftable;

	result = tc_error_map(drm_init(svc_id, &drm_context), "drm_init()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to init drm(%02x%02x%02x). [%d]", __FUNCTION__, svc_id[0],
		    svc_id[1], svc_id[2], result);
		return result;
	}
	memcpy(ftable.sp_id, svc_id, 3);
	ftable.flag = DRM_FTABLE_USTAT | DRM_FTABLE_SMD | DRM_FTABLE_ICV | DRM_FTABLE_DNK;
	ftable.smd_p = data[0];
	ftable.smd_size = sizes[0];
	ftable.icv_p = data[1];
	ftable.icv_size = sizes[1];
	ftable.ustat_p = data[3 + index * 2];
	ftable.ustat_size = sizes[3 + index * 2];
	ftable.dnk_p = data[4 + index * 2];
	ftable.dnk_size = sizes[4 + index * 2];
	result = tc_error_map(drm_context.icv_verify_test("\001\017P\000\000\000\2315", data[2], sizes[2], &ftable),
	    "icv_verify_test()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to verify icv(%02x%02x%02x,%d). [%d]", __FUNCTION__, svc_id[0],
		    svc_id[1], svc_id[2], index, result);
	}
	fin_result = tc_error_map(drm_fin(&drm_context), "drm_fin()");
	if (fin_result != TC_OK) {
		write_log(TC_LOG_WARNING, "%s(): Failed to finish drm(%02x%02x%02x,%d). [%d]", __FUNCTION__, svc_id[0],
		    svc_id[1], svc_id[2], index, fin_result);
	}
	return result;
}

/*
 * Checks one combination of copies (combs[i]: 0 master, 1 previous master) of the system data of a service
 * provider. When it verifies, each previous master it uses becomes the master (a missing optional one removes the
 * master and its backup).
 */
static tc_result_t check_sd_combs_sp_id(char (*paths)[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE], u_char *svc_ids,
    int *combs, int nsvc)
{
	struct stat *st;
	u_char **data = NULL;
	int *sizes = NULL;
	tc_result_t result = TC_OK;
	int i;

	st = malloc((nsvc * 2 + 3) * sizeof(struct stat));
	if (st == NULL) {
		write_log(TC_LOG_ERR, "%s(): Failed to allocate memory(%d).", __FUNCTION__,
		    (nsvc * 2 + 3) * sizeof(struct stat));
		result = TC_ERR_OUT_OF_MEM;
		goto end;
	}
	data = malloc((nsvc * 2 + 3) * sizeof(u_char *));
	if (data == NULL) {
		write_log(TC_LOG_ERR, "%s(): Failed to allocate memory(%d).", __FUNCTION__,
		    (nsvc * 2 + 3) * sizeof(u_char *));
		result = TC_ERR_OUT_OF_MEM;
		goto end;
	}
	for (i = 0; i < nsvc * 2 + 3; i++) {
		data[i] = NULL;
	}
	sizes = malloc((nsvc * 2 + 3) * sizeof(int));
	if (sizes == NULL) {
		write_log(TC_LOG_ERR, "%s(): Failed to allocate memory(%d).", __FUNCTION__,
		    (nsvc * 2 + 3) * sizeof(int));
		result = TC_ERR_OUT_OF_MEM;
		goto end;
	}

	for (i = 0; i < nsvc * 2 + 3; i++) {
		result = get_master_data(paths[i][combs[i]], &st[i], &data[i], &sizes[i]);
		if (result != TC_OK) {
			if (result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
				write_log(TC_LOG_ERR, "%s(): Failed to get data(%s,%d,%d). [%d]", __FUNCTION__,
				    paths[i][combs[i]], i, combs[i], result);
				goto end;
			}
			if (i != 2) {
				result = TC_ERR_SYSTEM_DATA;
				goto end;
			}
			data[i] = NULL;
			sizes[i] = 0;
		}
	}
	for (i = 0; i < nsvc; i++) {
		result = verify_combs(data, sizes, &svc_ids[i * 3], i);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s(): Failed to verify combinations(%d). [%d]", __FUNCTION__, i, result);
			goto end;
		}
	}
	for (i = 0; i < nsvc * 2 + 3; i++) {
		if (combs[i] == 0) {
			continue;
		}
		if (sizes[i] != 0) {
			write_log(TC_LOG_NOTICE, "%s(): make master and backup from prvmst(%s,%d).", __FUNCTION__,
			    paths[i][0], i);
			result = make_master_and_backup(paths[i][0], paths[i][2], data[i], sizes[i]);
			if (result != TC_OK) {
				write_log(TC_LOG_ERR, "%s(): Failed to make master and backup from prvmst(%s,%d). [%d]",
				    __FUNCTION__, paths[i][0], i, result);
				goto end;
			}
		} else {
			write_log(TC_LOG_NOTICE, "%s(): remove master and backup (%s,%s)", __FUNCTION__, paths[i][0],
			    paths[i][2]);
			if (unlink(paths[i][0]) < 0) {
				write_log(TC_LOG_ERR, "%s(): Failed to unlink(%s). [%d]", __FUNCTION__, paths[i][0],
				    errno);
				result = TC_ERR_FATAL;
				goto end;
			}
			if (unlink(paths[i][2]) < 0) {
				write_log(TC_LOG_ERR, "%s(): Failed to unlink(%s). [%d]", __FUNCTION__, paths[i][2],
				    errno);
				result = TC_ERR_FATAL;
				goto end;
			}
		}
	}

end:
	if (sizes != NULL) {
		free(sizes);
	}
	if (data != NULL) {
		for (i = 0; i < nsvc * 2 + 3; i++) {
			if (data[i] != NULL) {
				free(data[i]);
			}
		}
		free(data);
	}
	if (st != NULL) {
		free(st);
	}
	return result;
}

/* Tries every combination of copies of the files from level on until one is not TC_ERR_SYSTEM_DATA. */
static tc_result_t check_sd_combs_nest(int level, int nlevels, char (*paths)[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE],
    u_char *svc_ids, int *combs, int nsvc)
{
	tc_result_t result;

	if (level == nlevels) {
		return check_sd_combs_sp_id(paths, svc_ids, combs, nsvc);
	}
	for (combs[level] = 0; combs[level] < 2; combs[level]++) {
		result = check_sd_combs_nest(level + 1, nlevels, paths, svc_ids, combs, nsvc);
		if (result != TC_ERR_SYSTEM_DATA) {
			return result;
		}
	}
	return TC_ERR_SYSTEM_DATA;
}

/* Finds, for each service provider, a combination of copies of its system data that verifies. */
static tc_result_t check_sd_combs(int nsp, char *sp_list, int nsvc, char *svc_list)
{
	char (*paths)[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE];
	u_char *svc_ids = NULL;
	int *combs = NULL;
	tc_result_t result = TC_OK;
	tc_result_t ret = TC_OK;
	int i;
	int j;
	int n;

	paths = malloc((nsvc * 2 + 3) * sizeof(*paths));
	if (paths == NULL) {
		write_log(TC_LOG_ERR, "%s(): Failed to allocate memory(%d).", __FUNCTION__,
		    (nsvc * 2 + 3) * sizeof(*paths));
		result = TC_ERR_OUT_OF_MEM;
		goto end;
	}
	combs = malloc((nsvc * 2 + 3) * sizeof(int));
	if (combs == NULL) {
		write_log(TC_LOG_ERR, "%s(): Failed to allocate memory(%d).", __FUNCTION__,
		    (nsvc * 2 + 3) * sizeof(int));
		result = TC_ERR_OUT_OF_MEM;
		goto end;
	}
	svc_ids = malloc(nsvc * 3);
	if (svc_ids == NULL) {
		/* NOTE: bug: the size logged is not the size allocated */
		write_log(TC_LOG_ERR, "%s(): Failed to allocate memory(%d).", __FUNCTION__, (nsvc + 3) * 3);
		result = TC_ERR_OUT_OF_MEM;
		goto end;
	}

	for (i = 0; i < nsp; i++) {
		make_paths_smd(sp_list[i], paths[0]);
		make_paths_icv(sp_list[i], paths[1]);
		make_paths_colist(sp_list[i], paths[2]);
		n = 0;
		for (j = 0; j < nsvc; j++) {
			if (sp_list[i] == svc_list[j * 3]) {
				make_paths_ustat(&svc_list[j * 3], paths[3 + n * 2]);
				make_paths_dnk(&svc_list[j * 3], paths[4 + n * 2]);
				memcpy(&svc_ids[n * 3], &svc_list[j * 3], 3);
				n++;
			}
		}
		result = check_sd_combs_nest(0, n * 2 + 3, paths, svc_ids, combs, n);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s(): Failed to check combination(%02x). [%d]", __FUNCTION__, sp_list[i],
			    result);
			if (result != TC_ERR_SYSTEM_DATA) {
				goto end;
			}
			ret = TC_ERR_SYSTEM_DATA;
		}
		for (j = 0; j < nsvc; j++) {
			result = restore_cert((u_char *)&svc_list[j * 3]);
			if (result != TC_OK) {
				write_log(TC_LOG_ERR, "%s(): Failed to restore cert(%02x%02x%02x). [%d]", __FUNCTION__,
				    (u_char)svc_list[j * 3], (u_char)svc_list[j * 3 + 1], (u_char)svc_list[j * 3 + 2],
				    result);
				if (result != TC_ERR_SYSTEM_DATA && result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
					goto end;
				}
				ret = TC_ERR_SYSTEM_DATA;
			}
			result = restore_ekb((u_char *)&svc_list[j * 3]);
			if (result != TC_OK) {
				write_log(TC_LOG_ERR, "%s(): Failed to restore ekb(%02x%02x%02x). [%d]", __FUNCTION__,
				    (u_char)svc_list[j * 3], (u_char)svc_list[j * 3 + 1], (u_char)svc_list[j * 3 + 2],
				    result);
				if (result != TC_ERR_SYSTEM_DATA && result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
					goto end;
				}
				ret = TC_ERR_SYSTEM_DATA;
			}
		}
	}
	if (ret != TC_OK) {
		result = ret;
	}

end:
	if (paths != NULL) {
		free(paths);
	}
	if (svc_ids != NULL) {
		free(svc_ids);
	}
	if (combs != NULL) {
		free(combs);
	}
	return result;
}

/* Restores the system data (smd, icv, colist, ustat, dnk, cert, ekb) of every service, then checks them. */
static tc_result_t tc_restore_system_data(void)
{
	tc_result_t result;
	tc_result_t ret;
	int nsp = 0;
	char *sp_list = NULL;
	int nsvc = 0;
	char *svc_list = NULL;
	int i;

	result = get_services(&nsp, &sp_list, &nsvc, &svc_list);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to get list of services. [%d]", __FUNCTION__, result);
		goto end;
	}
	ret = TC_OK;
	for (i = 0; i < nsp; i++) {
		result = restore_smd(sp_list[i]);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s(): Failed to restore smd(%02x). [%d]", __FUNCTION__,
			    (u_char)sp_list[i], result);
			if (result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
				if (result != TC_ERR_SYSTEM_DATA) {
					goto end;
				}
				ret = TC_ERR_SYSTEM_DATA;
			}
		}
		result = restore_icv(sp_list[i]);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s(): Failed to restore icv(%02x). [%d]", __FUNCTION__,
			    (u_char)sp_list[i], result);
			if (result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
				if (result != TC_ERR_SYSTEM_DATA) {
					goto end;
				}
				ret = TC_ERR_SYSTEM_DATA;
			}
		}
		result = restore_colist(sp_list[i]);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s(): Failed to restore colist(%02x). [%d]", __FUNCTION__,
			    (u_char)sp_list[i], result);
			if (result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
				if (result != TC_ERR_SYSTEM_DATA) {
					goto end;
				}
				ret = TC_ERR_SYSTEM_DATA;
			}
		}
	}
	for (i = 0; i < nsvc; i++) {
		result = restore_ustat((u_char *)&svc_list[i * 3]);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s(): Failed to restore ustat(%02x%02x%02x). [%d]", __FUNCTION__,
			    (u_char)svc_list[i * 3], (u_char)svc_list[i * 3 + 1], (u_char)svc_list[i * 3 + 2], result);
			if (result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
				if (result != TC_ERR_SYSTEM_DATA) {
					goto end;
				}
				ret = TC_ERR_SYSTEM_DATA;
			}
		}
		result = restore_dnk((u_char *)&svc_list[i * 3]);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s(): Failed to restore dnk(%02x%02x%02x). [%d]", __FUNCTION__,
			    (u_char)svc_list[i * 3], (u_char)svc_list[i * 3 + 1], (u_char)svc_list[i * 3 + 2], result);
			if (result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
				if (result != TC_ERR_SYSTEM_DATA) {
					goto end;
				}
				ret = TC_ERR_SYSTEM_DATA;
			}
		}
		result = restore_cert((u_char *)&svc_list[i * 3]);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s(): Failed to restore cert(%02x%02x%02x). [%d]", __FUNCTION__,
			    (u_char)svc_list[i * 3], (u_char)svc_list[i * 3 + 1], (u_char)svc_list[i * 3 + 2], result);
			if (result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
				if (result != TC_ERR_SYSTEM_DATA) {
					goto end;
				}
				ret = TC_ERR_SYSTEM_DATA;
			}
		}
		result = restore_ekb((u_char *)&svc_list[i * 3]);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s(): Failed to restore ekb(%02x%02x%02x). [%d]", __FUNCTION__,
			    (u_char)svc_list[i * 3], (u_char)svc_list[i * 3 + 1], (u_char)svc_list[i * 3 + 2], result);
			if (result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
				if (result != TC_ERR_SYSTEM_DATA) {
					goto end;
				}
				ret = TC_ERR_SYSTEM_DATA;
			}
		}
	}
	if (ret != TC_OK) {
		result = ret;
		write_log(TC_LOG_ERR, "%s(): Failed to restore system data(files). [%d]", __FUNCTION__, result);
		goto end;
	}

	nsp = 0;
	if (sp_list != NULL) {
		free(sp_list);
		sp_list = NULL;
	}
	nsvc = 0;
	if (svc_list != NULL) {
		free(svc_list);
		svc_list = NULL;
	}
	result = get_services(&nsp, &sp_list, &nsvc, &svc_list);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to get list of services. [%d]", __FUNCTION__, result);
		goto end;
	}
	if (nsp == 0) {
		write_log(TC_LOG_ERR, "%s(): No service. [%d]", __FUNCTION__, TC_ERR_SYSTEM_DATA);
		result = TC_ERR_SYSTEM_DATA;
		goto end;
	}
	result = check_sd_combs(nsp, sp_list, nsvc, svc_list);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to check combinations of system data. [%d]", __FUNCTION__, result);
	}

end:
	if (sp_list != NULL) {
		free(sp_list);
	}
	if (svc_list != NULL) {
		free(svc_list);
	}
	return result;
}

/* Adds the 4-byte EKB version at ver to the list of *count versions unless it is already there. */
static tc_result_t reg_ekb(char *ver, int *count, char **list)
{
	int i;
	char *p;

	for (i = 0; i < *count; i++) {
		if (memcmp(*list + i * 4, ver, 4) == 0) {
			return TC_OK;
		}
	}
	(*count)++;
	if (*list == NULL) {
		*list = malloc(4);
		if (*list == NULL) {
			goto error;
		}
	} else {
		p = realloc(*list, *count * 4);
		if (p == NULL) {
			goto error;
		}
		*list = p;
	}
	memcpy(*list + (*count - 1) * 4, ver, 4);
	return TC_OK;

error:
	write_log(TC_LOG_ERR, "%s(): Failed to allocate memory(%d).", __FUNCTION__, *count * 4);
	return TC_ERR_OUT_OF_MEM;
}

/* Reads the EKB version from a file name that starts with 8 hex digits and contains ".ek"; returns 0, else -1. */
static int get_ekb_from_fname(char *fname, char *ver)
{
	if (strstr(fname, ".ek") == NULL || is_hex_str(fname, 8) < 0) {
		return -1;
	}
	ver[0] = hexhex_to_char(fname);
	ver[1] = hexhex_to_char(fname + 2);
	ver[2] = hexhex_to_char(fname + 4);
	ver[3] = hexhex_to_char(fname + 6);
	return 0;
}

static tc_result_t get_ekb_vers_from_dir(int *count, char **list, char *root)
{
	tc_result_t result;
	char path[1024];
	char ver[4];
	DIR *dp;
	struct dirent *ent;

	strcpy(path, root);
	strcat(path, "ekb");
	dp = opendir(path);
	if (dp != NULL) {
		/* NOTE: bug: the directory stays open when a registration fails */
		while ((ent = readdir(dp)) != NULL) {
			if (get_ekb_from_fname(ent->d_name, ver) != 0) {
				continue;
			}
			result = reg_ekb(ver, count, list);
			if (result != TC_OK) {
				return result;
			}
		}
		if (closedir(dp) < 0) {
			write_log(TC_LOG_WARNING, "%s(): Failed to close a directory(%s). [%d]", __FUNCTION__, path,
			    errno);
		}
		return TC_OK;
	}
	if (errno == ENOENT) {
		return TC_OK;
	}
	write_log(TC_LOG_ERR, "%s(): Failed to opendir(%s). [%d]", __FUNCTION__, path, errno);
	return TC_ERR_FATAL;
}

static tc_result_t get_ekb_vers(int *count, char **list)
{
	tc_result_t result;
	char *roots[] = { SYSTEM_DIR, CORE_DIR };
	u_int i;

	for (i = 0; i < sizeof(roots) / sizeof(roots[0]); i++) {
		result = get_ekb_vers_from_dir(count, list, roots[i]);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s(): Error occurred. [%d]", __FUNCTION__, result);
			return result;
		}
	}
	return TC_OK;
}

static tc_result_t restore_pdekb(char *ver)
{
	tc_result_t result;
	char paths[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE];

	sprintf(paths[0], "%s%s/%02x%02x%02x%02x%s", SYSTEM_DIR, "ekb", (u_char)ver[0], (u_char)ver[1], (u_char)ver[2],
	    (u_char)ver[3], ".ekb");
	sprintf(paths[1], "%s%s/%02x%02x%02x%02x%s", SYSTEM_DIR, "ekb", (u_char)ver[0], (u_char)ver[1], (u_char)ver[2],
	    (u_char)ver[3], ".ek0");
	sprintf(paths[2], "%s%s/%02x%02x%02x%02x%s", CORE_DIR, "ekb", (u_char)ver[0], (u_char)ver[1], (u_char)ver[2],
	    (u_char)ver[3], ".ekb");
	result = restore_file(paths, RESTORE_MODE_QUIET);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to restore file(%02x%02x%02x%02x). [%d]", __FUNCTION__,
		    (u_char)ver[0], (u_char)ver[1], (u_char)ver[2], (u_char)ver[3], result);
	}
	return result;
}

static tc_result_t restore_ekb_table(void)
{
	tc_result_t result;
	char paths[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE];

	sprintf(paths[0], "%s%s/%s%s", SYSTEM_DIR, "ekb", "ekb_table", ".dat");
	sprintf(paths[1], "%s%s/%s%s", SYSTEM_DIR, "ekb", "ekb_table", ".da0");
	sprintf(paths[2], "%s%s/%s%s", CORE_DIR, "ekb", "ekb_table", ".dat");
	result = restore_file(paths, RESTORE_MODE_REQUIRED);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to restore file. [%d]", __FUNCTION__, result);
	}
	return result;
}

static tc_result_t restore_ekb_table_mac(void)
{
	tc_result_t result;
	char paths[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE];

	sprintf(paths[0], "%s%s/%s%s", SYSTEM_DIR, "misc", "ffff", ".dat");
	sprintf(paths[1], "%s%s/%s%s", SYSTEM_DIR, "misc", "ffff", ".da0");
	sprintf(paths[2], "%s%s/%s%s", CORE_DIR, "misc", "ffff", ".dat");
	result = restore_file(paths, RESTORE_MODE_REQUIRED);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to restore file. [%d]", __FUNCTION__, result);
	}
	return result;
}

static tc_result_t restore_device_sal(void)
{
	tc_result_t result;
	char paths[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE];

	sprintf(paths[0], "%s%s/%s%s", SYSTEM_DIR, "ekb", "device", ".sal");
	sprintf(paths[1], "%s%s/%s%s", SYSTEM_DIR, "ekb", "device", ".sa0");
	sprintf(paths[2], "%s%s/%s%s", CORE_DIR, "ekb", "device", ".sal");
	result = restore_file(paths, RESTORE_MODE_REQUIRED);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to restore file. [%d]", __FUNCTION__, result);
	}
	return result;
}

static tc_result_t remove_file(char paths[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE])
{
	tc_result_t result;
	int i;

	for (i = 0; i < RESTORE_PATH_COUNT; i++) {
		result = remove_file_if_existed(paths[i]);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s(): Failed to remove a file(%s). [%d]", __FUNCTION__, paths[i],
			    result);
			return result;
		}
	}
	return TC_OK;
}

static tc_result_t remove_pdekb(char *ver)
{
	tc_result_t result;
	char paths[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE];

	sprintf(paths[0], "%s%s/%02x%02x%02x%02x%s", SYSTEM_DIR, "ekb", (u_char)ver[0], (u_char)ver[1], (u_char)ver[2],
	    (u_char)ver[3], ".ekb");
	sprintf(paths[1], "%s%s/%02x%02x%02x%02x%s", SYSTEM_DIR, "ekb", (u_char)ver[0], (u_char)ver[1], (u_char)ver[2],
	    (u_char)ver[3], ".ek0");
	sprintf(paths[2], "%s%s/%02x%02x%02x%02x%s", CORE_DIR, "ekb", (u_char)ver[0], (u_char)ver[1], (u_char)ver[2],
	    (u_char)ver[3], ".ekb");
	result = remove_file(paths);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to remove file(%02x%02x%02x%02x). [%d]", __FUNCTION__,
		    (u_char)ver[0], (u_char)ver[1], (u_char)ver[2], (u_char)ver[3], result);
	}
	return result;
}

/* Checks the master of the EKB of version ver; a broken one is removed (and the result is that of the removal). */
static tc_result_t verify_pdekb(char *ver)
{
	tc_result_t result;
	char path[RESTORE_PATH_SIZE];
	struct stat st;
	char *data = NULL;
	int size;

	sprintf(path, "%s%s/%02x%02x%02x%02x%s", SYSTEM_DIR, "ekb", (u_char)ver[0], (u_char)ver[1], (u_char)ver[2],
	    (u_char)ver[3], ".ekb");
	result = get_master_data(path, &st, (u_char **)&data, &size);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to get master data(%s). [%d]", __FUNCTION__, path, result);
		goto end;
	}
	if (size < sizeof(u_int)) {
		write_log(TC_LOG_ERR, "%s(): size error(%s,%d).", __FUNCTION__, path, size);
		result = TC_ERR_SYSTEM_DATA;
		goto end;
	}
	if (ver[0] != data[0] || ver[1] != data[1] || ver[2] != data[2] || ver[3] != data[3]) {
		write_log(TC_LOG_ERR, "%s(): wrong version(%s,%02x%02x%02x%02x,%02x%02x%02x%02x).", __FUNCTION__, path,
		    (u_char)ver[0], (u_char)ver[1], (u_char)ver[2], (u_char)ver[3], (u_char)data[0], (u_char)data[1],
		    (u_char)data[2], (u_char)data[3]);
		result = TC_ERR_SYSTEM_DATA;
		goto end;
	}
	result = tc_error_map(lcm_verify_ekb((u_char *)data, size), "lcm_verify_ekb()");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to veriry ekb(%s,%02x%02x%02x%02x). [%d]", __FUNCTION__, path,
		    (u_char)ver[0], (u_char)ver[1], (u_char)ver[2], (u_char)ver[3], result);
	}

end:
	if (data != NULL) {
		free(data);
	}
	if (result == TC_ERR_SYSTEM_DATA) {
		result = remove_pdekb(ver);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s(): Failed to remove ekb(%s,%02x%02x%02x%02x). [%d]", __FUNCTION__,
			    path, (u_char)ver[0], (u_char)ver[1], (u_char)ver[2], (u_char)ver[3], result);
		}
	}
	return result;
}

static tc_result_t verify_device_sal_data(u_char *data, size_t size)
{
	u_int version;
	u_int algorithm;

	if (size < 10) {
		write_log(TC_LOG_ERR, "%s(): size error(%d).", __FUNCTION__, size);
		return TC_ERR_SYSTEM_DATA;
	}
	if (!verify_device_sal(data, size, TC_TRUE, &version, &algorithm)) {
		write_log(TC_LOG_ERR, "%s(): Failed to verify device.sal.", __FUNCTION__);
		return TC_ERR_SYSTEM_DATA;
	}
	return TC_OK;
}

/* Checks device.sal, falls back on its previous master, and resets it to the initial one when both are broken. */
static tc_result_t verify_device_sal_file(void)
{
	tc_result_t result;
	char paths[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE];
	struct stat st;
	u_char *data = NULL;
	int size;
	const u_char *initial_data;
	size_t initial_size;

	sprintf(paths[0], "%s%s/%s%s", SYSTEM_DIR, "ekb", "device", ".sal");
	sprintf(paths[1], "%s%s/%s%s", SYSTEM_DIR, "ekb", "device", ".sa0");
	sprintf(paths[2], "%s%s/%s%s", CORE_DIR, "ekb", "device", ".sal");
	result = get_master_data(paths[0], &st, &data, &size);
	if (result != TC_OK && result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
		write_log(TC_LOG_ERR, "%s(): Failed to get master data(%s). [%d]", __FUNCTION__, paths[0], result);
		goto end;
	}
	if (result == TC_OK) {
		result = verify_device_sal_data(data, size);
		if (result == TC_OK) {
			goto end;
		}
		write_log(TC_LOG_ERR, "%s(): Failed to verify device.sal(%s). [%d]", __FUNCTION__, paths[0], result);
		if (result != TC_ERR_SYSTEM_DATA) {
			goto end;
		}
	}

	if (data != NULL) {
		free(data);
		data = NULL;
	}
	result = get_master_data(paths[1], &st, &data, &size);
	if (result != TC_OK && result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
		/* NOTE: bug: here and below the path logged is the master's, not the previous master's */
		write_log(TC_LOG_ERR, "%s(): Failed to get master data(%s). [%d]", __FUNCTION__, paths[0], result);
		goto end;
	}
	if (result == TC_OK) {
		result = verify_device_sal_data(data, size);
		if (result == TC_OK) {
			result = make_master_and_backup(paths[0], paths[2], data, size);
			if (result != TC_OK) {
				/* NOTE: bug: the result is not passed for the [%d] */
				write_log(TC_LOG_ERR, "%s(): Failed to make master and backup(%s,%s). [%d]",
				    __FUNCTION__, paths[0], paths[2]);
			}
			goto end;
		}
		write_log(TC_LOG_ERR, "%s(): Failed to verify device.sal(%s). [%d]", __FUNCTION__, paths[0], result);
		if (result != TC_ERR_SYSTEM_DATA) {
			goto end;
		}
	}

	write_log(TC_LOG_NOTICE, "%s(): Resetting device.sal.", __FUNCTION__);
	result = remove_file(paths);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to remove file(%s,%s,%s). [%d]", __FUNCTION__, paths[0], paths[1],
		    paths[2], result);
		goto end;
	}
	get_initial_device_sal(&initial_data, &initial_size);
	result = make_master_and_backup(paths[0], paths[2], (u_char *)initial_data, initial_size);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to make master and backup(%s,%s). [%d]", __FUNCTION__, paths[0],
		    paths[2]);
	}

end:
	if (data != NULL) {
		free(data);
	}
	return result;
}

/* Checks one combination of copies of the EKB table and its MAC: both capabilities must name a present EKB. */
static tc_result_t check_ekb_combs_ekb_ver(char (*paths)[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE], int *combs, int nvers,
    u_char *vers, char (*sal_paths)[RESTORE_PATH_SIZE])
{
	tc_result_t result;
	struct stat st[2];
	u_char *data[2] = { NULL, NULL };
	int sizes[2];
	int caps[] = { 1, 3 };
	u_int version;
	int i;
	int j;

	for (i = 0; i < 2; i++) {
		result = get_master_data(paths[i][combs[i]], &st[i], &data[i], &sizes[i]);
		if (result != TC_OK) {
			if (result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
				write_log(TC_LOG_ERR, "%s(): Failed to get data(%s,%d,%d). [%d]", __FUNCTION__,
				    paths[i][combs[i]], i, combs[i], result);
				goto end;
			}
			result = TC_ERR_SYSTEM_DATA;
			goto end;
		}
	}
	if (sizes[1] != 8) {
		write_log(TC_LOG_ERR, "%s(): Invalid mac size(%d).", __FUNCTION__, sizes[1]);
		result = TC_ERR_SYSTEM_DATA;
		goto end;
	}
	for (i = 0; i < sizeof(caps) / sizeof(caps[0]); i++) {
		result = tc_error_map(lcm_get_newest_version(data[0], sizes[0], data[1], caps[i], caps[i], &version),
		    "lcm_get_newest_version()");
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s(): Failed to get newest ekb version(%d). [%d]", __FUNCTION__, i,
			    result);
			goto end;
		}
		for (j = 0; j < nvers; j++) {
			if (version
			    == (vers[j * 4] << 24 | vers[j * 4 + 1] << 16 | vers[j * 4 + 2] << 8 | vers[j * 4 + 3])) {
				break;
			}
		}
		if (j == nvers) {
			result = TC_ERR_SYSTEM_DATA;
			write_log(TC_LOG_ERR, "%s(): Not found the EKB version(%d).", __FUNCTION__, version);
			goto end;
		}
	}
	for (i = 0; i < 2; i++) {
		if (combs[i] == 0) {
			continue;
		}
		if (sizes[i] != 0) {
			write_log(TC_LOG_NOTICE, "%s(): make master and backup from prvmst(%s,%d).", __FUNCTION__,
			    paths[i][0], i);
			result = make_master_and_backup(paths[i][0], paths[i][2], data[i], sizes[i]);
			if (result != TC_OK) {
				write_log(TC_LOG_ERR, "%s(): Failed to make master and backup from prvmst(%s,%d). [%d]",
				    __FUNCTION__, paths[i][0], i, result);
				goto end;
			}
		} else {
			write_log(TC_LOG_NOTICE, "%s(): remove master and backup (%s,%s)", __FUNCTION__, paths[i][0],
			    paths[i][2]);
			if (unlink(paths[i][0]) < 0) {
				write_log(TC_LOG_ERR, "%s(): Failed to unlink(%s). [%d]", __FUNCTION__, paths[i][0],
				    errno);
				result = TC_ERR_FATAL;
				goto end;
			}
			if (unlink(paths[i][2]) < 0) {
				write_log(TC_LOG_ERR, "%s(): Failed to unlink(%s). [%d]", __FUNCTION__, paths[i][2],
				    errno);
				result = TC_ERR_FATAL;
				goto end;
			}
		}
	}

end:
	for (i = 0; i < 2; i++) {
		if (data[i] != NULL) {
			free(data[i]);
		}
	}
	return result;
}

static tc_result_t check_ekb_combs_nest(int level, int nlevels,
    tc_result_t (
        *check)(char (*)[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE], int *, int, u_char *, char (*)[RESTORE_PATH_SIZE]),
    char (*paths)[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE], int *combs, int nvers, u_char *vers,
    char (*sal_paths)[RESTORE_PATH_SIZE])
{
	tc_result_t result;

	if (level == nlevels) {
		return check(paths, combs, nvers, vers, sal_paths);
	}
	for (combs[level] = 0; combs[level] < 2; combs[level]++) {
		result = check_ekb_combs_nest(level + 1, nlevels, check, paths, combs, nvers, vers, sal_paths);
		if (result != TC_ERR_SYSTEM_DATA) {
			return result;
		}
	}
	return TC_ERR_SYSTEM_DATA;
}

/* Finds a combination of copies of the EKB table and its MAC that agrees with the EKBs present. */
static tc_result_t check_ekb_combs(int nvers, u_char *vers)
{
	char paths[3][RESTORE_PATH_COUNT][RESTORE_PATH_SIZE];
	int combs[2];

	sprintf(paths[0][0], "%s%s/%s%s", SYSTEM_DIR, "ekb", "ekb_table", ".dat");
	sprintf(paths[0][1], "%s%s/%s%s", SYSTEM_DIR, "ekb", "ekb_table", ".da0");
	sprintf(paths[0][2], "%s%s/%s%s", CORE_DIR, "ekb", "ekb_table", ".dat");
	sprintf(paths[1][0], "%s%s/%s%s", SYSTEM_DIR, "misc", "ffff", ".dat");
	sprintf(paths[1][1], "%s%s/%s%s", SYSTEM_DIR, "misc", "ffff", ".da0");
	sprintf(paths[1][2], "%s%s/%s%s", CORE_DIR, "misc", "ffff", ".dat");
	sprintf(paths[2][0], "%s%s/%s%s", SYSTEM_DIR, "ekb", "device", ".sal");
	sprintf(paths[2][1], "%s%s/%s%s", SYSTEM_DIR, "ekb", "device", ".sa0");
	sprintf(paths[2][2], "%s%s/%s%s", CORE_DIR, "ekb", "device", ".sal");
	return check_ekb_combs_nest(0, 2, check_ekb_combs_ekb_ver, paths, combs, nvers, vers, paths[2]);
}

/* Restores and checks the EKBs, the EKB table, its MAC and device.sal. */
static tc_result_t tc_restore_ekb_data(void)
{
	tc_result_t result;
	tc_result_t ret;
	int nvers = 0;
	char *vers = NULL;
	int i;

	result = get_ekb_vers(&nvers, &vers);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to get list of EKB version. [%d]", __FUNCTION__, result);
		goto end;
	}
	ret = TC_OK;
	for (i = 0; i < nvers; i++) {
		result = restore_pdekb(&vers[i * 4]);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s(): Failed to restore ekb(%02x%02x%02x%02x). [%d]", __FUNCTION__,
			    (u_char)vers[i * 4], (u_char)vers[i * 4 + 1], (u_char)vers[i * 4 + 2],
			    (u_char)vers[i * 4 + 3], result);
			if (result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
				if (result != TC_ERR_SYSTEM_DATA) {
					goto end;
				}
				ret = TC_ERR_SYSTEM_DATA;
			}
		}
	}
	result = restore_ekb_table();
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to restore ekb table. [%d]", __FUNCTION__, result);
		if (result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
			if (result != TC_ERR_SYSTEM_DATA) {
				goto end;
			}
			ret = TC_ERR_SYSTEM_DATA;
		}
	}
	result = restore_ekb_table_mac();
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to restore ekb table mac. [%d]", __FUNCTION__, result);
		if (result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
			if (result != TC_ERR_SYSTEM_DATA) {
				goto end;
			}
			ret = TC_ERR_SYSTEM_DATA;
		}
	}
	result = restore_device_sal();
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to restore device.sal. [%d]", __FUNCTION__, result);
		if (result != TC_ERR_SYSTEM_FILE_NOT_FOUND) {
			if (result != TC_ERR_SYSTEM_DATA) {
				goto end;
			}
			ret = TC_ERR_SYSTEM_DATA;
		}
	}
	if (ret != TC_OK) {
		result = ret;
		write_log(TC_LOG_ERR, "%s(): Failed to restore ekb(files). [%d]", __FUNCTION__, result);
		goto end;
	}

	nvers = 0;
	if (vers != NULL) {
		free(vers);
		vers = NULL;
	}
	result = get_ekb_vers(&nvers, &vers);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to get list of EKB version. [%d]", __FUNCTION__, result);
		goto end;
	}
	for (i = 0; i < nvers; i++) {
		result = verify_pdekb(&vers[i * 4]);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s(): Failed to verify ekb(%02x%02x%02x%02x). [%d]", __FUNCTION__,
			    (u_char)vers[i * 4], (u_char)vers[i * 4 + 1], (u_char)vers[i * 4 + 2],
			    (u_char)vers[i * 4 + 3], result);
			goto end;
		}
	}
	result = verify_device_sal_file();
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to verify device.sal. [%d]", __FUNCTION__, result);
		goto end;
	}

	nvers = 0;
	if (vers != NULL) {
		free(vers);
		vers = NULL;
	}
	result = get_ekb_vers(&nvers, &vers);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to get list of EKB version. [%d]", __FUNCTION__, result);
		goto end;
	}
	result = check_ekb_combs(nvers, (u_char *)vers);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to check combinations of EKB data. [%d]", __FUNCTION__, result);
	}

end:
	if (vers != NULL) {
		free(vers);
	}
	return result;
}

static tc_result_t remove_ekb_table(void)
{
	tc_result_t result;
	char paths[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE];

	sprintf(paths[0], "%s%s/%s%s", SYSTEM_DIR, "ekb", "ekb_table", ".dat");
	sprintf(paths[1], "%s%s/%s%s", SYSTEM_DIR, "ekb", "ekb_table", ".da0");
	sprintf(paths[2], "%s%s/%s%s", CORE_DIR, "ekb", "ekb_table", ".dat");
	result = remove_file(paths);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to remove file. [%d]", __FUNCTION__, result);
	}
	return result;
}

static tc_result_t remove_ekb_table_mac(void)
{
	tc_result_t result;
	char paths[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE];

	sprintf(paths[0], "%s%s/%s%s", SYSTEM_DIR, "misc", "ffff", ".dat");
	sprintf(paths[1], "%s%s/%s%s", SYSTEM_DIR, "misc", "ffff", ".da0");
	sprintf(paths[2], "%s%s/%s%s", CORE_DIR, "misc", "ffff", ".dat");
	result = remove_file(paths);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to remove file. [%d]", __FUNCTION__, result);
	}
	return result;
}

static tc_result_t remove_device_sal(void)
{
	tc_result_t result;
	char paths[RESTORE_PATH_COUNT][RESTORE_PATH_SIZE];

	sprintf(paths[0], "%s%s/%s%s", SYSTEM_DIR, "ekb", "device", ".sal");
	sprintf(paths[1], "%s%s/%s%s", SYSTEM_DIR, "ekb", "device", ".sa0");
	sprintf(paths[2], "%s%s/%s%s", CORE_DIR, "ekb", "device", ".sal");
	result = remove_file(paths);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to remove file. [%d]", __FUNCTION__, result);
	}
	return result;
}

static tc_result_t tc_remove_ekb(void)
{
	tc_result_t result;
	int nvers = 0;
	char *vers = NULL;
	int i;

	result = get_ekb_vers(&nvers, &vers);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to get list of EKB version. [%d]", __FUNCTION__, result);
		goto end;
	}
	for (i = 0; i < nvers; i++) {
		result = remove_pdekb(&vers[i * 4]);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s(): Failed to remove ekb(%02x%02x%02x%02x). [%d]", __FUNCTION__,
			    (u_char)vers[i * 4], (u_char)vers[i * 4 + 1], (u_char)vers[i * 4 + 2],
			    (u_char)vers[i * 4 + 3], result);
			goto end;
		}
	}
	result = remove_ekb_table();
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to remove ekb table. [%d]", __FUNCTION__, result);
		goto end;
	}
	result = remove_ekb_table_mac();
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to remove ekb table mac. [%d]", __FUNCTION__, result);
		goto end;
	}
	result = remove_device_sal();
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to remove device.sal. [%d]", __FUNCTION__, result);
	}

end:
	if (vers != NULL) {
		free(vers);
	}
	return result;
}

/* Restores the EKB data; when it is broken, removes it and sets it up again. */
static tc_result_t tc_restore_ekb_main(void)
{
	tc_result_t result;

	result = tc_restore_ekb_data();
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to restore ekb. [%d]", __FUNCTION__, result);
		if (result != TC_ERR_SYSTEM_DATA) {
			return result;
		}
		write_log(TC_LOG_NOTICE, "%s(): Resetting ekb.", __FUNCTION__);
		result = tc_remove_ekb();
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s(): Failed to remove ekb. [%d]", __FUNCTION__, result);
			return result;
		}
		result = tc_setup_ekb_main();
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s(): Failed to setup ekb. [%d]", __FUNCTION__, result);
		}
	}
	return result;
}

/*
 * Restores the system data and the EKB data; TC_ERR_SYSTEM_FILE_TAMPERED is reported as TC_ERR_SYSTEM_DATA. The
 * result is the EKB one when the system data are fine, or broken while the EKB data failed too.
 */
tc_result_t tc_restore(void)
{
	tc_result_t result;
	tc_result_t ekb_result;
	tc_result_t fin_result;

	result = tc_init();
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to initialize T-Core. [%d]", __FUNCTION__, result);
		return result;
	}
	result = tc_icv_mkdir();
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to make directories. [%d]", __FUNCTION__, result);
		goto fin;
	}
	result = tc_restore_system_data();
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to restore system data. [%d]", __FUNCTION__, result);
		if (result == TC_ERR_SYSTEM_FILE_TAMPERED) {
			result = TC_ERR_SYSTEM_DATA;
		}
	}
	ekb_result = tc_restore_ekb_main();
	if (ekb_result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to restore ekb. [%d]", __FUNCTION__, ekb_result);
		if (ekb_result == TC_ERR_SYSTEM_FILE_TAMPERED) {
			ekb_result = TC_ERR_SYSTEM_DATA;
		}
	}
	if (result == TC_OK) {
		result = ekb_result;
	} else if (ekb_result != TC_OK && result == TC_ERR_SYSTEM_DATA) {
		result = ekb_result;
	}

fin:
	fin_result = tc_fin();
	if (fin_result != TC_OK) {
		write_log(TC_LOG_WARNING, "%s(): Failed to finish T-Core. [%d]", __FUNCTION__, fin_result);
	}
	return result;
}

tc_result_t tc_restore_service_data(void)
{
	tc_result_t result;
	tc_result_t fin_result;

	result = tc_init();
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to initialize T-Core. [%d]", __FUNCTION__, result);
		return result;
	}
	result = tc_icv_mkdir();
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to make directories. [%d]", __FUNCTION__, result);
		goto fin;
	}
	result = tc_restore_system_data();
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to restore system data. [%d]", __FUNCTION__, result);
		if (result == TC_ERR_SYSTEM_FILE_TAMPERED) {
			result = TC_ERR_SYSTEM_DATA;
		}
	}

fin:
	fin_result = tc_fin();
	if (fin_result != TC_OK) {
		write_log(TC_LOG_WARNING, "%s(): Failed to finish T-Core. [%d]", __FUNCTION__, fin_result);
	}
	return result;
}

tc_result_t tc_restore_ekb(void)
{
	tc_result_t result;
	tc_result_t fin_result;

	result = tc_init();
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to initialize T-Core. [%d]", __FUNCTION__, result);
		return result;
	}
	result = tc_icv_mkdir();
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to make directories. [%d]", __FUNCTION__, result);
		goto fin;
	}
	result = tc_restore_ekb_main();
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s(): Failed to restore ekb. [%d]", __FUNCTION__, result);
		if (result == TC_ERR_SYSTEM_FILE_TAMPERED) {
			result = TC_ERR_SYSTEM_DATA;
		}
	}

fin:
	fin_result = tc_fin();
	if (fin_result != TC_OK) {
		write_log(TC_LOG_WARNING, "%s(): Failed to finish T-Core. [%d]", __FUNCTION__, fin_result);
	}
	return result;
}
