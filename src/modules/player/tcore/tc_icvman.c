/*
 * The ICV manager: the security files of the core (the DRM file table of a service, the check-out list, the EKB
 * files), each kept with its integrity check value in three copies, read and written under a lock file.
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "tsalwrap.h"
#include "tc_types.h"
#include "tc_log.h"
#include "tc_icvman.h"
#include "tc_drmicv.h"

/*
 * The files of a security file: the master and its previous version in the system directory, the backup (which
 * holds the inode of the master and its own change time) and the lock file in the core directory.
 */
#define ICV_FILE_MASTER 'M'
#define ICV_FILE_PREVIOUS 'P'
#define ICV_FILE_BACKUP 'B'
#define ICV_FILE_LOCK 'L'

/* The kinds of security files: the files of the DRM file table, and the others. */
#define ICV_KIND_DRM 1
#define ICV_KIND_OTHER 2

/* The types of the other security files. */
#define ICV_TYPE_COLIST 1
#define ICV_TYPE_EKB 17
#define ICV_TYPE_EKB_CAPTBL 18
#define ICV_TYPE_EKB_CAPTBL_MAC 19
#define ICV_TYPE_EKB_DEVSAL 20

/* What the ICV of a file adds to the data it covers. */
#define ICV_OVERHEAD 20

/* What the backup holds: the inode of the master and the change time of the backup, and their ICV. */
#define ICV_BACKUP_DATA_SIZE (sizeof(u_int) + sizeof(time_t))
#define ICV_BACKUP_HEADER_SIZE (ICV_BACKUP_DATA_SIZE + ICV_OVERHEAD)

/* The change time of a backup may be up to this many seconds after the one it holds. */
#define ICV_CTIME_TOLERANCE 3

#define ICVMAN_LOG_LINENO "%s tc_icvman_result_t = [%d] lineno = [%d]"
#define ICVMAN_LOG_LINENO_PATH "%s tc_icvman_result_t = [%d] lineno = [%d] path = [%s]"
#define ICVMAN_LOG_PATH "%s tc_icvman_result_t = [%d] line = [%d] path = [%s]"

/* An open security file: its lock file, held for as long as the handle is open, and what the file is. */
struct tc_icv_handle {
	/* 0x00 */ int lock_fd;
	/* 0x04 */ u_char id[4];   /* the service */
	/* 0x08 */ int kind;       /* ICV_KIND_* */
	/* 0x0C */ int type;       /* a DRM_FTABLE_* bit, or ICV_TYPE_* */
	/* 0x10 */ u_int version;  /* the version of an EKB */
} /* size = 0x14 */;

/* The security files of a DRM file table. */
struct tc_drm_table_handle {
	/* 0x00 */ tc_icv_handle_t ustat;
	/* 0x04 */ tc_icv_handle_t smd;
	/* 0x08 */ tc_icv_handle_t icv;
	/* 0x0C */ tc_icv_handle_t dnk;
	/* 0x10 */ tc_icv_handle_t cert_ecdsa;
	/* 0x14 */ tc_icv_handle_t cert_sp_ecdsa;
	/* 0x18 */ tc_icv_handle_t ekb;
	/* 0x1C */ int readonly;  /* the files are closed once loaded and not saved back */
	/* 0x20 */ int for_reg;   /* the table registers a service: the security files of the service are saved too */
	/* 0x24 */ int allocated; /* the DRM_FTABLE_* bits of the buffers of the table allocated here */
} /* size = 0x28 */;

static tc_icvman_result_t init_drm_table_common(drm_file_table_t *ftable, tc_drm_table_handle_t *handle, int readonly,
    int for_reg);
static tc_icvman_result_t save_icv_common(tc_icv_handle_t handle, u_char *data, int size, int for_reg);
static tc_icvman_result_t open_icv_common(char *id, int kind, int type, u_int version, tc_icv_handle_t *handle_p,
    int readonly);
static int get_icv_file_path(tc_icv_handle_t handle, int file, char *path);
static int get_icv_file_name(tc_icv_handle_t handle, char *path);
static char *get_icv_file_ext(tc_icv_handle_t handle, int file);
static char *get_icv_root_path(int file);
static char *get_icv_type_path(tc_icv_handle_t handle);
static tc_icvman_result_t open_lock_icv(char *path, int *fd, int readonly);
static tc_icvman_result_t get_inode_and_ctime(int fd, u_int *ino, time_t *ctime);
static tc_icvman_result_t get_inode(int fd, u_int *ino);
static tc_icvman_result_t get_ctime(int fd, time_t *ctime);
static tc_icvman_result_t make_all_dir(char *root);
static tc_icvman_result_t mkdir_p(char *path);
static tc_icvman_result_t check_icv_hardlink(char *path);
static void set_master_version(int *version);
static void set_backup_version(int *version);
static void set_inode_and_ctime_to_buf(u_int ino, time_t ctime, u_char *buf, int size);

/* Loads the DRM file table of a service being registered: its security files are saved back too. */
tc_icvman_result_t init_drm_table_for_reg(drm_file_table_t *ftable, tc_drm_table_handle_t *handle)
{
	return init_drm_table_common(ftable, handle, 0, 1);
}

tc_icvman_result_t init_drm_table(drm_file_table_t *ftable, tc_drm_table_handle_t *handle, int readonly)
{
	return init_drm_table_common(ftable, handle, readonly, 0);
}

/*
 * Saves the files of the table that are still open (the security files of the service only when it is being
 * registered), closes them and frees the buffers and the table.
 */
tc_icvman_result_t fin_drm_table(tc_drm_table_handle_t handle, drm_file_table_t *ftable)
{
	tc_icvman_result_t result;
	int line;

	if (handle->ustat != NULL) {
		if (!handle->readonly) {
			if (ftable->flag & DRM_FTABLE_USTAT) {
				result = save_icv_common(handle->ustat, ftable->ustat_p, ftable->ustat_size,
				    handle->for_reg);
				if (result != TC_ICVMAN_OK) {
					line = __LINE__;
					write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = %s",
					    __FUNCTION__, result, line, "USTAT");
					return result;
				}
			}
			close_icv(handle->ustat);
		}
		handle->ustat = NULL;
	}
	if (handle->allocated & DRM_FTABLE_USTAT) {
		free(ftable->ustat_p);
		ftable->ustat_p = NULL;
	}

	if (handle->smd != NULL) {
		if (!handle->readonly) {
			if (ftable->flag & DRM_FTABLE_SMD) {
				result = save_icv_common(handle->smd, ftable->smd_p, ftable->smd_size, handle->for_reg);
				if (result != TC_ICVMAN_OK) {
					line = __LINE__;
					write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = %s",
					    __FUNCTION__, result, line, "SMD");
					return result;
				}
			}
			close_icv(handle->smd);
		}
		handle->smd = NULL;
	}
	if (handle->allocated & DRM_FTABLE_SMD) {
		free(ftable->smd_p);
		ftable->smd_p = NULL;
	}

	if (handle->icv != NULL) {
		if (!handle->readonly) {
			if (ftable->flag & DRM_FTABLE_ICV) {
				result = save_icv_common(handle->icv, ftable->icv_p, ftable->icv_size, handle->for_reg);
				if (result != TC_ICVMAN_OK) {
					line = __LINE__;
					write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = %s",
					    __FUNCTION__, result, line, "ICV");
					return result;
				}
			}
			close_icv(handle->icv);
		}
		handle->icv = NULL;
	}
	if (handle->allocated & DRM_FTABLE_ICV) {
		free(ftable->icv_p);
		ftable->icv_p = NULL;
	}

	if (handle->dnk != NULL) {
		if (!handle->readonly) {
			if ((ftable->flag & DRM_FTABLE_DNK) && handle->for_reg) {
				result = save_icv_common(handle->dnk, ftable->dnk_p, ftable->dnk_size, handle->for_reg);
				if (result != TC_ICVMAN_OK) {
					line = __LINE__;
					write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = %s",
					    __FUNCTION__, result, line, "DNK");
					return result;
				}
			}
			close_icv(handle->dnk);
		}
		handle->dnk = NULL;
	}
	if (handle->allocated & DRM_FTABLE_DNK) {
		free(ftable->dnk_p);
		ftable->dnk_p = NULL;
	}

	if (handle->cert_ecdsa != NULL) {
		if (!handle->readonly) {
			if ((ftable->flag & DRM_FTABLE_CERT_ECDSA) && handle->for_reg) {
				result = save_icv_common(handle->cert_ecdsa, ftable->cert_ecdsa_p,
				    ftable->cert_ecdsa_size, handle->for_reg);
				if (result != TC_ICVMAN_OK) {
					line = __LINE__;
					write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = %s",
					    __FUNCTION__, result, line, "CERT ECDSA");
					return result;
				}
			}
			close_icv(handle->cert_ecdsa);
		}
		handle->cert_ecdsa = NULL;
	}
	if (handle->allocated & DRM_FTABLE_CERT_ECDSA) {
		free(ftable->cert_ecdsa_p);
		ftable->cert_ecdsa_p = NULL;
	}

	if (handle->cert_sp_ecdsa != NULL) {
		if (!handle->readonly) {
			if ((ftable->flag & DRM_FTABLE_CERT_SP_ECDSA) && handle->for_reg) {
				result = save_icv_common(handle->cert_sp_ecdsa, ftable->cert_sp_ecdsa_p,
				    ftable->cert_sp_ecdsa_size, handle->for_reg);
				if (result != TC_ICVMAN_OK) {
					line = __LINE__;
					write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = %s",
					    __FUNCTION__, result, line, "CERT SP ECDSA");
					return result;
				}
			}
			close_icv(handle->cert_sp_ecdsa);
		}
		handle->cert_sp_ecdsa = NULL;
	}
	if (handle->allocated & DRM_FTABLE_CERT_SP_ECDSA) {
		free(ftable->cert_sp_ecdsa_p);
		ftable->cert_sp_ecdsa_p = NULL;
	}

	/* The EKB is never saved here. */
	if (handle->ekb != NULL) {
		if (!handle->readonly) {
			close_icv(handle->ekb);
		}
		handle->ekb = NULL;
	}
	if (handle->allocated & DRM_FTABLE_EKB) {
		free(ftable->ekb_p);
		ftable->ekb_p = NULL;
	}

	if (handle != NULL) {
		free(handle);
	}
	return TC_ICVMAN_OK;
}

/* Opens the security file of the DRM file table of the type type (a DRM_FTABLE_* bit) of the service sp_id. */
tc_icvman_result_t open_icv(char *sp_id, int type, tc_icv_handle_t *handle_p)
{
	return open_icv_common(sp_id, ICV_KIND_DRM, type, -1, handle_p, 0);
}

/* Sets *size_p to the size of the data of the file, 0 when the file does not exist. */
tc_icvman_result_t get_icv_size(tc_icv_handle_t handle, int *size_p)
{
	char path[1024];
	int fd;
	tc_icvman_result_t result;
	int line;

	get_icv_file_path(handle, ICV_FILE_MASTER, path);
	get_icv_file_name(handle, path);
	strcat(path, get_icv_file_ext(handle, ICV_FILE_MASTER));
	if (access(path, F_OK) < 0) {
		*size_p = 0;
	} else {
		result = open_lock_icv(path, &fd, 1);
		line = __LINE__;
		if (result != TC_ICVMAN_OK) {
			write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO_PATH, __FUNCTION__, result, line, path);
			return result;
		}
		*size_p = lseek(fd, 0, SEEK_END);
		line = __LINE__;
		if (*size_p < 0) {
			write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO_PATH, __FUNCTION__, result, line, path);
			close(fd);
			return TC_ICVMAN_ERR_FILE_IO;
		}
		close(fd);
	}
	/* The master starts with its version and ends with the ICV of its data. */
	if (*size_p > 0) {
		*size_p -= sizeof(int) + ICV_OVERHEAD;
	}
	if (*size_p < 0) {
		*size_p = 0;
	}
	return TC_ICVMAN_OK;
}

/*
 * Loads the data of the file into data and sets *size_p to its size. The backup must verify and hold the inode of
 * the master and a change time close to its own, and the master must verify; a file that does not exist loads as
 * empty, unless its backup holds more than a header.
 */
tc_icvman_result_t load_icv(tc_icv_handle_t handle, u_char *data, int *size_p)
{
	char master_path[1024];
	char backup_path[1024];
	int file_size;
	int fd;
	int version;
	u_int ino;
	time_t ctime;
	int out_size;
	u_int backup_ino;
	time_t backup_ctime;
	int master_fd;
	int master_version;
	int icv_size;
	u_char *icv;
	u_char *plain;
	tc_icvman_result_t result;
	int backup_size;
	int read_size;
	int line;

	if ((result = get_icv_size(handle, &file_size)) != TC_ICVMAN_OK) {
		line = __LINE__;
		write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO, __FUNCTION__, result, line);
		return result;
	}
	*size_p = file_size;
	if (file_size > 0) {
		get_icv_file_path(handle, ICV_FILE_BACKUP, backup_path);
		get_icv_file_name(handle, backup_path);
		strcat(backup_path, get_icv_file_ext(handle, ICV_FILE_BACKUP));
		if ((result = open_lock_icv(backup_path, &fd, 1)) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO_PATH, __FUNCTION__, result, line, backup_path);
			return result;
		}
		if (read(fd, &version, sizeof(version)) != sizeof(version)) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO_PATH, __FUNCTION__, TC_ICVMAN_ERR_FILE_IO, line,
			    backup_path);
			close(fd);
			return TC_ICVMAN_ERR_FILE_IO;
		}
		if (version != 0) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO, __FUNCTION__, TC_ICVMAN_ERR_ICV, line);
			close(fd);
			return TC_ICVMAN_ERR_ICV;
		}
		if ((icv = calloc(ICV_BACKUP_HEADER_SIZE, 1)) == NULL) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO, __FUNCTION__, TC_ICVMAN_ERR_OUT_OF_MEM, line);
			close(fd);
			return TC_ICVMAN_ERR_OUT_OF_MEM;
		}
		read_size = read(fd, icv, ICV_BACKUP_HEADER_SIZE);
		line = __LINE__;
		if (read_size < 0) {
			write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO_PATH, __FUNCTION__, TC_ICVMAN_ERR_FILE_IO, line,
			    backup_path);
			free(icv);
			close(fd);
			return TC_ICVMAN_ERR_FILE_IO;
		}
		out_size = ICV_BACKUP_DATA_SIZE;
		if ((plain = calloc(ICV_BACKUP_DATA_SIZE, 1)) == NULL) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO, __FUNCTION__, TC_ICVMAN_ERR_OUT_OF_MEM, line);
			free(icv);
			close(fd);
			return TC_ICVMAN_ERR_OUT_OF_MEM;
		}
		if ((result = get_inode_and_ctime(fd, &ino, &ctime)) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO, __FUNCTION__, result, line);
			free(icv);
			free(plain);
			close(fd);
			return result;
		}
		if (tc_drm_icv_verify(icv, ICV_BACKUP_HEADER_SIZE, ino, plain, &out_size) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO, __FUNCTION__, TC_ICVMAN_ERR_ICV, line);
			free(icv);
			free(plain);
			close(fd);
			return TC_ICVMAN_ERR_ICV;
		}
		memcpy(&backup_ino, plain, sizeof(backup_ino));
		memcpy(&backup_ctime, plain + sizeof(backup_ino), sizeof(backup_ctime));
		free(icv);
		free(plain);
		close(fd);

		if (ctime < backup_ctime || ctime > backup_ctime + ICV_CTIME_TOLERANCE) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO, __FUNCTION__, TC_ICVMAN_ERR_ICV, line);
			return TC_ICVMAN_ERR_ICV;
		}

		get_icv_file_path(handle, ICV_FILE_MASTER, master_path);
		get_icv_file_name(handle, master_path);
		strcat(master_path, get_icv_file_ext(handle, ICV_FILE_MASTER));
		if ((result = open_lock_icv(master_path, &master_fd, 1)) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO_PATH, __FUNCTION__, result, line, master_path);
			return result;
		}
		if (read(master_fd, &master_version, sizeof(master_version)) != sizeof(master_version)) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO_PATH, __FUNCTION__, TC_ICVMAN_ERR_FILE_IO, line,
			    master_path);
			close(master_fd);
			return TC_ICVMAN_ERR_FILE_IO;
		}
		if (master_version != 0) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO, __FUNCTION__, TC_ICVMAN_ERR_ICV, line);
			close(master_fd);
			return TC_ICVMAN_ERR_ICV;
		}
		icv_size = file_size + ICV_OVERHEAD;
		if ((icv = calloc(icv_size, 1)) == NULL) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO, __FUNCTION__, TC_ICVMAN_ERR_OUT_OF_MEM, line);
			close(master_fd);
			return TC_ICVMAN_ERR_OUT_OF_MEM;
		}
		read_size = read(master_fd, icv, icv_size);
		line = __LINE__;
		if (read_size < 0) {
			write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO_PATH, __FUNCTION__, TC_ICVMAN_ERR_FILE_IO, line,
			    master_path);
			free(icv);
			close(master_fd);
			return TC_ICVMAN_ERR_FILE_IO;
		}
		out_size = icv_size - ICV_OVERHEAD;
		if ((plain = calloc(out_size, 1)) == NULL) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO, __FUNCTION__, TC_ICVMAN_ERR_OUT_OF_MEM, line);
			free(icv);
			close(master_fd);
			return TC_ICVMAN_ERR_OUT_OF_MEM;
		}
		if ((result = get_inode(master_fd, &ino)) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO, __FUNCTION__, result, line);
			free(icv);
			free(plain);
			close(master_fd);
			return result;
		}
		if (tc_drm_icv_verify(icv, icv_size, ino, plain, &out_size) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO, __FUNCTION__, TC_ICVMAN_ERR_ICV, line);
			free(icv);
			free(plain);
			close(master_fd);
			return TC_ICVMAN_ERR_ICV;
		}
		/* A master copied from elsewhere has another inode than the one its backup holds. */
		line = __LINE__;
		if (ino != backup_ino) {
			write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO, __FUNCTION__, TC_ICVMAN_ERR_ICV, line);
			free(icv);
			free(plain);
			close(master_fd);
			return TC_ICVMAN_ERR_ICV;
		}
		memcpy(data, plain, out_size);
		free(icv);
		free(plain);
		close(master_fd);
		return TC_ICVMAN_OK;
	} else {
		get_icv_file_path(handle, ICV_FILE_BACKUP, backup_path);
		get_icv_file_name(handle, backup_path);
		strcat(backup_path, get_icv_file_ext(handle, ICV_FILE_BACKUP));
		if (access(backup_path, F_OK) >= 0) {
			if ((result = open_lock_icv(backup_path, &fd, 1)) != TC_ICVMAN_OK) {
				line = __LINE__;
				write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO_PATH, __FUNCTION__, result, line, backup_path);
				return result;
			}
			backup_size = lseek(fd, 0, SEEK_END);
			line = __LINE__;
			if (backup_size < 0) {
				write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO_PATH, __FUNCTION__, TC_ICVMAN_ERR_FILE_IO, line,
				    backup_path);
				close(fd);
				return TC_ICVMAN_ERR_FILE_IO;
			}
			close(fd);
			/* Without a master the backup holds at most its version and its header: no ICV data. */
			backup_size -= sizeof(int) + ICV_BACKUP_HEADER_SIZE;
			if (backup_size >= 0) {
				icv_size = backup_size;
			} else {
				icv_size = 0;
			}
			if (icv_size > 0) {
				line = __LINE__;
				write_log(TC_LOG_ERR, ICVMAN_LOG_LINENO, __FUNCTION__, TC_ICVMAN_ERR_ICV, line);
				return TC_ICVMAN_ERR_ICV;
			}
		}
	}
	return TC_ICVMAN_OK;
}

/* Saves size bytes of data to the file. */
tc_icvman_result_t save_icv(tc_icv_handle_t handle, u_char *data, int size)
{
	return save_icv_common(handle, data, size, 0);
}

/* Closes the file, which releases its lock. */
tc_icvman_result_t close_icv(tc_icv_handle_t handle)
{
	close(handle->lock_fd);
	free(handle);
	return TC_ICVMAN_OK;
}

/* Opens the check-out list of the service sp_id. */
tc_icvman_result_t open_colist(u_char *sp_id, tc_icv_handle_t *handle_p)
{
	return open_icv_common(sp_id, ICV_KIND_OTHER, ICV_TYPE_COLIST, -1, handle_p, 0);
}

tc_icvman_result_t get_colist_size(tc_icv_handle_t handle, int *size_p)
{
	return get_icv_size(handle, size_p);
}

tc_icvman_result_t load_colist(tc_icv_handle_t handle, u_char *data, int *size_p)
{
	return load_icv(handle, data, size_p);
}

tc_icvman_result_t save_colist(tc_icv_handle_t handle, u_char *data, int size)
{
	return save_icv_common(handle, data, size, 0);
}

tc_icvman_result_t close_colist(tc_icv_handle_t handle)
{
	return close_icv(handle);
}

/* Opens the EKB of the version ekb_version. */
tc_icvman_result_t open_ekb(u_int ekb_version, tc_icv_handle_t *handle)
{
	return open_icv_common("", ICV_KIND_OTHER, ICV_TYPE_EKB, ekb_version, handle, 0);
}

tc_icvman_result_t open_ekb_captbl(tc_icv_handle_t *handle)
{
	return open_icv_common("", ICV_KIND_OTHER, ICV_TYPE_EKB_CAPTBL, -1, handle, 0);
}

tc_icvman_result_t open_ekb_captbl_mac(tc_icv_handle_t *handle)
{
	return open_icv_common("", ICV_KIND_OTHER, ICV_TYPE_EKB_CAPTBL_MAC, -1, handle, 0);
}

tc_icvman_result_t open_ekb_devsal(tc_icv_handle_t *handle)
{
	return open_icv_common("", ICV_KIND_OTHER, ICV_TYPE_EKB_DEVSAL, -1, handle, 0);
}

tc_icvman_result_t get_ekb_size(tc_icv_handle_t handle, size_t *size)
{
	return get_icv_size(handle, size);
}

tc_icvman_result_t load_ekb(tc_icv_handle_t handle, char *data, size_t *size)
{
	return load_icv(handle, data, size);
}

tc_icvman_result_t save_ekb(tc_icv_handle_t handle, char *data, size_t size)
{
	return save_icv_common(handle, data, size, 0);
}

tc_icvman_result_t close_ekb(tc_icv_handle_t handle)
{
	return close_icv(handle);
}

/* Makes the directories of the security files in the system and the core directory. */
tc_icvman_result_t tc_icv_mkdir(void)
{
	tc_icvman_result_t result;

	if ((result = make_all_dir(ICV_SYSTEM_DIR)) != TC_ICVMAN_OK) {
		write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	if ((result = make_all_dir(ICV_CORE_DIR)) != TC_ICVMAN_OK) {
		write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
		return result;
	}
	return TC_ICVMAN_OK;
}

/* Makes the directory path and the directories above it that do not exist. */
static tc_icvman_result_t mkdir_p(char *path)
{
	char parent[1024];
	char *p;
	tc_icvman_result_t result;
	int line;

	if (access(path, F_OK) != 0) {
		strcpy(parent, path);
		if ((p = strrchr(parent, '/')) == NULL) {
			if (mkdir(path, 0755) < 0) {
				line = __LINE__;
				write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, TC_ICVMAN_ERR_FILE_IO,
				    line);
				return TC_ICVMAN_ERR_FILE_IO;
			}
		} else {
			*p = '\0';
			if ((result = mkdir_p(parent)) != TC_ICVMAN_OK) {
				line = __LINE__;
				write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
				return result;
			}
			if (mkdir(path, 0755) < 0) {
				line = __LINE__;
				write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, TC_ICVMAN_ERR_FILE_IO,
				    line);
				return TC_ICVMAN_ERR_FILE_IO;
			}
		}
	}
	return TC_ICVMAN_OK;
}

/* Makes the directory of each kind of security file under root. */
static tc_icvman_result_t make_all_dir(char *root)
{
	char path[1024];
	char *dirs[] = { "status", "colist", "cert", "dnk", "ekb", "misc" };
	char *p;
	int i;
	tc_icvman_result_t result;

	strcpy(path, root);
	p = path + strlen(root);
	for (i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++) {
		strcpy(p, dirs[i]);
		if ((result = mkdir_p(path)) != TC_ICVMAN_OK) {
			write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, result, __LINE__);
			return result;
		}
	}
	return TC_ICVMAN_OK;
}

/*
 * Allocates the table *handle and loads into ftable the files its flag asks for; unless readonly, the files stay
 * open and their buffers get room for the data to grow. On a failure everything is released.
 */
static tc_icvman_result_t init_drm_table_common(drm_file_table_t *ftable, tc_drm_table_handle_t *handle, int readonly,
    int for_reg)
{
	tc_icvman_result_t result;
	int line;

	if ((*handle = malloc(sizeof(struct tc_drm_table_handle))) == NULL) {
		line = __LINE__;
		write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, TC_ICVMAN_ERR_OUT_OF_MEM, line);
		return TC_ICVMAN_ERR_OUT_OF_MEM;
	}
	(*handle)->ustat = NULL;
	(*handle)->smd = NULL;
	(*handle)->icv = NULL;
	(*handle)->dnk = NULL;
	(*handle)->cert_ecdsa = NULL;
	(*handle)->cert_sp_ecdsa = NULL;
	(*handle)->ekb = NULL;
	(*handle)->readonly = readonly;
	(*handle)->for_reg = for_reg;
	(*handle)->allocated = 0;

	if (ftable->flag & DRM_FTABLE_USTAT) {
		ftable->ustat_p = NULL;
	}
	if (ftable->flag & DRM_FTABLE_SMD) {
		ftable->smd_p = NULL;
	}
	if (ftable->flag & DRM_FTABLE_ICV) {
		ftable->icv_p = NULL;
	}
	if (ftable->flag & DRM_FTABLE_DNK) {
		ftable->dnk_p = NULL;
	}
	if (ftable->flag & DRM_FTABLE_CERT_ECDSA) {
		ftable->cert_ecdsa_p = NULL;
	}
	if (ftable->flag & DRM_FTABLE_CERT_SP_ECDSA) {
		ftable->cert_sp_ecdsa_p = NULL;
	}
	if (ftable->flag & DRM_FTABLE_EKB) {
		ftable->ekb_p = NULL;
	}

	if (ftable->flag & DRM_FTABLE_USTAT) {
		if ((result = open_icv_common(ftable->sp_id, ICV_KIND_DRM, DRM_FTABLE_USTAT, -1, &(*handle)->ustat,
		         (*handle)->readonly))
		    != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "USTAT");
			goto error;
		}
		if ((result = get_icv_size((*handle)->ustat, &ftable->ustat_size)) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "USTAT");
			goto error;
		}
		if (ftable->ustat_size == 0) {
			ftable->ustat_size = 1024;
		} else if (!(*handle)->readonly) {
			ftable->ustat_size += 1024;
		}
		if ((ftable->ustat_p = malloc(ftable->ustat_size)) == NULL) {
			line = __LINE__;
			result = TC_ICVMAN_ERR_OUT_OF_MEM;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "USTAT");
			goto error;
		}
		(*handle)->allocated |= DRM_FTABLE_USTAT;
		if ((result = load_icv((*handle)->ustat, ftable->ustat_p, &ftable->ustat_size)) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "USTAT");
			goto error;
		}
		if ((*handle)->readonly) {
			close_icv((*handle)->ustat);
			(*handle)->ustat = NULL;
		}
	}

	if (ftable->flag & DRM_FTABLE_SMD) {
		if ((result = open_icv_common(ftable->sp_id, ICV_KIND_DRM, DRM_FTABLE_SMD, -1, &(*handle)->smd,
		         (*handle)->readonly))
		    != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "SMD");
			goto error;
		}
		if ((result = get_icv_size((*handle)->smd, &ftable->smd_size)) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "SMD");
			goto error;
		}
		if (ftable->smd_size == 0) {
			ftable->smd_size = 256;
		} else if (!(*handle)->readonly) {
			ftable->smd_size += 256;
		}
		if ((ftable->smd_p = malloc(ftable->smd_size)) == NULL) {
			line = __LINE__;
			result = TC_ICVMAN_ERR_OUT_OF_MEM;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "SMD");
			goto error;
		}
		(*handle)->allocated |= DRM_FTABLE_SMD;
		if ((result = load_icv((*handle)->smd, ftable->smd_p, &ftable->smd_size)) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "SMD");
			goto error;
		}
		if ((*handle)->readonly) {
			close_icv((*handle)->smd);
			(*handle)->smd = NULL;
		}
	}

	if (ftable->flag & DRM_FTABLE_ICV) {
		if ((result = open_icv_common(ftable->sp_id, ICV_KIND_DRM, DRM_FTABLE_ICV, -1, &(*handle)->icv,
		         (*handle)->readonly))
		    != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "ICV");
			goto error;
		}
		ftable->icv_size = 256;
		if ((ftable->icv_p = malloc(ftable->icv_size)) == NULL) {
			line = __LINE__;
			result = TC_ICVMAN_ERR_OUT_OF_MEM;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "ICV");
			goto error;
		}
		(*handle)->allocated |= DRM_FTABLE_ICV;
		if ((result = load_icv((*handle)->icv, ftable->icv_p, &ftable->icv_size)) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "ICV");
			goto error;
		}
		if ((*handle)->readonly) {
			close_icv((*handle)->icv);
			(*handle)->icv = NULL;
		}
	}

	if (ftable->flag & DRM_FTABLE_DNK) {
		if ((result = open_icv_common(ftable->sp_id, ICV_KIND_DRM, DRM_FTABLE_DNK, -1, &(*handle)->dnk,
		         (*handle)->readonly))
		    != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "DNK");
			goto error;
		}
		ftable->dnk_size = 16384;
		if ((ftable->dnk_p = malloc(ftable->dnk_size)) == NULL) {
			line = __LINE__;
			result = TC_ICVMAN_ERR_OUT_OF_MEM;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "DNK");
			goto error;
		}
		(*handle)->allocated |= DRM_FTABLE_DNK;
		if ((result = load_icv((*handle)->dnk, ftable->dnk_p, &ftable->dnk_size)) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "DNK");
			goto error;
		}
		if ((*handle)->readonly) {
			close_icv((*handle)->dnk);
			(*handle)->dnk = NULL;
		}
	}

	if (ftable->flag & DRM_FTABLE_CERT_ECDSA) {
		if ((result = open_icv_common(ftable->sp_id, ICV_KIND_DRM, DRM_FTABLE_CERT_ECDSA, -1,
		         &(*handle)->cert_ecdsa, (*handle)->readonly))
		    != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "CERT ECDSA");
			goto error;
		}
		ftable->cert_ecdsa_size = 512;
		if ((ftable->cert_ecdsa_p = malloc(ftable->cert_ecdsa_size)) == NULL) {
			line = __LINE__;
			result = TC_ICVMAN_ERR_OUT_OF_MEM;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "CERT ECDSA");
			goto error;
		}
		(*handle)->allocated |= DRM_FTABLE_CERT_ECDSA;
		if ((result = load_icv((*handle)->cert_ecdsa, ftable->cert_ecdsa_p, &ftable->cert_ecdsa_size))
		    != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "CERT ECDSA");
			goto error;
		}
		if ((*handle)->readonly) {
			close_icv((*handle)->cert_ecdsa);
			(*handle)->cert_ecdsa = NULL;
		}
	}

	if (ftable->flag & DRM_FTABLE_CERT_SP_ECDSA) {
		if ((result = open_icv_common(ftable->sp_id, ICV_KIND_DRM, DRM_FTABLE_CERT_SP_ECDSA, -1,
		         &(*handle)->cert_sp_ecdsa, (*handle)->readonly))
		    != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "CERT SP ECDSA");
			goto error;
		}
		ftable->cert_sp_ecdsa_size = 512;
		if ((ftable->cert_sp_ecdsa_p = malloc(ftable->cert_sp_ecdsa_size)) == NULL) {
			line = __LINE__;
			result = TC_ICVMAN_ERR_OUT_OF_MEM;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "CERT SP ECDSA");
			goto error;
		}
		(*handle)->allocated |= DRM_FTABLE_CERT_SP_ECDSA;
		if ((result = load_icv((*handle)->cert_sp_ecdsa, ftable->cert_sp_ecdsa_p, &ftable->cert_sp_ecdsa_size))
		    != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "CERT SP ECDSA");
			goto error;
		}
		if ((*handle)->readonly) {
			close_icv((*handle)->cert_sp_ecdsa);
			(*handle)->cert_sp_ecdsa = NULL;
		}
	}

	if (ftable->flag & DRM_FTABLE_EKB) {
		if ((result = open_icv_common(ftable->sp_id, ICV_KIND_DRM, DRM_FTABLE_EKB, -1, &(*handle)->ekb,
		         (*handle)->readonly))
		    != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "EKB");
			goto error;
		}
		if ((result = get_icv_size((*handle)->ekb, &ftable->ekb_size)) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]", __FUNCTION__,
			    result, line, "EKB");
			goto error;
		}
		if (ftable->ekb_size != 0) {
			if ((ftable->ekb_p = malloc(ftable->ekb_size)) == NULL) {
				line = __LINE__;
				result = TC_ICVMAN_ERR_OUT_OF_MEM;
				write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]",
				    __FUNCTION__, result, line, "EKB");
				goto error;
			}
			(*handle)->allocated |= DRM_FTABLE_EKB;
			if ((result = load_icv((*handle)->ekb, ftable->ekb_p, &ftable->ekb_size)) != TC_ICVMAN_OK) {
				line = __LINE__;
				write_log(TC_LOG_ERR, "%s tc_icvman_result_t = [%d] line = [%d] data = [%s]",
				    __FUNCTION__, result, line, "EKB");
				goto error;
			}
		}
		if ((*handle)->readonly) {
			close_icv((*handle)->ekb);
			(*handle)->ekb = NULL;
		}
	}
	return TC_ICVMAN_OK;

error:
	if (ftable->flag & DRM_FTABLE_USTAT) {
		if (ftable->ustat_p != NULL) {
			free(ftable->ustat_p);
			ftable->ustat_p = NULL;
		}
		if ((*handle)->ustat != NULL) {
			close_icv((*handle)->ustat);
		}
	}
	if (ftable->flag & DRM_FTABLE_SMD) {
		if (ftable->smd_p != NULL) {
			free(ftable->smd_p);
			ftable->smd_p = NULL;
		}
		if ((*handle)->smd != NULL) {
			close_icv((*handle)->smd);
		}
	}
	if (ftable->flag & DRM_FTABLE_ICV) {
		if (ftable->icv_p != NULL) {
			free(ftable->icv_p);
			ftable->icv_p = NULL;
		}
		if ((*handle)->icv != NULL) {
			close_icv((*handle)->icv);
		}
	}
	if (ftable->flag & DRM_FTABLE_DNK) {
		if (ftable->dnk_p != NULL) {
			free(ftable->dnk_p);
			ftable->dnk_p = NULL;
		}
		if ((*handle)->dnk != NULL) {
			close_icv((*handle)->dnk);
		}
	}
	if (ftable->flag & DRM_FTABLE_CERT_ECDSA) {
		if (ftable->cert_ecdsa_p != NULL) {
			free(ftable->cert_ecdsa_p);
			ftable->cert_ecdsa_p = NULL;
		}
		if ((*handle)->cert_ecdsa != NULL) {
			close_icv((*handle)->cert_ecdsa);
		}
	}
	if (ftable->flag & DRM_FTABLE_CERT_SP_ECDSA) {
		if (ftable->cert_sp_ecdsa_p != NULL) {
			free(ftable->cert_sp_ecdsa_p);
			ftable->cert_sp_ecdsa_p = NULL;
		}
		if ((*handle)->cert_sp_ecdsa != NULL) {
			close_icv((*handle)->cert_sp_ecdsa);
		}
	}
	if (ftable->flag & DRM_FTABLE_EKB) {
		if (ftable->ekb_p != NULL) {
			free(ftable->ekb_p);
			ftable->ekb_p = NULL;
		}
		if ((*handle)->ekb != NULL) {
			close_icv((*handle)->ekb);
		}
	}
	if (*handle != NULL) {
		free(*handle);
		*handle = NULL;
	}
	return result;
}

/*
 * Opens the security file of the kind kind and the type type (for an EKB, of the version version) of the service
 * id: allocates *handle_p and takes the lock of the file.
 */
static tc_icvman_result_t open_icv_common(char *id, int kind, int type, u_int version, tc_icv_handle_t *handle_p,
    int readonly)
{
	char path[1024];
	tc_icvman_result_t result;
	int line;

	if ((*handle_p = malloc(sizeof(struct tc_icv_handle))) == NULL) {
		line = __LINE__;
		write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, TC_ICVMAN_ERR_OUT_OF_MEM, line);
		return TC_ICVMAN_ERR_OUT_OF_MEM;
	}
	(*handle_p)->type = type;
	(*handle_p)->kind = kind;
	if (kind == ICV_KIND_OTHER && type == ICV_TYPE_EKB) {
		(*handle_p)->version = version;
	} else {
		memset((*handle_p)->id, 0, sizeof((*handle_p)->id));
		memcpy((*handle_p)->id, id, 3);
	}
	get_icv_file_path(*handle_p, ICV_FILE_LOCK, path);
	get_icv_file_name(*handle_p, path);
	strcat(path, get_icv_file_ext(*handle_p, ICV_FILE_LOCK));
	if ((result = open_lock_icv(path, &(*handle_p)->lock_fd, 0)) != TC_ICVMAN_OK) {
		line = __LINE__;
		write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
		free(*handle_p);
		*handle_p = NULL;
		return result;
	}
	return TC_ICVMAN_OK;
}

/* Writes to path the directory of the file of the handle. */
static int get_icv_file_path(tc_icv_handle_t handle, int file, char *path)
{
	strcpy(path, get_icv_root_path(file));
	strcat(path, get_icv_type_path(handle));
	return 0;
}

/* Returns the directory the file file (ICV_FILE_*) of a security file is in. */
static char *get_icv_root_path(int file)
{
	switch (toupper(file)) {
	case ICV_FILE_MASTER:
	case ICV_FILE_PREVIOUS:
		return ICV_SYSTEM_DIR;
	case ICV_FILE_BACKUP:
	case ICV_FILE_LOCK:
		return ICV_CORE_DIR;
	default:
		return NULL;
	}
}

/* Returns the subdirectory of the kind of security file of the handle. */
static char *get_icv_type_path(tc_icv_handle_t handle)
{
	switch (handle->kind) {
	case ICV_KIND_DRM:
		switch (handle->type) {
		case DRM_FTABLE_USTAT:
			return "status";
		case DRM_FTABLE_DNK:
			return "dnk";
		case DRM_FTABLE_EKB:
			return "ekb";
		case DRM_FTABLE_SMD:
		case DRM_FTABLE_ICV:
			return "misc";
		case DRM_FTABLE_CERT_ECDSA:
		case DRM_FTABLE_CERT_SP_ECDSA:
			return "cert";
		default:
			return NULL;
		}
	case ICV_KIND_OTHER:
		switch (handle->type) {
		case ICV_TYPE_COLIST:
			return "colist";
		case ICV_TYPE_EKB:
		case ICV_TYPE_EKB_CAPTBL:
		case ICV_TYPE_EKB_DEVSAL:
			return "ekb";
		case ICV_TYPE_EKB_CAPTBL_MAC:
			return "misc";
		default:
			return NULL;
		}
	default:
		return NULL;
	}
}

/* Appends to path the name of the file of the handle, without its extension. */
static int get_icv_file_name(tc_icv_handle_t handle, char *path)
{
	char name[16];

	strcat(path, "/");
	switch (handle->kind) {
	case ICV_KIND_DRM:
		switch (handle->type) {
		case DRM_FTABLE_USTAT:
			sprintf(name, "%02x%02x%02x", handle->id[0], handle->id[1], handle->id[2]);
			break;
		case DRM_FTABLE_SMD:
			sprintf(name, "%02x%02x", handle->id[0], 0);
			break;
		case DRM_FTABLE_ICV:
			sprintf(name, "%02x%02x", handle->id[0], 1);
			break;
		case DRM_FTABLE_DNK:
			sprintf(name, "%02x%02x%02x", handle->id[0], handle->id[1], handle->id[2]);
			break;
		case DRM_FTABLE_EKB:
			sprintf(name, "%02x%02x%02x", handle->id[0], handle->id[1], handle->id[2]);
			break;
		case DRM_FTABLE_CERT_ECDSA:
			sprintf(name, "%02x%02x%02x%02x", handle->id[0], handle->id[1], handle->id[2], 1);
			break;
		case DRM_FTABLE_CERT_SP_ECDSA:
			sprintf(name, "%02x%02x%02x%02x", handle->id[0], handle->id[1], handle->id[2], 2);
			break;
		}
		break;
	case ICV_KIND_OTHER:
		switch (handle->type) {
		case ICV_TYPE_COLIST:
			sprintf(name, "%02x", handle->id[0]);
			break;
		case ICV_TYPE_EKB:
			sprintf(name, "%08x", handle->version);
			break;
		case ICV_TYPE_EKB_CAPTBL:
			sprintf(name, "ekb_table");
			break;
		case ICV_TYPE_EKB_CAPTBL_MAC:
			sprintf(name, "ffff");
			break;
		case ICV_TYPE_EKB_DEVSAL:
			sprintf(name, "device");
			break;
		}
		break;
	}
	strcat(path, name);
	return 0;
}

/* Returns the extension of the file file (ICV_FILE_*) of the security file of the handle. */
static char *get_icv_file_ext(tc_icv_handle_t handle, int file)
{
	switch (handle->kind) {
	case ICV_KIND_DRM:
		switch (toupper(file)) {
		case ICV_FILE_MASTER:
		case ICV_FILE_BACKUP:
			return ".dat";
		case ICV_FILE_PREVIOUS:
			return ".da0";
		case ICV_FILE_LOCK:
			return ".lock";
		default:
			return NULL;
		}
	case ICV_KIND_OTHER:
		switch (handle->type) {
		case ICV_TYPE_COLIST:
		case ICV_TYPE_EKB_CAPTBL:
		case ICV_TYPE_EKB_CAPTBL_MAC:
			switch (toupper(file)) {
			case ICV_FILE_MASTER:
			case ICV_FILE_BACKUP:
				return ".dat";
			case ICV_FILE_PREVIOUS:
				return ".da0";
			case ICV_FILE_LOCK:
				return ".lock";
			default:
				return NULL;
			}
		case ICV_TYPE_EKB:
			switch (toupper(file)) {
			case ICV_FILE_MASTER:
			case ICV_FILE_BACKUP:
				return ".ekb";
			case ICV_FILE_PREVIOUS:
				return ".ek0";
			case ICV_FILE_LOCK:
				return ".lock";
			default:
				return NULL;
			}
		case ICV_TYPE_EKB_DEVSAL:
			switch (toupper(file)) {
			case ICV_FILE_MASTER:
			case ICV_FILE_BACKUP:
				return ".sal";
			case ICV_FILE_PREVIOUS:
				return ".sa0";
			case ICV_FILE_LOCK:
				return ".lock";
			default:
				return NULL;
			}
		default:
			return NULL;
		}
	default:
		return NULL;
	}
}

/*
 * Saves size bytes of data to the file: the master becomes the previous version (unless for_reg), the new master
 * gets the data with their ICV, and the backup the ICV of the inode of the master and of its own change time.
 */
static tc_icvman_result_t save_icv_common(tc_icv_handle_t handle, u_char *data, int size, int for_reg)
{
	char master_path[1024];
	char backup_path[1024];
	char previous_path[1024];
	int fd;
	int master_version;
	u_int ino;
	int icv_size;
	int backup_version;
	time_t ctime;
	u_char *buf;
	u_char *icv;
	tc_icvman_result_t result;
	int write_size;
	int line;

	get_icv_file_path(handle, ICV_FILE_MASTER, master_path);
	get_icv_file_name(handle, master_path);
	strcat(master_path, get_icv_file_ext(handle, ICV_FILE_MASTER));
	get_icv_file_path(handle, ICV_FILE_BACKUP, backup_path);
	get_icv_file_name(handle, backup_path);
	strcat(backup_path, get_icv_file_ext(handle, ICV_FILE_BACKUP));
	get_icv_file_path(handle, ICV_FILE_PREVIOUS, previous_path);
	get_icv_file_name(handle, previous_path);
	strcat(previous_path, get_icv_file_ext(handle, ICV_FILE_PREVIOUS));

	if (!for_reg) {
		if (access(previous_path, F_OK) >= 0) {
			if ((result = check_icv_hardlink(previous_path)) != TC_ICVMAN_OK) {
				line = __LINE__;
				write_log(TC_LOG_ERR, ICVMAN_LOG_PATH, __FUNCTION__, result, line, previous_path);
				return result;
			}
		}
		if (access(master_path, F_OK) >= 0) {
			if (rename(master_path, previous_path) < 0) {
				line = __LINE__;
				write_log(TC_LOG_ERR, ICVMAN_LOG_PATH, __FUNCTION__, TC_ICVMAN_ERR_FILE_IO, line,
				    master_path);
				return TC_ICVMAN_ERR_FILE_IO;
			}
		}
	}

	if ((result = open_lock_icv(master_path, &fd, 0)) != TC_ICVMAN_OK) {
		line = __LINE__;
		write_log(TC_LOG_ERR, ICVMAN_LOG_PATH, __FUNCTION__, TC_ICVMAN_ERR_FILE_IO, line, master_path);
		return result;
	}
	if (size > 0) {
		set_master_version(&master_version);
		if (write(fd, &master_version, sizeof(master_version)) != sizeof(master_version)) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_PATH, __FUNCTION__, TC_ICVMAN_ERR_FILE_IO, line, master_path);
			close(fd);
			return TC_ICVMAN_ERR_FILE_IO;
		}
		if ((buf = calloc(size, 1)) == NULL) {
			line = __LINE__;
			write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, TC_ICVMAN_ERR_OUT_OF_MEM,
			    line);
			close(fd);
			return TC_ICVMAN_ERR_OUT_OF_MEM;
		}
		memcpy(buf, data, size);
		if ((result = get_inode(fd, &ino)) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
			free(buf);
			close(fd);
			return result;
		}
		icv_size = size + ICV_OVERHEAD;
		if ((icv = calloc(icv_size, 1)) == NULL) {
			line = __LINE__;
			write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, TC_ICVMAN_ERR_OUT_OF_MEM,
			    line);
			free(buf);
			close(fd);
			return TC_ICVMAN_ERR_OUT_OF_MEM;
		}
		if (tc_drm_icv_make(buf, size, ino, icv, &icv_size) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, TC_ICVMAN_ERR_ICV, line);
			free(buf);
			free(icv);
			close(fd);
			return TC_ICVMAN_ERR_ICV;
		}
		write_size = write(fd, icv, icv_size);
		line = __LINE__;
		if (write_size != icv_size) {
			write_log(TC_LOG_ERR, ICVMAN_LOG_PATH, __FUNCTION__, TC_ICVMAN_ERR_FILE_IO, line, master_path);
			free(buf);
			free(icv);
			close(fd);
			return TC_ICVMAN_ERR_FILE_IO;
		}
		free(buf);
		free(icv);
	}
	close(fd);

	if (access(backup_path, F_OK) >= 0) {
		/* The backup is replaced, not written over. */
		if ((result = check_icv_hardlink(backup_path)) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_PATH, __FUNCTION__, result, line, backup_path);
			return result;
		}
		if (unlink(backup_path) < 0) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_PATH, __FUNCTION__, TC_ICVMAN_ERR_FILE_IO, line, backup_path);
			return TC_ICVMAN_ERR_FILE_IO;
		}
	}
	if ((result = open_lock_icv(backup_path, &fd, 0)) != TC_ICVMAN_OK) {
		line = __LINE__;
		write_log(TC_LOG_ERR, ICVMAN_LOG_PATH, __FUNCTION__, result, line, backup_path);
		return result;
	}
	if (size > 0) {
		set_backup_version(&backup_version);
		if (write(fd, &backup_version, sizeof(backup_version)) != sizeof(backup_version)) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_PATH, __FUNCTION__, TC_ICVMAN_ERR_FILE_IO, line, backup_path);
			close(fd);
			return TC_ICVMAN_ERR_FILE_IO;
		}
		if ((result = get_ctime(fd, &ctime)) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
			close(fd);
			return result;
		}
		if ((buf = calloc(ICV_BACKUP_DATA_SIZE, 1)) == NULL) {
			line = __LINE__;
			write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, TC_ICVMAN_ERR_OUT_OF_MEM,
			    line);
			close(fd);
			return TC_ICVMAN_ERR_OUT_OF_MEM;
		}
		set_inode_and_ctime_to_buf(ino, ctime, buf, ICV_BACKUP_DATA_SIZE);
		icv_size = ICV_BACKUP_HEADER_SIZE;
		if ((icv = calloc(ICV_BACKUP_HEADER_SIZE, 1)) == NULL) {
			line = __LINE__;
			write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, TC_ICVMAN_ERR_OUT_OF_MEM,
			    line);
			free(buf);
			close(fd);
			return TC_ICVMAN_ERR_OUT_OF_MEM;
		}
		if ((result = get_inode(fd, &ino)) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
			free(buf);
			free(icv);
			close(fd);
			return result;
		}
		if (tc_drm_icv_make(buf, ICV_BACKUP_DATA_SIZE, ino, icv, &icv_size) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, TC_ICVMAN_ERR_ICV, line);
			free(buf);
			free(icv);
			close(fd);
			return TC_ICVMAN_ERR_ICV;
		}
		if (write(fd, icv, icv_size) != icv_size) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_PATH, __FUNCTION__, TC_ICVMAN_ERR_FILE_IO, line, backup_path);
			free(buf);
			free(icv);
			close(fd);
			return TC_ICVMAN_ERR_FILE_IO;
		}
		free(buf);
		free(icv);

		/* The data follow, with their ICV made with the inode of the backup. */
		if ((buf = calloc(size, 1)) == NULL) {
			line = __LINE__;
			write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, TC_ICVMAN_ERR_OUT_OF_MEM,
			    line);
			close(fd);
			return TC_ICVMAN_ERR_OUT_OF_MEM;
		}
		memcpy(buf, data, size);
		if ((result = get_inode(fd, &ino)) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
			free(buf);
			close(fd);
			return result;
		}
		icv_size = size + ICV_OVERHEAD;
		if ((icv = calloc(icv_size, 1)) == NULL) {
			line = __LINE__;
			write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, TC_ICVMAN_ERR_OUT_OF_MEM,
			    line);
			free(buf);
			close(fd);
			return TC_ICVMAN_ERR_OUT_OF_MEM;
		}
		if (tc_drm_icv_make(buf, size, ino, icv, &icv_size) != TC_ICVMAN_OK) {
			line = __LINE__;
			write_log(TC_LOG_ERR, TC_ICVMAN_RESULT_LOG_FORMAT, __FUNCTION__, TC_ICVMAN_ERR_ICV, line);
			free(buf);
			free(icv);
			close(fd);
			return TC_ICVMAN_ERR_ICV;
		}
		if (write(fd, icv, icv_size) != icv_size) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_PATH, __FUNCTION__, TC_ICVMAN_ERR_FILE_IO, line, backup_path);
			free(buf);
			free(icv);
			close(fd);
			return TC_ICVMAN_ERR_FILE_IO;
		}
		free(buf);
		free(icv);
	}
	close(fd);
	return TC_ICVMAN_OK;
}

/*
 * Opens path into *fd: for reading, or else for writing, created if needed and locked without waiting. Returns
 * TC_ICVMAN_ERR_OPEN_BUSY when another process holds the lock.
 */
static tc_icvman_result_t open_lock_icv(char *path, int *fd, int readonly)
{
	tc_icvman_result_t result;
	int line;

	if (readonly) {
		if ((*fd = open(path, O_RDONLY)) < 0) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_PATH, __FUNCTION__, TC_ICVMAN_ERR_FILE_IO, line, path);
			return TC_ICVMAN_ERR_FILE_IO;
		}
	} else {
		if ((*fd = open(path, O_RDWR | O_CREAT | O_SYNC, 0666)) < 0) {
			line = __LINE__;
			write_log(TC_LOG_ERR, ICVMAN_LOG_PATH, __FUNCTION__, TC_ICVMAN_ERR_FILE_IO, line, path);
			return TC_ICVMAN_ERR_FILE_IO;
		}
		if (flock(*fd, LOCK_EX | LOCK_NB) < 0) {
			line = __LINE__;
			if (errno == EWOULDBLOCK) {
				result = TC_ICVMAN_ERR_OPEN_BUSY;
			} else {
				result = TC_ICVMAN_ERR_FILE_IO;
			}
			write_log(TC_LOG_ERR, ICVMAN_LOG_PATH, __FUNCTION__, result, line, path);
			close(*fd);
			return result;
		}
	}
	return TC_ICVMAN_OK;
}

/* Writes to buf (size bytes, cleared first) the inode ino and the change time ctime, as the backup holds them. */
static void set_inode_and_ctime_to_buf(u_int ino, time_t ctime, u_char *buf, int size)
{
	memset(buf, 0, size);
	memcpy(buf, &ino, sizeof(ino));
	memcpy(buf + sizeof(ino), &ctime, sizeof(ctime));
}

/* Checks that the file path has no other link, which a copy of the file kept elsewhere would be. */
static tc_icvman_result_t check_icv_hardlink(char *path)
{
	struct stat st;
	int line;

	if (stat(path, &st) < 0) {
		line = __LINE__;
		write_log(TC_LOG_ERR, ICVMAN_LOG_PATH, __FUNCTION__, TC_ICVMAN_ERR_FILE_IO, line, path);
		return TC_ICVMAN_ERR_FILE_IO;
	}
	if (st.st_nlink >= 2) {
		line = __LINE__;
		write_log(TC_LOG_ERR, ICVMAN_LOG_PATH, __FUNCTION__, TC_ICVMAN_ERR_ICV, line, path);
		return TC_ICVMAN_ERR_ICV;
	}
	return TC_ICVMAN_OK;
}

/* The version a master starts with. */
static void set_master_version(int *version)
{
	*version = 0;
}

/* The version a backup starts with. */
static void set_backup_version(int *version)
{
	*version = 0;
}

static tc_icvman_result_t get_inode(int fd, u_int *ino)
{
	return get_inode_and_ctime(fd, ino, NULL);
}

static tc_icvman_result_t get_ctime(int fd, time_t *ctime)
{
	return get_inode_and_ctime(fd, NULL, ctime);
}

/* Sets *ino and *ctime, where not NULL, to the inode and the change time of the open file fd. */
static tc_icvman_result_t get_inode_and_ctime(int fd, u_int *ino, time_t *ctime)
{
	struct stat st;

	if (fstat(fd, &st) < 0) {
		write_log(TC_LOG_ERR, "%s errno = [%d] line = [%d]", __FUNCTION__, errno, __LINE__);
		return TC_ICVMAN_ERR_FILE_IO;
	}
	if (ino != NULL) {
		*ino = st.st_ino;
	}
	if (ctime != NULL) {
		*ctime = st.st_ctime;
	}
	return TC_ICVMAN_OK;
}
