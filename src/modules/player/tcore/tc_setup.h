/*
 * First-time setup of the OpenMG core (tc_setup.c, tc_setup_ekb.c, tc_setup_service_data.c).
 */
#ifndef TC_SETUP_H
#define TC_SETUP_H

#include <sys/types.h>

#include "tc_error.h"

tc_result_t tc_setup(const char *default_ur_path);
tc_result_t tc_setup_ekb(void);
tc_result_t tc_setup_ekb_main(void);
tc_result_t tc_setup_service_data(const char *default_ur_path);
tc_result_t tc_setup_service_data_main(const char *default_ur_path);
void get_initial_device_sal(const unsigned char **device_sal_p, size_t *device_sal_size);

/* The setup runs with the core initialized (tc_init.c). */
tc_result_t tc_init(void);
tc_result_t tc_fin(void);

#endif /* TC_SETUP_H */
