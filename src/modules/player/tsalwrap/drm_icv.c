/*
 * The ICV SAL: the integrity check values of the files of the ICV manager, made and verified by the ICV program of
 * the OCM built into the module.
 */
#include <setjmp.h>
#include <string.h>

#include "modules/player/sal/libspp3/spp_sup.h"
#include "modules/player/tcore/tsalwrap.h"
#include "modules/player/tsalwrap/tsalwrap_common.h"
#include "modules/player/tcore/tc_ocmloader.h"

/* The OCM of the ICV program. */
u_char *ocm_icv_ptr = NULL;
size_t ocm_icv_size = 0;

/* Gets the OCM of the ICV program; ocm and ocm_size are not used. */
tsalwrap_ret_code_t drm_icv_init(u_char *ocm, size_t ocm_size)
{
	if (get_ocm_info(OCM_ID_DRM_ICV, &ocm_icv_ptr, &ocm_icv_size) != 1) {
		return TC_NG;
	}
	return TC_SUCCESS;
}

tsalwrap_ret_code_t drm_icv_fin(void)
{
	return TC_SUCCESS;
}

/* Makes the ICV of the data_size bytes at data, for the file type, into icv; its size goes to *icv_size. */
tsalwrap_ret_code_t drm_icv_make(u_char *data, int data_size, int type, u_char *icv, int *icv_size)
{
	u_char buf[48];
	ret_asn_t retv[1];
	int size;
	u_char *p;
	u_char *res;
	int err;

	p = pack_pointer(data, data_size, buf);
	p = pack_integer(type, p);
	p = pack_integer(0, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_icv_ptr, ocm_icv_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 1);
	memcpy(icv, retv[0].data, retv[0].len);
	*icv_size = retv[0].len;
	return TC_SUCCESS;
}

/* Verifies the ICV of the data_size bytes at data, for the file type; the data it protects goes to icv, its size to
 * *icv_size. Returns TC_NG if the ICV does not match. */
tsalwrap_ret_code_t drm_icv_verify(u_char *data, int data_size, int type, u_char *icv, int *icv_size)
{
	u_char buf[48];
	ret_asn_t retv[2];
	int size;
	u_char *p;
	u_char *res;
	int err;

	p = pack_pointer(data, data_size, buf);
	p = pack_integer(type, p);
	p = pack_integer(1, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_icv_ptr, ocm_icv_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 2);
	if (read_ret_integer(&retv[0]) != 0) {
		memcpy(icv, retv[1].data, retv[1].len);
		*icv_size = retv[1].len;
		return TC_SUCCESS;
	}
	return TC_NG;
}
