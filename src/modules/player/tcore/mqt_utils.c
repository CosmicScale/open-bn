/*
 * The security information of an MQT file and the check of a track for the portable devices. The security
 * information is a sequence of blocks, each with its big-endian size first: the first is padded to 4 bytes, the
 * third is the EKB ("ekb" blocks have an 8-byte header).
 */
#include <sys/types.h>
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_mqt.h"
#include "tc_ekb_utils.h"
#include "mqt_utils.h"

/* The big-endian 32-bit value at p. */
#define tc_get_uint32(p) (((p)[0] << 24) | ((p)[1] << 16) | ((p)[2] << 8) | (p)[3])

/* size rounded up to a multiple of 4. */
#define ROUNDUP4(size) (((u_int)(size) + 3) / 4 * 4)

/* The size of the header of an EKB block: its size and its type. */
#define EKB_BLOCK_HEADER_SIZE 8

/* The type of the local EKB block. */
#define LOCAL_EKB_BLOCK_TYPE 0x656b626c /* "ekbl" */

static void tc_set_uint32(u_int val, u_char *p);

/*
 * Copies the security information in_secinfo (in_secinfo_size bytes) to out_secinfo, with its EKB converted to
 * the local EKB of the usage right ur_data, and sets *out_secinfo_size to the size of the copy.
 */
tc_result_t tc_convert_secinfo(u_char *in_secinfo, int in_secinfo_size, u_char *out_secinfo, int *out_secinfo_size,
    u_char *ur_data, int ur_size)
{
	u_char lekb[8192];
	int lekb_size = sizeof(lekb);
	u_char *in;
	u_char *out;
	u_int size;
	tc_result_t result;

	size = ROUNDUP4(tc_get_uint32(in_secinfo));
	memmove(out_secinfo, in_secinfo, size);
	in = in_secinfo + size;
	out = out_secinfo + size;

	size = tc_get_uint32(in);
	memmove(out, in, size);
	in += size;
	out += size;

	size = tc_get_uint32(in);
	if ((result = tc_convert_ekb_to_localekb(in + EKB_BLOCK_HEADER_SIZE, size - EKB_BLOCK_HEADER_SIZE, lekb,
	         &lekb_size, ur_data, ur_size))
	    != TC_OK) {
		write_log(TC_LOG_ERR, "%s() tc_convert_ekb_to_localekb() tc_result_t = %d", __FUNCTION__, result);
		return result;
	}
	tc_set_uint32(lekb_size + EKB_BLOCK_HEADER_SIZE, out);
	out += 4;
	in += size;
	tc_set_uint32(LOCAL_EKB_BLOCK_TYPE, out);
	out += 4;
	memmove(out, lekb, lekb_size);
	out += ROUNDUP4(lekb_size);

	size = in_secinfo_size - (in - in_secinfo);
	memmove(out, in, size);
	in += size;
	out += size;

	if (in - in_secinfo != in_secinfo_size) {
		write_log(TC_LOG_ERR, "%s() invalid in_secinfo_size", __FUNCTION__);
		return TC_ERR_MQT_CORRUPT;
	}
	*out_secinfo_size = out - out_secinfo;
	return TC_OK;
}

/* Copies the EKB of the security information secinfo to ekb and sets *ekb_size to its size. */
void tc_get_mqt_ekb(u_char *secinfo, int secinfo_size, u_char *ekb, int *ekb_size)
{
	u_char *p = secinfo;
	u_int size;

	p += ROUNDUP4(tc_get_uint32(p));
	size = tc_get_uint32(p);
	p += size;
	size = tc_get_uint32(p);
	memcpy(ekb, p + EKB_BLOCK_HEADER_SIZE, size - EKB_BLOCK_HEADER_SIZE);
	*ekb_size = size - EKB_BLOCK_HEADER_SIZE;
}

/* Writes val at p as a big-endian 32-bit value. */
static void tc_set_uint32(u_int val, u_char *p)
{
	p[0] = val >> 24;
	p[1] = val >> 16;
	p[2] = val >> 8;
	p[3] = val;
}

/* Returns TC_OK if the track track_no of mqt_context is an ATRAC3 audio track, the only kind a device takes. */
tc_result_t check_mqt(tc_mqt_context_t mqt_context, unsigned int track_no)
{
	if (mqt_context->mqt_info.track_info_p[track_no].media_data != TC_TRACK_MEDIA_DATA_AUDIO) {
		write_log(TC_LOG_ERR, "%s() This track is unknown media data", __FUNCTION__);
		return TC_ERR_MQT_TRACK_MEDIA_DATA_UNKNOWN;
	}
	if (mqt_context->mqt_info.track_info_p[track_no].codec != TC_TRACK_CODEC_AT3) {
		write_log(TC_LOG_ERR, "%s() This track is unknown codec", __FUNCTION__);
		return TC_ERR_MQT_TRACK_CODEC_UNKNOWN;
	}
	return TC_OK;
}
