/*
 * Loading of the data files of the core (usage rights, MQT security information) into memory.
 */
#ifndef TC_DATALOADER_H
#define TC_DATALOADER_H

#include <sys/types.h>

#include "tc_error.h"

typedef enum {
	TC_DATALOADER_OK = 0,
	TC_DATALOADER_ERR_FILE_NOT_FOUND = 1,
	TC_DATALOADER_ERR_FILE_IO = 2,
	TC_DATALOADER_ERR_MEM = 3
} tc_dataloader_result_t;

/* tc_dataloader.c */
tc_dataloader_result_t tc_load_data(const char *path, u_char **data_p, size_t *size_p);
tc_result_t load_ur_data(const char *path, u_char **data_p, int *size_p);
void tc_free_data(u_char *data);

#endif /* TC_DATALOADER_H */
