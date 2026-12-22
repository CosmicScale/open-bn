/*
 * The ripper SAL: encoding of PCM data into the encrypted ATRAC3 blocks of an MQT track (through the ATRAC3 encoder
 * and the watermark detector of the SAL), with the content key of a DRM session.
 */
#include <setjmp.h>
#include <string.h>

#include "modules/player/sal/libspp3/spp_sup.h"
#include "modules/player/tcore/tsalwrap.h"
#include "modules/player/tsalwrap/tsalwrap_common.h"

/* The OCM of the ripper programs. */
static u_char *ocm_rip_ptr = NULL;
static size_t ocm_rip_size = 0;

/* Keeps the OCM of the ripper programs. */
tsalwrap_ret_code_t rip_init(u_char *ocm, size_t ocm_size)
{
	ocm_rip_ptr = ocm;
	ocm_rip_size = ocm_size;
	return TC_SUCCESS;
}

tsalwrap_ret_code_t rip_fin(void)
{
	return TC_SUCCESS;
}

/* Opens an ATRAC3 encoder of quality for a track of track_size bytes into *encoder_id_p, its watermark detector
 * into *wm_id_p. */
tsalwrap_ret_code_t rip_pcm2mqt_init(int track_size, int quality, int *encoder_id_p, int *wm_id_p)
{
	u_char buf[32];
	ret_asn_t retv[2];
	int size;
	u_char *p;
	u_char *res;
	tsalwrap_ret_code_t ret;
	int err;

	p = pack_integer(track_size, buf);
	p = pack_integer(quality, p);
	p = pack_integer(0, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_rip_ptr, ocm_rip_size, buf, p - buf, &size);
	ret = read_ret_asn_ex(res, retv, 2, &salerrno);
	if (ret != TC_SUCCESS) {
		return ret;
	}
	*wm_id_p = read_ret_integer(&retv[0]);
	*encoder_id_p = read_ret_integer(&retv[1]);
	return TC_SUCCESS;
}

/*
 * Encodes and encrypts the size bytes of PCM data at buf into enc_buf, of *enc_size_p bytes; the size of the block
 * goes to *enc_size_p. blk_data is the IV of the block, valid if *blk_count_p: the last 8 bytes of the block
 * become the IV of the next one. is_last is set for the last block of the track.
 */
tsalwrap_ret_code_t rip_pcm2mqt_conv_blk(u_char *buf, int size, u_char *enc_buf, int *enc_size_p, int encoder_id,
    int wm_id, drm_session_t *session, u_char *blk_data, int *blk_count_p, int is_last)
{
	u_char pbuf[96];
	ret_asn_t retv[1];
	int res_size;
	u_char *p;
	u_char *res;
	tsalwrap_ret_code_t ret;
	int err;

	p = pack_pointer(enc_buf, *enc_size_p, pbuf);
	p = pack_pointer(blk_data, *blk_count_p ? 8 : 0, p);
	p = pack_pointer(session->enc_data, session->enc_size, p);
	p = pack_pointer(session->seed_domain, 8, p);
	p = pack_pointer(session->seed_sp, 8, p);
	p = pack_pointer(buf, size, p);
	p = pack_integer(is_last, p);
	p = pack_integer(encoder_id, p);
	p = pack_integer(wm_id, p);
	p = pack_integer(2, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_rip_ptr, ocm_rip_size, pbuf, p - pbuf, &res_size);
	ret = read_ret_asn_ex(res, retv, 1, &salerrno);
	if (ret != TC_SUCCESS) {
		return ret;
	}
	*enc_size_p = read_ret_integer(&retv[0]);
	(*blk_count_p)++;
	memcpy(blk_data, enc_buf + *enc_size_p - 8, 8);
	return TC_SUCCESS;
}

/*
 * Reads back the content attributes of the track ripped with session: catb (*catb_size_p bytes, its size goes
 * there too), the encrypted content key eck and the IV iv, with their sizes; the content key of session is
 * replaced.
 */
tsalwrap_ret_code_t rip_get_content_attr(drm_session_t *session, u_char *catb, u_int32_t *catb_size_p, u_char *eck,
    int *eck_size_p, u_char *iv, int *iv_size_p)
{
	u_char buf[64];
	ret_asn_t retv[4];
	int size;
	u_char *p;
	u_char *res;
	int err;

	p = pack_pointer(catb, *catb_size_p, buf);
	p = pack_pointer(session->enc_data, session->enc_size, p);
	p = pack_pointer(session->seed_domain, 8, p);
	p = pack_pointer(session->seed_sp, 8, p);
	p = pack_integer(3, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_rip_ptr, ocm_rip_size, buf, p - buf, &size);
	read_ret_asn(res, retv, 4);
	memcpy(iv, retv[0].data, retv[0].len);
	memcpy(eck, retv[1].data, retv[1].len);
	memcpy(catb, retv[2].data, retv[2].len);
	memcpy(session->enc_data, retv[3].data, retv[3].len);
	*iv_size_p = retv[0].len;
	*eck_size_p = retv[1].len;
	*catb_size_p = retv[2].len;
	session->enc_size = retv[3].len;
	return TC_SUCCESS;
}

/* Closes the watermark detector wm_id and the ATRAC3 encoder encoder_id. */
tsalwrap_ret_code_t rip_pcm2mqt_fin(int wm_id, int encoder_id)
{
	u_char buf[32];
	int size;
	u_char *p;
	u_char *res;
	int status;
	int err;

	p = pack_integer(wm_id, buf);
	p = pack_integer(encoder_id, p);
	p = pack_integer(1, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_rip_ptr, ocm_rip_size, buf, p - buf, &size);
	status = sal_decode_int(res, size);
	if (status != 1) {
		salerrno = status;
		return TC_ERR_SAL;
	}
	return TC_SUCCESS;
}

/* Restarts the watermark detector *wm_id_p for a new track of track_size bytes; its new ID goes to *wm_id_p. */
tsalwrap_ret_code_t rip_wm_reinit(int track_size, int quality, int *wm_id_p)
{
	u_char buf[48];
	ret_asn_t retv[1];
	int size;
	u_char *p;
	u_char *res;
	tsalwrap_ret_code_t ret;
	int err;

	p = pack_integer(quality, buf);
	p = pack_integer(track_size, p);
	p = pack_integer(*wm_id_p, p);
	p = pack_integer(4, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_rip_ptr, ocm_rip_size, buf, p - buf, &size);
	ret = read_ret_asn_ex(res, retv, 1, &salerrno);
	if (ret != TC_SUCCESS) {
		return ret;
	}
	*wm_id_p = read_ret_integer(&retv[0]);
	return TC_SUCCESS;
}
