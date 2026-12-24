/*
 * The usage status of a usage right: queried from the SAL, and searched for the counts of a content.
 */
#include "tc_types.h"
#include <sys/types.h>
#include "tsalwrap.h"
#include "ri_elm.h"
#include "tc_log.h"
#include "tc_icvman.h"
#include "tc_mqt.h"
#include <string.h>
#include "tc_internal.h"
#include "tc_init_drm_table_wrapper.h"
#include <stdlib.h>
#include <stdio.h>

#define DRM_TABLE_QUERY_FLAGS 0x9D /* the files of the DRM file table the query needs */

/*
 * Queries the SAL of the service service_id for the usage status of the usage right ur_data
 * (ur_size bytes). On success *status_p is a buffer the caller frees, and *status_size_p the size of
 * the usage status in it.
 *
 * Returns TC_OK, TC_ERR_OUT_OF_MEM, TC_ERR_SYSTEM_DATA if the DRM file table cannot be closed, or
 * the mapped error of the SAL; every failure is logged with its line, and leaves nothing to free.
 *
 * The DRM context and the DRM file table of the service are opened for the query only.
 */
tc_result_t ri_query_status(char *service_id, char *ur_data, size_t ur_size, status_output_t **status_p,
    size_t *status_size_p)
{
	drm_context_t drm_context;
	drm_file_table_t ftable;
	tc_result_t ret;
	tc_drm_table_handle_t handle;

	/*
	 * Every step that fails releases what the steps before it obtained, in the reverse
	 * order: the buffer of the usage status, the DRM file table, the DRM context.
	 *
	 * The DRM context of the service comes first: the SAL computes the usage status in it.
	 */

	ret = drm_init((u_char *)service_id, &drm_context);
	ret = tc_error_map(ret, "drm_init");
	if (ret != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	/* The table of the files the query reads. */
	ftable.flag = DRM_TABLE_QUERY_FLAGS;

	memcpy(ftable.sp_id, service_id, 3);
	ftable.uright_p = (u_char *)ur_data;
	ftable.uright_size = ur_size;

	/* Read them. */
	ret = tc_init_drm_table_wrap(&ftable, &handle, 1);
	if (ret != TC_OK) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	/* The usage status is at most as large as the file it is kept in. */
	*status_p = malloc(ftable.ustat_size);
	if (*status_p == NULL) {
		fin_drm_table(handle, &ftable);
		drm_fin(&drm_context);

		/* Nothing else to release. */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_OUT_OF_MEM, __LINE__);
		return TC_ERR_OUT_OF_MEM;
	}

	ret = drm_context.get_ustat(NULL, *status_p, status_size_p, &ftable);
	ret = tc_error_map(ret, "get_ustat");
	if (ret != TC_OK) {
		free(*status_p);
		fin_drm_table(handle, &ftable);
		drm_fin(&drm_context);

		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	/* Close the table and the context; their failures are failures of the query. */
	ret = fin_drm_table(handle, &ftable);
	if (ret != TC_OK) {
		/*
		 * The context is still open.
		 */
		free(*status_p);
		drm_fin(&drm_context);

		/* The table may have been left half written. */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_SYSTEM_DATA, __LINE__);
		return TC_ERR_SYSTEM_DATA;
	}

	ret = drm_fin(&drm_context);
	ret = tc_error_map(ret, "drm_fin");
	if (ret != TC_OK) {
		free(*status_p);
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	/*
	 * *status_p holds the usage status, which the caller searches and frees.
	 */

	return TC_OK;
}

#define PARAM_PLAY_COUNT 0x756d7063     /* the native mark parameter that counts the plays ('umpc') */
#define PARAM_CHECKOUT_COUNT 0x756d6363 /* and the one that counts the checkouts ('umcc') */
/* Subtracts from *right_status the counts of content_id in *status_p; TC_FALSE if one is malformed. */
tc_bool_t ri_extract_status_info(const status_output_t *status_p, const void *content_id,
    tc_right_status_t *right_status)
{
	native_mark_t *mark_p;
	int numofmark;
	rule_param_t *param_p;
	int numofparam;
	u_int id;
	int i;
	int j;

	/* An empty usage status: nothing has been
	 * used. */
	if (status_p->numofustat == 0)
		return TC_TRUE;

	/*
	 * The native marks of the first usage status, one per content.
	 */
	mark_p = (native_mark_t *)(status_p->data[0].data + status_p->data[0].mk_offset);

	numofmark = status_p->data[0].numofmark;

	/* Find the mark of the content. */
	for (i = 0; i < numofmark; i++) {
		/*
		 * The marks have variable lengths: the next one follows the parameters of the
		 * current one.
		 */
		if (memcmp(content_id, mark_p->contentid, sizeof(mark_p->contentid)) != 0) {
			mark_p = (native_mark_t *)((char *)mark_p + sizeof(native_mark_t) + mark_p->size);

			/* Another content. */
		} else {
			/*
			 * Its parameters, also of variable lengths.
			 */
			numofparam = mark_p->numofid;
			param_p = (rule_param_t *)mark_p->data;

			for (j = 0; j < numofparam; j++) {
				/* The ID is stored big-endian. */
				id = (((u_char *)&param_p->id)[0] << 24) | (((u_char *)&param_p->id)[1] << 16)
				    | (((u_char *)&param_p->id)[2] << 8) | ((u_char *)&param_p->id)[3];
				switch (id) {
				case PARAM_PLAY_COUNT:
					if (param_p->saltype != 1 || param_p->size != 4) {
						/*
						 * A count is a 4-byte integer: the usage status is
						 * corrupt.
						 *
						 *
						 */
						write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
						    /* the line of the failing check */
						    __LINE__);
						return TC_FALSE;
					}
					if (right_status->play_remaining_times != 0x7fffffff)
						right_status->play_remaining_times -= param_p->data.value;
					break;

				case PARAM_CHECKOUT_COUNT:
					if (param_p->saltype != 1 || param_p->size != 4) {
						/*
						 * A count is a 4-byte integer: the usage status is
						 * corrupt.
						 *
						 *
						 */
						write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
						    /* the line of the failing check */
						    __LINE__);
						return TC_FALSE;
					}
					if (right_status->checkout_remaining_times != 0x7fffffff)
						right_status->checkout_remaining_times -= param_p->data.value;
					break;
				}

				param_p = (rule_param_t *)((char *)param_p + 12 + param_p->size);
			}

			/*
			 * Only one mark per content.
			 */
			return TC_TRUE;
		}
	}
	return TC_TRUE; /* the content has not been used yet */
}
