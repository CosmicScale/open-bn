/*
 * Installs the EKBs and the device SAL that come with the program: the EKBs are registered with the
 * licence compliance module, which builds the capability table, and everything is saved to the
 * security directory.
 */
#include <stdlib.h>
#include "tsalwrap.h"
#include "pdlcm.h"
#include "tc_error.h"
#include "tc_base_types.h"
#include "tc_icvman.h"
#include "tc_log.h"
#include <string.h>
#include "tc_internal.h"
#include "tc_setup.h"

/* The EKBs 0x00010001 and 0x00010002 and the SAL of the device, as shipped. */
const unsigned char tc_pd_ekb_00010001[] = {
#include "../../../../assets/modules/player/tcore/tc_pd_ekb_00010001.inc"
};
const unsigned char tc_pd_ekb_00010002[] = {
#include "../../../../assets/modules/player/tcore/tc_pd_ekb_00010002.inc"
};
const unsigned char tc_pd_device_sal[] = {
#include "../../../../assets/modules/player/tcore/tc_pd_device_sal.inc"
};

/*
 * The EKB numbers are the versions they are saved under. The capability table and its MAC are the
 * result of registering the EKBs one after the other in the buffers given to the licence
 * compliance module; both are saved once all the EKBs are in, and the EKBs themselves are saved as
 * they are. The device SAL is saved with them; the core also asks for it with
 * get_initial_device_sal().
 */

/* Returns the device SAL that comes with the program and its size. */
void get_initial_device_sal(const unsigned char **device_sal_p, size_t *device_sal_size)
{
	*device_sal_p = tc_pd_device_sal;
	*device_sal_size = sizeof(tc_pd_device_sal);
}

/*
 * Registers one EKB with the licence compliance module, which adds it to the capability table
 * (table, its size and its MAC, updated in place). Returns TC_OK or the mapped SAL error, which is
 * logged.
 */
static tc_result_t regist_ekb_data(unsigned char *table, int *table_size, u_char *table_mac,
    const unsigned char *ekb_data, int ekb_size)
{
	tc_result_t result;
	int line;

	if ((result = tc_error_map(lcm_regist_ekb(table, table_size, table_mac, ekb_data, ekb_size), 0)) != TC_OK) {
		/*
		 * The licence compliance module refused the EKB. Its error has been mapped to a
		 * result of the core, which is logged here with this line; the caller logs the step
		 * that failed.
		 */
		line = __LINE__;
		goto error;
	}
	return TC_OK;

error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);

	return result;
}

/*
 * Builds the capability table from the shipped EKBs and saves it with the EKBs and the device SAL.
 */
tc_result_t tc_setup_ekb_main(void)
{
	tc_result_t result = TC_OK;
	unsigned char table[512];
	unsigned char table_mac[8];
	size_t table_size;
	int line;

	/* An empty table, with its MAC. */
	if ((result = tc_error_map(lcm_init_cap_table(table, &table_size, table_mac), 0)) != TC_OK) {
		/*
		 * Nothing has been written yet.
		 */
		line = __LINE__;
		goto error;
	}

	/* The two EKBs, in the order of their versions. */
	if ((result = regist_ekb_data(table, (int *)&table_size, table_mac, (unsigned char *)tc_pd_ekb_00010001,
	         sizeof(tc_pd_ekb_00010001)))
	    != TC_OK) {
		/*
		 * regist_ekb_data() has logged the error already; this logs the step that failed.
		 */
		line = __LINE__;
		goto error;
	}

	if ((result = regist_ekb_data(table, (int *)&table_size, table_mac, (unsigned char *)tc_pd_ekb_00010002,
	         sizeof(tc_pd_ekb_00010002)))
	    != TC_OK) {
		/*
		 * The first EKB is in the table, but nothing has been saved yet.
		 */
		line = __LINE__;
		goto error;
	}

	/* Saved only if not there yet: the files of a security directory set up before are kept. */
	if ((result = save_ekb_file_first(0x00010001, tc_pd_ekb_00010001, sizeof(tc_pd_ekb_00010001))) != TC_OK) {
		/*
		 * The directory is not writable or the disk is full.
		 */
		line = __LINE__;
		goto error;
	}

	if ((result = save_ekb_file_first(0x00010002, tc_pd_ekb_00010002, sizeof(tc_pd_ekb_00010002))) != TC_OK) {
		/*
		 * Same as above.
		 */
		line = __LINE__;
		goto error;
	}

	if ((result = save_ekb_captbl_file_first(table, table_size)) != TC_OK) {
		/* Same as above. */
		line = __LINE__;
		goto error;
	}

	if ((result = save_ekb_captbl_mac_file_first(table_mac, sizeof(table_mac))) != TC_OK) {
		/* Same as above. */
		line = __LINE__;
		goto error;
	}

	if ((result = save_device_sal_file_first(tc_pd_device_sal, sizeof(tc_pd_device_sal))) != TC_OK) {
		/* Same as above; the EKBs, the table and its MAC saved before stay
		 * in place. */
		line = __LINE__;
		goto error;
	}
	return TC_OK;

error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);

	return result;
}

/* Installs the EKBs alone: tc_setup() with tc_setup_ekb_main() as its only step. */
tc_result_t tc_setup_ekb(void)
{
	tc_result_t result = TC_OK;
	int line;

	/*
	 * Nothing to undo if the core does not start. */
	if ((result = tc_init()) != TC_OK) {
		line = __LINE__;
		goto end;
	}

	if (tc_icv_mkdir() != 0) {
		result = TC_ERR_FATAL;
		line = __LINE__;
		goto error;
	}
	if ((result = tc_setup_ekb_main()) != TC_OK) {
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
