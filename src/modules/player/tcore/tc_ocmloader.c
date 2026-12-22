/*
 * Loading of the OCMs. All of them are built into the module except the one of the first initialization, which
 * is read from the OCM directory.
 */
#include <sys/types.h>
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_dataloader.h"
#include "tc_ocmloader.h"

/* The directory the OCMs that are not built into the module are read from. */
#define OCM_DIR "/opt1/MusicCh/openmg/ocm/"

/* The size of the buffer the path of an OCM file is made in. */
#define OCM_PATH_MAX 1024

/* The OCM read from OCM_DIR, which free_ocm() releases. */
u_char *init_ocm_buf_p = NULL;

/*
 * Sets *ocm_p and *ocm_size_p to the OCM ocm_name (one of the OCM_ names). Returns TC_OK, or TC_ERR_FATAL or
 * TC_ERR_OUT_OF_MEM, logged with the line.
 */
tc_result_t load_ocm(char *ocm_name, u_char **ocm_p, size_t *ocm_size_p)
{
	char path[OCM_PATH_MAX];
	int ocm_id;
	tc_dataloader_result_t dl_ret;
	int line;

	if (strcmp(ocm_name, OCM_DRM) == 0) {
		ocm_id = OCM_ID_DRM;
	} else if (strcmp(ocm_name, OCM_DRM_REG) == 0) {
		ocm_id = OCM_ID_DRM_REG;
	} else if (strcmp(ocm_name, OCM_DRM_ICV) == 0) {
		ocm_id = OCM_ID_DRM_ICV;
	} else if (strcmp(ocm_name, OCM_RENDERER) == 0) {
		ocm_id = OCM_ID_RENDERER;
	} else if (strcmp(ocm_name, OCM_RIPPER) == 0) {
		ocm_id = OCM_ID_RIPPER;
	} else if (strcmp(ocm_name, OCM_PDLCM) == 0) {
		ocm_id = OCM_ID_PDLCM;
	} else if (strcmp(ocm_name, OCM_INIT) == 0) {
		strcpy(path, OCM_DIR);
		strcat(path, ocm_name);
		ocm_id = OCM_ID_FILE;
	} else {
		ocm_id = OCM_ID_DRM;
	}

	if (ocm_id == OCM_ID_FILE) {
		dl_ret = tc_load_data(path, ocm_p, ocm_size_p);
		init_ocm_buf_p = *ocm_p;
		line = __LINE__;
		switch (dl_ret) {
		/*
		 * The OCM file is missing or cannot be read: the core cannot be initialized, and the path is logged to
		 * tell which file it is.
		 */
		case TC_DATALOADER_ERR_FILE_NOT_FOUND:
			write_log(TC_LOG_ERR, "%s tc_result_t = [%d] line = [%d] path = %s", __FUNCTION__, TC_ERR_FATAL,
			    line, path);
			return TC_ERR_FATAL;
		case TC_DATALOADER_ERR_FILE_IO:
			write_log(TC_LOG_ERR, "%s tc_result_t = [%d] line = [%d] path = %s", __FUNCTION__, TC_ERR_FATAL,
			    line, path);
			return TC_ERR_FATAL;
		/* tc_load_data() could not allocate the buffer of the OCM. */
		case TC_DATALOADER_ERR_MEM:
			write_log(TC_LOG_ERR, "%s tc_result_t = [%d] line = [%d]", __FUNCTION__, TC_ERR_OUT_OF_MEM,
			    line);
			return TC_ERR_OUT_OF_MEM;
		}
	} else {
		/*
		 * The OCM is built into the module: get_ocm_info() gives its address and size, and returns 1 if it has
		 * the OCM ocm_id. The buffer is part of the module, not allocated, so init_ocm_buf_p is left alone and
		 * free_ocm() does not release it.
		 */
		if (get_ocm_info(ocm_id, ocm_p, ocm_size_p) != 1) {
			line = __LINE__;
			write_log(TC_LOG_ERR, "%s get_ocm_info() = [%d] line = [%d]", __FUNCTION__, TC_ERR_FATAL, line);
			return TC_ERR_FATAL;
		}
	}
	return TC_OK;
}

/* Releases the OCM ocm that load_ocm() gave, if it was read from OCM_DIR. */
void free_ocm(u_char *ocm)
{
	if (ocm != NULL && ocm == init_ocm_buf_p) {
		tc_free_data(ocm);
		init_ocm_buf_p = NULL;
	}
}
