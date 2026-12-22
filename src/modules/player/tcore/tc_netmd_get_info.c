/*
 * The tracks of a Net MD recorder and their hash IDs. Reading a hash ID needs an authentication with the
 * recorder, which is ended on every path once it has started.
 */
#include <stdlib.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_netmd_get_info.h"

/* Sets *ntracks_p to the number of tracks on the disc of the Net MD recorder pd. Returns TC_OK, or TC_ERR_DEVICE_IO. */
tc_result_t tc_netmd_get_ntracks(tc_pd_t *pd, unsigned int *ntracks_p)
{
	int ntracks;

	ntracks = NetMDFileCount(pd->fd);
	if (ntracks < 0) {
		write_log(TC_LOG_ERR, "%s() failed, Error NetMDFileCount()", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	*ntracks_p = ntracks;
	return TC_OK;
}

/*
 * Copies the hash ID of the track track (from 1) of the Net MD recorder pd into hash. Returns TC_OK, or
 * TC_ERR_DEVICE_IO; a failure to end the authentication is only logged.
 */
tc_result_t tc_netmd_get_hash(tc_pd_t *pd, int track, unsigned char *hash)
{
	int fd;

	fd = pd->fd;
	if (!NetMDSendRecv(fd, NETMD_AUTHENTICATION_START, NULL, 0, 0, 0)) {
		write_log(TC_LOG_ERR, "%s() NetMDSendRecv(AUTHENTICATION_START) is failed", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	if (!NetMDGetHashID(fd, track, hash)) {
		write_log(TC_LOG_ERR, "%s() NetMDGetHashId() is failed", __FUNCTION__);
		NetMDSendRecv(fd, NETMD_AUTHENTICATION_END, NULL, 0, 0, 0);
		return TC_ERR_DEVICE_IO;
	}
	if (!NetMDSendRecv(fd, NETMD_AUTHENTICATION_END, NULL, 0, 0, 0)) {
		write_log(TC_LOG_ERR, "%s() NetMDSendRecv(AUTHENTICATION_END) is failed", __FUNCTION__);
		NetMDSendRecv(fd, NETMD_AUTHENTICATION_END, NULL, 0, 0, 0);
	}
	return TC_OK;
}

/*
 * Sets *ntracks_p to the number of tracks of the Net MD recorder pd and *netmd_hashes_p to a new array with their
 * hash IDs (NULL for no tracks), to be freed with tc_netmd_release_hash_all(). Returns TC_OK, or TC_ERR_DEVICE_IO
 * or TC_ERR_OUT_OF_MEM; a failure to end the authentication is only logged.
 */
tc_result_t tc_netmd_get_hash_all(tc_pd_t *pd, unsigned int *ntracks_p, tc_netmd_hash_t **netmd_hashes_p)
{
	int fd;
	int ntracks;
	unsigned int i;
	tc_netmd_hash_t *hash;

	fd = pd->fd;
	ntracks = NetMDFileCount(fd);
	if (ntracks < 0) {
		write_log(TC_LOG_ERR, "%s() NetMDFileCount() failed", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	*ntracks_p = ntracks;
	if (ntracks == 0) {
		*netmd_hashes_p = NULL;
		return TC_OK;
	}

	*netmd_hashes_p = malloc(ntracks * sizeof(tc_netmd_hash_t));
	if (*netmd_hashes_p == NULL) {
		write_log(TC_LOG_ERR, "%s() Error malloc (*netmd_hashes_p).", __FUNCTION__);
		return TC_ERR_OUT_OF_MEM;
	}

	if (!NetMDSendRecv(fd, NETMD_AUTHENTICATION_START, NULL, 0, 0, 0)) {
		write_log(TC_LOG_ERR, "%s() NetMDSendRecv(AUTHENTICATION_START) is failed", __FUNCTION__);
		free(*netmd_hashes_p);
		return TC_ERR_DEVICE_IO;
	}
	for (i = 1, hash = *netmd_hashes_p; i <= *ntracks_p; i++, hash++) {
		write_log(TC_LOG_DEBUG, "%d", i);
		if (!NetMDGetHashID(fd, i, *hash)) {
			write_log(TC_LOG_ERR, "%s() failed. NetMDGetHashId() is failed...", __FUNCTION__);
			free(*netmd_hashes_p);
			NetMDSendRecv(fd, NETMD_AUTHENTICATION_END, NULL, 0, 0, 0);
			return TC_ERR_DEVICE_IO;
		}
	}
	if (!NetMDSendRecv(fd, NETMD_AUTHENTICATION_END, NULL, 0, 0, 0)) {
		write_log(TC_LOG_ERR, "%s() NetMDSendRecv(AUTHENTICATION_END) is failed", __FUNCTION__);
		NetMDSendRecv(fd, NETMD_AUTHENTICATION_END, NULL, 0, 0, 0);
	}
	return TC_OK;
}

/* Frees the hash IDs netmd_hashes that tc_netmd_get_hash_all() gave. */
tc_result_t tc_netmd_release_hash_all(tc_netmd_hash_t *netmd_hashes)
{
	free(netmd_hashes);
	return TC_OK;
}
