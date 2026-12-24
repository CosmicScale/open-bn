/*
 * The renderer SAL: decryption of the blocks of an MQT track into PCM data (through the ATRAC3 decoder of the
 * SAL), into MP4 data or, for the fringe data, as they are; with the content key of a DRM session.
 */
#include <setjmp.h>
#include <string.h>

#include "modules/player/sal/libspp3/spp_sup.h"
#include "modules/player/tcore/tsalwrap.h"
#include "modules/player/tsalwrap/tsalwrap_common.h"

/* The OCM of the renderer programs. */
static u_char *ocm_rend_ptr = NULL;
static size_t ocm_rend_size = 0;

/* Keeps the OCM of the renderer programs. */
tsalwrap_ret_code_t rend_init(u_char *ocm, size_t ocm_size)
{
	ocm_rend_ptr = ocm;
	ocm_rend_size = ocm_size;
	return TC_SUCCESS;
}

tsalwrap_ret_code_t rend_fin(void)
{
	return TC_SUCCESS;
}

/* Opens an ATRAC3 decoder for at3_bitrate and at3_mode into *decoder_p. */
tsalwrap_ret_code_t rend_mqt2pcm_init(int at3_bitrate, int at3_mode, void **decoder_p)
{
	u_char buf[32];
	int size;
	u_char *p;
	u_char *res;
	int err;

	p = pack_integer(at3_bitrate, buf);
	p = pack_integer(at3_mode, p);
	p = pack_integer(0, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_rend_ptr, ocm_rend_size, buf, p - buf, &size);
	*decoder_p = (void *)sal_decode_int(res, size);
	return TC_SUCCESS;
}

/*
 * Decrypts and decodes the in_size bytes at in into out, of *out_size_p bytes, with decoder; the size of the PCM data
 * goes to *out_size_p. iv is the IV of the block, valid if *iv_valid_p: the last 8 bytes of in become the IV of
 * the next block.
 */
tsalwrap_ret_code_t rend_mqt2pcm_conv_blk(u_char *out, unsigned int *out_size_p, u_char *in, unsigned int in_size,
    void *decoder, u_char *iv, int *iv_valid_p, drm_session_t *session)
{
	u_char buf[80];
	ret_asn_t retv[1];
	u_char next_iv[8];
	int size;
	u_char *p;
	u_char *res;
	tsalwrap_ret_code_t ret;
	int err;

	memcpy(next_iv, in + in_size - 8, 8);
	p = pack_pointer(out, *out_size_p, buf);
	p = pack_pointer(in, in_size, p);
	p = pack_integer((int)decoder, p);
	p = pack_pointer(iv, *iv_valid_p ? 8 : 0, p);
	p = pack_pointer(session->enc_data, session->enc_size, p);
	p = pack_pointer(session->seed_domain, 8, p);
	p = pack_pointer(session->seed_sp, 8, p);
	p = pack_integer(1, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_rend_ptr, ocm_rend_size, buf, p - buf, &size);
	ret = read_ret_asn_ex(res, retv, 1, &salerrno);
	if (ret != TC_SUCCESS) {
		return ret;
	}
	memcpy(iv, next_iv, 8);
	(*iv_valid_p)++;
	*out_size_p = read_ret_integer(&retv[0]);
	return TC_SUCCESS;
}

/* Decrypts the size bytes at data into MP4 data, in place. */
tsalwrap_ret_code_t rend_mqt2mp4_conv_blk(u_char *data, int size, drm_session_t *session)
{
	u_char buf[64];
	int res_size;
	u_char *p;
	int err;

	p = pack_pointer(data, size, buf);
	p = pack_pointer(session->enc_data, session->enc_size, p);
	p = pack_pointer(session->seed_domain, 8, p);
	p = pack_pointer(session->seed_sp, 8, p);
	p = pack_integer(2, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	exec_bc(0, ocm_rend_ptr, ocm_rend_size, buf, p - buf, &res_size);
	return TC_SUCCESS;
}

/* Closes the ATRAC3 decoder. */
tsalwrap_ret_code_t rend_mqt2pcm_fin(void *decoder)
{
	u_char buf[32];
	int size;
	u_char *p;
	int err;

	p = pack_integer((int)decoder, buf);
	p = pack_integer(3, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	exec_bc(0, ocm_rend_ptr, ocm_rend_size, buf, p - buf, &size);
	return TC_SUCCESS;
}

/* Decrypts the in_size bytes of fringe data at in into out, of *out_size_p bytes, with the IV iv; the size of the
 * data goes to *out_size_p. */
tsalwrap_ret_code_t rend_fringe_conv_blk(u_char *out, unsigned int *out_size_p, u_char *in, unsigned int in_size,
    u_char *iv, drm_session_t *session)
{
	u_char buf[80];
	ret_asn_t retv[1];
	int size;
	u_char *p;
	u_char *res;
	tsalwrap_ret_code_t ret;
	int err;

	p = pack_pointer(out, *out_size_p, buf);
	p = pack_pointer(in, in_size, p);
	p = pack_pointer(iv, 8, p);
	p = pack_pointer(session->enc_data, session->enc_size, p);
	p = pack_pointer(session->seed_domain, 8, p);
	p = pack_pointer(session->seed_sp, 8, p);
	p = pack_integer(4, p);
	if ((err = setjmp(error_env)) != 0) {
		return err;
	}
	res = exec_bc(0, ocm_rend_ptr, ocm_rend_size, buf, p - buf, &size);
	ret = read_ret_asn_ex(res, retv, 1, &salerrno);
	if (ret != TC_SUCCESS) {
		return ret;
	}
	*out_size_p = read_ret_integer(&retv[0]);
	return TC_SUCCESS;
}
