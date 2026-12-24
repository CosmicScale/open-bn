/*
 * The DNK (the device node key of a service) the DRM programs run with: it is loaded into the SAL for the service of
 * the DRM file table, and unloaded when a table of another service comes.
 */
#include <setjmp.h>
#include <string.h>

#include "modules/player/sal/libspp3/spp_sup.h"
#include "modules/player/tcore/tsalwrap.h"
#include "modules/player/tsalwrap/tsalwrap_common.h"
#include "modules/player/tcore/tsalwrap_drm.h"

/* The SP ID of the service whose DNK is loaded. */
static u_char sp_id[4];

/* Whether the DNK loaded is the one of the service of ftable. */
static inline tsalwrap_ret_code_t check_sp_id(drm_file_table_t *ftable)
{
	return memcmp(sp_id, ftable->sp_id, 3) == 0 ? TC_SUCCESS : TC_NG;
}

/* Unloads the DNK loaded. */
static inline tsalwrap_ret_code_t unload_dnk(void)
{
	u_char buf[32];
	int size;
	u_char *p;
	int err;

	p = buf;
	p = pack_integer(dnk_procnum, p);
	p = pack_integer(1, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	exec_bc(0, ocm_drm_ptr, ocm_drm_size, buf, p - buf, &size);
	dnk_procnum = 0;
	return TC_SUCCESS;
}

/* Loads the DNK of ftable. */
static inline tsalwrap_ret_code_t load_dnk(drm_file_table_t *ftable)
{
	u_char buf[32];
	ret_asn_t retv[1];
	int size;
	u_char *p;
	u_char *res;
	int err;

	p = buf;
	p = pack_pointer(ftable->dnk_p, ftable->dnk_size, p);
	p = pack_integer(0, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_drm_ptr, ocm_drm_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	dnk_procnum = read_ret_integer(&retv[0]);
	memcpy(sp_id, ftable->sp_id, 3);
	return TC_SUCCESS;
}

/* Makes sure the DNK of the service of ftable is the one loaded. */
tsalwrap_ret_code_t drm_dnk_check(drm_file_table_t *ftable)
{
	tsalwrap_ret_code_t ret;

	if (dnk_procnum > 0 && check_sp_id(ftable) != TC_SUCCESS) {
		if ((ret = unload_dnk()) != TC_SUCCESS) {
			return ret;
		}
	}
	if (dnk_procnum == 0) {
		if ((ret = load_dnk(ftable)) != TC_SUCCESS) {
			return ret;
		}
	}
	return TC_SUCCESS;
}
