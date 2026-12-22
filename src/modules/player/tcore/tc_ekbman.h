/*
 * The EKBs of the core (tc_ekbman.c): their versions, the saved EKB of each version, its registration in the
 * capability table and the local EKB of a leaf.
 */
#ifndef TC_EKBMAN_H
#define TC_EKBMAN_H

#include <sys/types.h>

#include "tc_types.h"
#include "tc_misc.h"

u_int tc_ekb_get_local_ekb_version(u_char *lekb);
u_int tc_ekb_get_msa_ekb_version(u_char *ekb);
tc_bool_t tc_ekb_isExist(u_int ekb_version);
tc_result_t tc_ekb_getNewestVersion(u_char cap1, u_char cap2, u_int *version_p);
tc_result_t tc_ekb_getImage(u_int ekb_version, unsigned char *ekb, size_t *size);
tc_result_t tc_ekb_getLocalImage(u_int ekb_version, char *leaf_id, u_char *lekb, int *lekb_size);
tc_result_t tc_ekb_setImage(unsigned char *ekb, int ekb_size);
tc_result_t tc_ekb_setImageWithVersion(u_int ekb_version, unsigned char *ekb, int ekb_size);

#endif /* TC_EKBMAN_H */
