/*
 * The tracks of a Net MD recorder and their hash IDs (tc_netmd_get_info.c), and what it takes from the Net MD
 * library.
 */
#ifndef TC_NETMD_GET_INFO_H
#define TC_NETMD_GET_INFO_H

#include "tc_types.h"
#include "tc_pd.h"
#include "../nwwm/nwwmee/AVC.h"

/* The hash ID of a track of a Net MD disc. */
typedef unsigned char tc_netmd_hash_t[8];

tc_result_t tc_netmd_get_ntracks(tc_pd_t *pd, unsigned int *ntracks_p);
tc_result_t tc_netmd_get_hash(tc_pd_t *pd, int track, unsigned char *hash);
tc_result_t tc_netmd_get_hash_all(tc_pd_t *pd, unsigned int *ntracks_p, tc_netmd_hash_t **netmd_hashes_p);
tc_result_t tc_netmd_release_hash_all(tc_netmd_hash_t *netmd_hashes);

#endif /* TC_NETMD_GET_INFO_H */
