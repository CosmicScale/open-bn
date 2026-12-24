/*
 * The check-out list of a service: loaded into DRMDataForLCM.enccont before a check-out or a check-in, with room
 * for the entry the LCM adds, and saved back with the update of the LCM.
 */
#include <sys/types.h>
#include <stdlib.h>
#include <string.h>

#include "tsalwrap.h"
#include "tc_types.h"
#include "tc_log.h"
#include "tc_error_map.h"
#include "tc_icvman.h"
#include "pdlcm.h"
#include "colist_man.h"

/* The room left after the check-out list for the LCM to grow it. */
#define ENCCONT_INCREMENT_SIZE 256

/* The size of the check-out list colist, from its header. */
#define COLIST_SIZE(colist) (((int *)(colist))[2])

/*
 * Opens the check-out list of the service of drm_data into *handle_p and loads it into drm_data->enccont. The
 * list is released with fin_co_list().
 */
tc_result_t get_co_list(DRMDataForLCM *drm_data, tc_icv_handle_t *handle_p)
{
	tc_icvman_result_t ret;
	int tmp_size;
	int load_size;
	u_char *tmp;

	if ((ret = open_colist(drm_data->drm_context.sp_id, handle_p)) != TC_ICVMAN_OK) {
		switch (ret) {
		case TC_ICVMAN_ERR_FILE_IO:
			write_log(TC_LOG_ERR, "%s() open_colist() tc_icvman_result_t = %d", __FUNCTION__, ret);
			return TC_ERR_SYSTEM_DATA;
		case TC_ICVMAN_ERR_OPEN_BUSY:
			write_log(TC_LOG_ERR, "%s() open_colist() tc_icvman_result_t = %d", __FUNCTION__, ret);
			return TC_ERR_FATAL;
		case TC_ICVMAN_ERR_OUT_OF_MEM:
			write_log(TC_LOG_ERR, "%s() open_colist() tc_icvman_result_t = %d", __FUNCTION__, ret);
			return TC_ERR_OUT_OF_MEM;
		default:
			return TC_ERR_FATAL;
		}
	}

	if (get_colist_size(*handle_p, &tmp_size) != TC_ICVMAN_OK) {
		write_log(TC_LOG_ERR, "%s() get_colist_size(&tmp_size) = %d", __FUNCTION__, tmp_size);
		close_colist(*handle_p);
		return TC_ERR_FATAL;
	}
	if ((tmp = malloc(tmp_size)) == NULL) {
		write_log(TC_LOG_ERR, "%s() malloc(tmp_size) failed", __FUNCTION__);
		close_colist(*handle_p);
		return TC_ERR_OUT_OF_MEM;
	}
	load_size = tmp_size;
	if ((ret = load_colist(*handle_p, tmp, &load_size)) != TC_ICVMAN_OK) {
		write_log(TC_LOG_ERR, "%s() load_colist() tc_icvman_result_t = %d", __FUNCTION__, ret);
		free(tmp);
		close_colist(*handle_p);
		return TC_ERR_SYSTEM_DATA;
	}
	if (tmp_size != load_size) {
		write_log(TC_LOG_ERR, "%s() load_colist() = file_size: %d load_size: %d", __FUNCTION__, tmp_size,
		    load_size);
		free(tmp);
		close_colist(*handle_p);
		return TC_ERR_FATAL;
	}
	drm_data->enccont_size = tmp_size;
	if ((drm_data->enccont = malloc(tmp_size + ENCCONT_INCREMENT_SIZE)) == NULL) {
		write_log(TC_LOG_ERR, "%s() malloc(tmp_size + ENCCONT_INCREMENT_SIZE) failed", __FUNCTION__);
		free(tmp);
		close_colist(*handle_p);
		return TC_ERR_OUT_OF_MEM;
	}
	memcpy(drm_data->enccont, tmp, tmp_size);
	free(tmp);
	return TC_OK;
}

/* Saves the check-out list of drm_data, as the LCM has updated it, to handle. */
tc_result_t set_co_list(DRMDataForLCM *drm_data, tc_icv_handle_t handle)
{
	tc_result_t result;
	tc_icvman_result_t ret;

	if ((result = tc_error_map(lcm_vmc_get_updated_colist(drm_data), "lcm_vmc_get_updated_colist()")) != TC_OK) {
		write_log(TC_LOG_ERR, "%s() lcm_vmc_get_update_colist() failed", __FUNCTION__);
		return result;
	}
	if ((ret = save_colist(handle, drm_data->enccont, COLIST_SIZE(drm_data->enccont))) != TC_ICVMAN_OK) {
		write_log(TC_LOG_ERR, "%s() failed. save_colist() = %d", __FUNCTION__, ret);
		switch (ret) {
		case TC_ICVMAN_ERR_ICV:
			return TC_ERR_SYSTEM_DATA;
		case TC_ICVMAN_ERR_FILE_IO:
			return TC_ERR_SYSTEM_DATA;
		case TC_ICVMAN_ERR_OUT_OF_MEM:
			return TC_ERR_OUT_OF_MEM;
		default:
			return TC_ERR_SYSTEM_DATA;
		}
	}
	return TC_OK;
}

/* Releases the check-out list get_co_list() loaded and closes handle. */
tc_result_t fin_co_list(DRMDataForLCM *drm_data, tc_icv_handle_t handle)
{
	tc_icvman_result_t ret;

	if (drm_data->enccont != NULL) {
		free(drm_data->enccont);
		drm_data->enccont = NULL;
		if ((ret = close_colist(handle)) != TC_ICVMAN_OK) {
			goto error;
		}
	}
	return TC_OK;

error:
	write_log(TC_LOG_ERR, "%s() failed. close_colist() = %d", __FUNCTION__, ret);
	return TC_ERR_SYSTEM_DATA;
}
