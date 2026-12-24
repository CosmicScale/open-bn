/*
 * Loading of the DRM file table of a service, with the results of the core and a check that every file the table
 * says it holds is there.
 */
#include "tsalwrap.h"
#include "tc_types.h"
#include "tc_log.h"
#include "tc_icvman.h"
#include "tc_init_drm_table_wrapper.h"

/*
 * Loads the DRM file table *ftable (flag as init_drm_table() takes it) and sets *handle to it. Returns TC_OK, or
 * TC_ERR_OUT_OF_MEM, TC_ERR_FATAL, TC_ERR_SYSTEM_DATA or TC_ERR_SERVICE_UNKNOWN, logged with the line; on a
 * failure the table is released.
 */
tc_result_t tc_init_drm_table_wrap(drm_file_table_t *ftable, tc_drm_table_handle_t *handle, int flag)
{
	tc_icvman_result_t icv_ret;
	tc_result_t result;
	int line;

	icv_ret = init_drm_table(ftable, handle, flag);
	if (icv_ret != TC_ICVMAN_OK) {
		if (icv_ret == TC_ICVMAN_ERR_OUT_OF_MEM) {
			/*
			 * There was no memory for the buffers the files are read into.
			 */
			result = TC_ERR_OUT_OF_MEM;
			line = __LINE__;
		} else if (icv_ret == TC_ICVMAN_ERR_SAL_MISC) {
			/*
			 * The SAL failed for a reason of its own: nothing the caller can fix, so it is fatal.
			 */
			result = TC_ERR_FATAL;
			line = __LINE__;
		} else {
			/*
			 * TC_ICVMAN_ERR_ICV, TC_ICVMAN_ERR_FILE_IO, TC_ICVMAN_ERR_OPEN_BUSY: the files of the service cannot be
			 * read or do not verify.
			 */
			result = TC_ERR_SYSTEM_DATA;
			line = __LINE__;
		}
		goto end;
	}
	/*
	 * A service without its DNK file is not a service this player knows.
	 */
	if ((ftable->flag & DRM_FTABLE_DNK) && ftable->dnk_size == 0) {
		result = TC_ERR_SERVICE_UNKNOWN;
		line = __LINE__;
		goto fin;
	}

	/*
	 * Every other file the flag asks for must be there and not empty, or the files of the service are
	 * incomplete: that is reported as for the files that could not be read. The files the flag does not ask for
	 * are not checked.
	 */
	/* the usage status */
	if (((ftable->flag & DRM_FTABLE_USTAT) && ftable->ustat_size == 0)
	    /* the SMD */
	    || ((ftable->flag & DRM_FTABLE_SMD) && ftable->smd_size == 0)
	    /* the ICV */
	    || ((ftable->flag & DRM_FTABLE_ICV) && ftable->icv_size == 0)
	    /* the ECDSA certificate */
	    || ((ftable->flag & DRM_FTABLE_CERT_ECDSA) && ftable->cert_ecdsa_size == 0)
	    /* the ECDSA certificate of the service provider */
	    || ((ftable->flag & DRM_FTABLE_CERT_SP_ECDSA) && ftable->cert_sp_ecdsa_size == 0)
	    /* the EKB */
	    || ((ftable->flag & DRM_FTABLE_EKB) && ftable->ekb_size == 0)) {
		/*
		 * The table was loaded: its flag is cleared and it is released before returning, as after every
		 * failure that follows init_drm_table().
		 */
		result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto fin;
	}
	return TC_OK;

fin:
	ftable->flag = 0;
	fin_drm_table(*handle, ftable);
end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}
