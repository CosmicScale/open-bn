/*
 * Installs the service data that come with the program: the security files of the service (device
 * node key, certificate and EKB) and the DRM files computed from them and the default usage right.
 */
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include "drm_file_table.h"
#include "tsalwrap.h"
#include "tc_dataloader.h"
#include "tc_base_types.h"
#include "tc_mqt_types.h"
#include "tc_icvman.h"
#include "tc_log.h"
#include "tc_internal.h"
#include "tc_setup.h"

/* The certificate, the device node key and the EKB of the service, as shipped. */
const unsigned char tc_cert_import[] = {
#include "../../../../assets/modules/player/tcore/tc_cert_import.inc"
};
const unsigned char tc_dnk_import[] = {
#include "../../../../assets/modules/player/tcore/tc_dnk_import.inc"
};
const unsigned char tc_ekb_import[] = {
#include "../../../../assets/modules/player/tcore/tc_ekb_import.inc"
};

/* The types of the security files, as open_icv() knows them. */
#define ICV_TYPE_DNK 0x80
#define ICV_TYPE_CERT 0x200
#define ICV_TYPE_EKB 0x1000

/*
 * Every function of this file logs its result with the line of the step that failed; a security
 * file or a DRM file that exists already is a failure: the setup runs once.
 *
 * The flags of the DRM file table ask init_drm_table() for the files the service data are computed
 * from, and for nothing else.
 */
#define DRM_TABLE_SETUP_FLAGS 0x129C

/*
 * Saves one security file of the service sp_id (dat, dat_size bytes) under its type. The file must
 * not exist yet. Returns TC_OK or the result of the step that failed, which is logged.
 */
static tc_result_t save_security_file(const char *sp_id, int type, const char *dat, size_t dat_size)
{
	tc_result_t result;
	tc_icvman_result_t icvman_result;
	tc_icv_handle_t icv_handle;
	size_t icv_size;
	int line;

	if ((icvman_result = open_icv((char *)sp_id, type, &icv_handle)) != TC_ICVMAN_OK) {
		/*
		 * The result depends on why the file could not be opened.
		 */
		if (icvman_result == TC_ICVMAN_ERR_OUT_OF_MEM) {
			result = TC_ERR_OUT_OF_MEM;
			line = __LINE__;
			goto end;
		}
		if (icvman_result == TC_ICVMAN_ERR_OPEN_BUSY) {
			/* The file is in use. */
			result = TC_ERR_SYSTEM_DATA;
			line = __LINE__;
			goto end;
		}
		/* Any other failure of the security directory. */
		result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto end;
	}

	if (get_icv_size(icv_handle, &icv_size) != TC_ICVMAN_OK) {
		result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto error;
	}
	/* The file must not exist yet: the setup runs once. */
	if (icv_size != 0) {
		result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto error;
	}
	/* Write it. */
	if ((icvman_result = save_icv(icv_handle, (u_char *)dat, dat_size)) != TC_ICVMAN_OK) {
		/* Out of memory is reported as such, any other failure as a failure of the security
		 * directory. */
		if (icvman_result == TC_ICVMAN_ERR_OUT_OF_MEM)
			result = TC_ERR_OUT_OF_MEM;
		else
			result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto error;
	}
	if (close_icv(icv_handle) != TC_ICVMAN_OK) {
		result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto error;
	}
	return TC_OK;

error:
	close_icv(icv_handle);

end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);

	return result;
}

/* Saves the security files of the service sp_id that come with the program. */
static tc_result_t save_security_files(const char *sp_id)
{
	tc_result_t result;
	int line;

	if (memcmp(sp_id, "\0\0\0", 1) == 0) {
		/* The device node key first, then the certificate and the EKB. */
		if ((result = save_security_file(sp_id, ICV_TYPE_DNK, (char *)tc_dnk_import, sizeof(tc_dnk_import)))
		    != TC_OK) {
			/* save_security_file() has logged the cause; this logs which file
			 * failed. */
			line = __LINE__;
			goto error;
		}

		if ((result = save_security_file(sp_id, ICV_TYPE_CERT, (char *)tc_cert_import, sizeof(tc_cert_import)))
		    != TC_OK) {
			/* Same as above. The device node key saved before stays in
			 * place. */
			line = __LINE__;
			goto error;
		}

		if ((result = save_security_file(sp_id, ICV_TYPE_EKB, (char *)tc_ekb_import, sizeof(tc_ekb_import)))
		    != TC_OK) {
			/* Same as above. The files saved before stay in
			 * place. */
			line = __LINE__;
			goto error;
		}
	} else {
		/* Only the security files of the default service come with the program. */
		result = TC_ERR_SERVICE_UNKNOWN;
		line = __LINE__;
		goto error;
	}
	return TC_OK;
error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);

	return result;
}

/*
 * Computes the DRM files of the service sp_id from its security files and the usage right ur_data
 * (ur_size bytes). The EKB of the table is replaced by its local EKB for the computation and put
 * back afterwards. Returns TC_OK or the result of the step that failed, which is logged.
 */
static tc_result_t calc_security_files(u_char *sp_id, const u_char *ur_data, int ur_size)
{
	tc_result_t result;
	tc_icvman_result_t icvman_result;
	drm_context_t drm_context;
	drm_file_table_t ftable;
	tc_drm_table_handle_t handle;
	u_char *ekb_data;
	int ekb_size;
	u_char *lekb_data;
	int lekb_size;
	int line;

	ftable.flag = DRM_TABLE_SETUP_FLAGS;
	memcpy(ftable.sp_id, sp_id, sizeof(ftable.sp_id));

	/* Open the DRM file table of the service. */
	if ((icvman_result = init_drm_table(&ftable, &handle, 0)) != TC_ICVMAN_OK) {
		/* The result depends on why the table could not be opened. */
		if (icvman_result == TC_ICVMAN_ERR_OUT_OF_MEM) {
			result = TC_ERR_OUT_OF_MEM;
			line = __LINE__;
			goto end;
		}
		/* The SAL failed. */
		if (icvman_result == TC_ICVMAN_ERR_SAL_MISC) {
			result = TC_ERR_FATAL;
			line = __LINE__;
			goto end;
		}
		if (icvman_result == TC_ICVMAN_ERR_OPEN_BUSY) {
			/* The table is in use. */
			result = TC_ERR_SYSTEM_DATA;
			line = __LINE__;
			goto end;
		}
		/* Any other failure of the security directory. */
		result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto end;
	}

	/* The DRM files must not exist yet, and the security files must. */
	if (ftable.smd_size != 0 || ftable.icv_size != 0 || ftable.ustat_size != 0) {
		/* An earlier setup has left its DRM files: they are not
		 * overwritten. */
		result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto fin_table;
	}
	if (ftable.dnk_size == 0 || ftable.cert_ecdsa_size == 0 || ftable.ekb_size == 0) {
		/* The security files are missing: save_security_files() runs
		 * first. */
		result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto fin_table;
	}
	if ((result = tc_error_map(drm_init(sp_id, &drm_context), 0)) != TC_OK) {
		/* No DRM context for the service; the table is closed
		 * again. */
		line = __LINE__;
		goto fin_table;
	}

	if ((lekb_data = malloc(ftable.ekb_size)) == NULL) {
		line = __LINE__;
		result = TC_ERR_OUT_OF_MEM;
		goto fin_drm;
	}
	lekb_size = ftable.ekb_size;
	/* The local EKB of the usage right, at most as large as the EKB. */
	if ((result = tc_convert_ekb_to_localekb(ftable.ekb_p, ftable.ekb_size, lekb_data, &lekb_size,
	         (u_char *)ur_data, ur_size))
	    != TC_OK) {
		/*
		 * The EKB cannot be converted for this usage right. The local EKB
		 * is released with the DRM context and the table.
		 */
		line = __LINE__;
		goto free_lekb;
	}

	ekb_data = ftable.ekb_p;
	ekb_size = ftable.ekb_size;
	/* The first initialization runs on the local EKB in place of the EKB. */
	ftable.ekb_p = lekb_data;
	ftable.ekb_size = lekb_size;
	/* Compute and write the DRM files. */
	if ((result = tc_error_map(drm_context.first_init(&ftable), 0)) != TC_OK) {
		/* The EKB is put back before the table is closed, on this path as on
		 * the other. */
		ftable.ekb_p = ekb_data;
		ftable.ekb_size = ekb_size;
		line = __LINE__;
		goto free_lekb;
	}
	/* Put the EKB back. */
	ftable.ekb_p = ekb_data;
	ftable.ekb_size = ekb_size;
	/* Close everything, in the reverse order. */
	drm_fin(&drm_context);
	fin_drm_table(handle, &ftable);
	free(lekb_data);
	return TC_OK;

free_lekb:
	free(lekb_data);
fin_drm:
	drm_fin(&drm_context);
fin_table:
	ftable.flag = 0;
	fin_drm_table(handle, &ftable);

end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);

	return result;
}

/*
 * Installs the security files and the DRM files of the service of the usage right at default_ur_path.
 */
tc_result_t tc_setup_service_data_main(const char *default_ur_path)
{
	tc_result_t result = TC_OK;
	char sp_id[4];
	u_char *ur_data;
	int ur_size;
	int line;

	/* The usage right names the service. */
	if ((result = load_ur_data(default_ur_path, &ur_data, &ur_size)) != TC_OK) {
		/* Nothing has been loaded, so there is nothing to
		 * release. */
		line = __LINE__;
		goto end;
	}

	if ((result = get_service_id((char *)ur_data, ur_size, sp_id)) != TC_OK) {
		/* The usage right does not name a service; it is
		 * released. */
		line = __LINE__;
		goto error;
	}

	if ((result = save_security_files(sp_id)) != TC_OK) {
		line = __LINE__;
		goto error;
	}

	if ((result = calc_security_files((u_char *)sp_id, ur_data, ur_size)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	tc_free_data(ur_data);
	return TC_OK;

error:
	tc_free_data(ur_data);

end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);

	return result;
}

/* Installs the service data alone: tc_setup() with tc_setup_service_data_main() as its only
 * step. */
tc_result_t tc_setup_service_data(const char *default_ur_path)
{
	tc_result_t result;
	int line;

	/* Nothing to undo if the core does not start. */
	if ((result = tc_init()) != TC_OK) {
		line = __LINE__;
		goto end;
	}

	if (tc_icv_mkdir() != 0) {
		result = TC_ERR_FATAL;
		line = __LINE__;
		goto error;
	}
	if ((result = tc_setup_service_data_main(default_ur_path)) != TC_OK) {
		line = __LINE__;
		goto error;
	}

	if ((result = tc_fin()) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	return TC_OK;

error:
	tc_fin();

end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);

	return result;
}
