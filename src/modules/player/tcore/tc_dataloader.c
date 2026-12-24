/*
 * Loading of the data files of the core (usage rights, MQT security information) into memory.
 */
#include <sys/types.h>
#include <stdlib.h>
#include <errno.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_system.h"
#include "tc_dataloader.h"

/*
 * Reads the whole file path into a buffer it allocates, and sets *data_p to the buffer and *size_p to its size.
 * The buffer is released with tc_free_data().
 */
tc_dataloader_result_t tc_load_data(const char *path, u_char **data_p, size_t *size_p)
{
	int fd;
	off_t ret;
	int line;

	fd = tc_open_rdonly(path);
	line = __LINE__;
	if (fd < 0) {
		if (errno == ENOENT) {
			write_log(TC_LOG_ERR, "%s tc_dataloader_result_t = [%d] line = [%d] path = [%s]", __FUNCTION__,
			    TC_DATALOADER_ERR_FILE_NOT_FOUND, line, path);
			return TC_DATALOADER_ERR_FILE_NOT_FOUND;
		}
		write_log(TC_LOG_ERR, "%s tc_dataloader_result_t = [%d] line = [%d] path = [%s]", __FUNCTION__,
		    TC_DATALOADER_ERR_FILE_IO, line, path);
		return TC_DATALOADER_ERR_FILE_IO;
	}

	*size_p = tc_lseek_end(fd, 0);
	ret = tc_lseek_set(fd, 0);
	line = __LINE__;
	if (ret < 0) {
		write_log(TC_LOG_ERR, "%s tc_dataloader_result_t = [%d] line = [%d] path = [%s]", __FUNCTION__,
		    TC_DATALOADER_ERR_FILE_IO, line, path);
		tc_close(fd);
		return TC_DATALOADER_ERR_FILE_IO;
	}

	*data_p = malloc(*size_p);
	if (*data_p == NULL) {
		line = __LINE__;
		write_log(TC_LOG_ERR, "%s tc_dataloader_result_t = [%d] line = [%d]", __FUNCTION__,
		    TC_DATALOADER_ERR_MEM, line);
		tc_close(fd);
		return TC_DATALOADER_ERR_MEM;
	}

	if (tc_read(fd, *data_p, *size_p) < 0) {
		line = __LINE__;
		goto read_error;
	}

	if (tc_close(fd) < 0) {
		line = __LINE__;
		goto read_error;
	}
	return TC_DATALOADER_OK;

read_error:
	write_log(TC_LOG_ERR, "%s tc_dataloader_result_t = [%d] line = [%d] path = [%s]", __FUNCTION__,
	    TC_DATALOADER_ERR_FILE_IO, line, path);
	free(*data_p);
	tc_close(fd);
	return TC_DATALOADER_ERR_FILE_IO;
}

/*
 * Loads the usage right file path with tc_load_data(). Returns TC_OK, or TC_ERR_RIGHT_NOT_FOUND, TC_ERR_RIGHT_IO
 * or TC_ERR_OUT_OF_MEM, logged with the line.
 */
tc_result_t load_ur_data(const char *path, u_char **data_p, int *size_p)
{
	tc_dataloader_result_t dl_ret;
	int line;

	dl_ret = tc_load_data(path, data_p, (size_t *)size_p);
	line = __LINE__;
	switch (dl_ret) {
	case TC_DATALOADER_ERR_FILE_NOT_FOUND:
		write_log(TC_LOG_ERR, "%s tc_result_t = [%d] line = [%d] path = [%s]", __FUNCTION__,
		    TC_ERR_RIGHT_NOT_FOUND, line, path);
		return TC_ERR_RIGHT_NOT_FOUND;
	case TC_DATALOADER_ERR_FILE_IO:
		write_log(TC_LOG_ERR, "%s tc_result_t = [%d] line = [%d] path = [%s]", __FUNCTION__, TC_ERR_RIGHT_IO,
		    line, path);
		return TC_ERR_RIGHT_IO;
	case TC_DATALOADER_ERR_MEM:
		write_log(TC_LOG_ERR, "%s tc_result_t = [%d] line = [%d]", __FUNCTION__, TC_ERR_OUT_OF_MEM, line);
		return TC_ERR_OUT_OF_MEM;
	}
	return TC_OK;
}

/* Releases a buffer tc_load_data() gave. */
void tc_free_data(u_char *data)
{
	free(data);
}
