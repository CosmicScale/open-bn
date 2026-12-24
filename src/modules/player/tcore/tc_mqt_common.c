/*
 * The sample description of the ATRAC3 track of a new MQT file: format, bitrate, protection scheme and the keys,
 * certificate and signature of the protection.
 */
#include <sys/types.h>
#include <stdlib.h>
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_mqt_common.h"

/* The size n rounded up to a multiple of 4 bytes. */
#define ALIGN4(n) (((n) + 3) / 4 * 4)

/* The size of the header a data atom adds to its entry. */
#define MQT_STSD_ATOM_HEADER_SIZE 16
/* The type of the certificate and signature atoms, as its bytes. */
#define MQT_STSD_ATOM_TYPE "\x10\x80\0\0\0\0\0\0"

/* The protection scheme of the track. */
#define MQT_SCHEME_TSCM 0x7473636d /* "tscm" */

/* The ATRAC3 mode of a bitrate in the sample description. */
#define MQT_AT3_MODE_LOW 1
#define MQT_AT3_MODE_HIGH 3

/* Sets *at3_mode_p to the ATRAC3 mode of bitrate, a tc_at3_bitrate_t; leaves it unchanged for an unknown one. */
static void mqt_set_at3_mode(int bitrate, u_char *at3_mode_p)
{
	switch (bitrate) {
	case TC_AT3_BITRATE_33K:
	case TC_AT3_BITRATE_47K:
	case TC_AT3_BITRATE_66K:
	case TC_AT3_BITRATE_94K:
		*at3_mode_p = MQT_AT3_MODE_LOW;
		break;
	case TC_AT3_BITRATE_105K:
	case TC_AT3_BITRATE_132K:
	case TC_AT3_BITRATE_146K:
	case TC_AT3_BITRATE_176K:
		*at3_mode_p = MQT_AT3_MODE_HIGH;
		break;
	}
}

/* Fills entry with a copy of the sig_size bytes of the signature sig. Returns TC_OK, or TC_ERR_OUT_OF_MEM, logged. */
static tc_result_t mqt_stsd_set_sig_entry(mqt_stsd_entry_t *entry, u_char *sig, int sig_size)
{
	entry->data = malloc(ALIGN4(sig_size));
	if (entry->data == NULL) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_OUT_OF_MEM, __LINE__);
		return TC_ERR_OUT_OF_MEM;
	}
	entry->size = sig_size + 8;
	entry->count = 1;
	memset(entry->data, 0, ALIGN4(sig_size));
	memmove(entry->data, sig, sig_size);
	return TC_OK;
}

/* Sets the signature atom of stsd to the sig_size bytes at sig. Returns TC_OK, or the result that failed, logged. */
static tc_result_t mqt_stsd_set_sig(mqt_stsd_t *stsd, u_char *sig, int sig_size)
{
	mqt_stsd_atom_t *atom;
	tc_result_t result;
	int line;

	stsd->sig = atom = malloc(sizeof(mqt_stsd_atom_t));
	if (atom == NULL) {
		line = __LINE__;
		result = TC_ERR_OUT_OF_MEM;
		goto end;
	}
	atom->entries = malloc(sizeof(mqt_stsd_entry_t));
	if (atom->entries == NULL) {
		line = __LINE__;
		result = TC_ERR_OUT_OF_MEM;
		goto end;
	}
	if ((result = mqt_stsd_set_sig_entry(atom->entries, sig, sig_size)) != TC_OK) {
		line = __LINE__;
		goto end;
	}
	atom->num_entries = 1;
	atom->size = atom->entries->size + MQT_STSD_ATOM_HEADER_SIZE + ALIGN4(sig_size) - sig_size;
	memcpy(&atom->type, MQT_STSD_ATOM_TYPE, sizeof(atom->type));
	stsd->num_sig = 1;
	return TC_OK;

end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/* Fills entry with a copy of the cert_size bytes of the certificate cert. Returns TC_OK, or TC_ERR_OUT_OF_MEM. */
static tc_result_t mqt_stsd_set_cert_entry(mqt_stsd_entry_t *entry, u_char *cert, int cert_size)
{
	entry->data = malloc(ALIGN4(cert_size));
	if (entry->data == NULL) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_OUT_OF_MEM, __LINE__);
		return TC_ERR_OUT_OF_MEM;
	}
	entry->size = cert_size + 8;
	entry->count = 1;
	memset(entry->data, 0, ALIGN4(cert_size));
	memmove(entry->data, cert, cert_size);
	return TC_OK;
}

/* Sets the certificate atom of stsd to the cert_size bytes at cert. Returns TC_OK, or the failed result, logged. */
tc_result_t mqt_stsd_set_cert(mqt_stsd_t *stsd, u_char *cert, int cert_size)
{
	mqt_stsd_atom_t *atom;
	tc_result_t result;
	int line;

	stsd->cert = atom = malloc(sizeof(mqt_stsd_atom_t));
	if (atom == NULL) {
		line = __LINE__;
		result = TC_ERR_OUT_OF_MEM;
		goto end;
	}
	atom->entries = malloc(sizeof(mqt_stsd_entry_t));
	if (atom->entries == NULL) {
		line = __LINE__;
		result = TC_ERR_OUT_OF_MEM;
		goto end;
	}
	if ((result = mqt_stsd_set_cert_entry(atom->entries, cert, cert_size)) != TC_OK) {
		line = __LINE__;
		goto end;
	}
	atom->num_entries = 1;
	atom->size = atom->entries->size + MQT_STSD_ATOM_HEADER_SIZE + ALIGN4(cert_size) - cert_size;
	memcpy(&atom->type, MQT_STSD_ATOM_TYPE, sizeof(atom->type));
	stsd->num_cert = 1;
	return TC_OK;

end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/* Sets the encrypted content key of stsd to a copy of the eck_size bytes at eck. Returns TC_OK or TC_ERR_OUT_OF_MEM. */
static tc_result_t mqt_stsd_set_eck(mqt_stsd_t *stsd, u_char *eck, int eck_size)
{
	stsd->eck = malloc(eck_size);
	if (stsd->eck == NULL) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_OUT_OF_MEM, __LINE__);
		return TC_ERR_OUT_OF_MEM;
	}
	memcpy(stsd->eck, eck, eck_size);
	return TC_OK;
}

/* Sets the initialization vector of stsd to a copy of the iv_size bytes at iv. Returns TC_OK, or TC_ERR_OUT_OF_MEM. */
static tc_result_t mqt_stsd_set_iv(mqt_stsd_t *stsd, u_char *iv, int iv_size)
{
	stsd->iv = malloc(iv_size);
	if (stsd->iv == NULL) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_OUT_OF_MEM, __LINE__);
		return TC_ERR_OUT_OF_MEM;
	}
	memcpy(stsd->iv, iv, iv_size);
	return TC_OK;
}

/* Sets the EKB of the import service in stsd to a copy of the msa_ekb_size bytes at msa_ekb. */
static tc_result_t mqt_stsd_set_msa_ekb(mqt_stsd_t *stsd, u_char *msa_ekb, int msa_ekb_size)
{
	stsd->msa_ekb = malloc(msa_ekb_size);
	if (stsd->msa_ekb == NULL) {
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_OUT_OF_MEM, __LINE__);
		return TC_ERR_OUT_OF_MEM;
	}
	memcpy(stsd->msa_ekb, msa_ekb, msa_ekb_size);
	return TC_OK;
}

/* Initializes stsd for an ATRAC3 track of bitrate, a tc_at3_bitrate_t, with no keys, certificate or signature. */
static void mqt_stsd_init(mqt_stsd_t *stsd, int bitrate)
{
	int kbps[8] = { 33, 47, 66, 94, 105, 132, 146, 176 };

	stsd->format = MQT_TYPE_AT3;
	mqt_set_at3_mode(bitrate, &stsd->at3_mode);
	stsd->bitrate = kbps[bitrate] * 1000;
	stsd->scheme = MQT_SCHEME_TSCM;
	stsd->version = 0;
	stsd->location = NULL;
	stsd->data_enc_algo = 1;
	stsd->key_enc_algo = 1;
	stsd->eck = NULL;
	stsd->iv = NULL;
	stsd->ekb = NULL;
	stsd->msa_ekb = NULL;
	stsd->cert = NULL;
	stsd->sig = NULL;
	stsd->pasp_h_spacing = 0;
	stsd->pasp_v_spacing = 0;
}

/* Frees the keys, certificate and signature of stsd. */
void mqt_stsd_free(mqt_stsd_t *stsd)
{
	if (stsd->msa_ekb != NULL)
		free(stsd->msa_ekb);
	if (stsd->ekb != NULL)
		free(stsd->ekb);
	if (stsd->iv != NULL)
		free(stsd->iv);
	if (stsd->eck != NULL)
		free(stsd->eck);
	if (stsd->cert != NULL) {
		if (stsd->cert->entries != NULL) {
			if (stsd->cert->entries->data != NULL)
				free(stsd->cert->entries->data);
			free(stsd->cert->entries);
		}
		free(stsd->cert);
	}
	if (stsd->sig != NULL) {
		if (stsd->sig->entries != NULL) {
			if (stsd->sig->entries->data != NULL)
				free(stsd->sig->entries->data);
			free(stsd->sig->entries);
		}
		free(stsd->sig);
	}
}

/*
 * Initializes stsd for an ATRAC3 track of bitrate with the EKB of the import service and the certificate. Returns
 * TC_OK, or the result of the call that failed, logged with the line, with stsd freed.
 */
tc_result_t mqt_stsd_set1(mqt_stsd_t *stsd, int bitrate, u_char *msa_ekb, int msa_ekb_size, u_char *cert, int cert_size)
{
	tc_result_t result;
	int line;

	mqt_stsd_init(stsd, bitrate);
	if ((result = mqt_stsd_set_msa_ekb(stsd, msa_ekb, msa_ekb_size)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	if ((result = mqt_stsd_set_cert(stsd, cert, cert_size)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	return TC_OK;

error:
	mqt_stsd_free(stsd);
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/*
 * Sets the encrypted content key, the initialization vector and the signature of stsd. Returns TC_OK, or the result
 * of the call that failed, logged with the line, with stsd freed.
 */
tc_result_t mqt_stsd_set2(mqt_stsd_t *stsd, u_char *eck, int eck_size, u_char *iv, int iv_size, u_char *sig,
    int sig_size)
{
	tc_result_t result;
	int line;

	if ((result = mqt_stsd_set_iv(stsd, iv, iv_size)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	if ((result = mqt_stsd_set_eck(stsd, eck, eck_size)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	if ((result = mqt_stsd_set_sig(stsd, sig, sig_size)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	return TC_OK;

error:
	mqt_stsd_free(stsd);
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/* mqt_stsd_set1() and mqt_stsd_set2() in one call. Returns TC_OK, or the result of the one that failed, logged. */
tc_result_t mqt_stsd_set(mqt_stsd_t *stsd, int bitrate, u_char *msa_ekb, int msa_ekb_size, u_char *cert, int cert_size,
    u_char *eck, int eck_size, u_char *iv, int iv_size, u_char *sig, int sig_size)
{
	tc_result_t result;
	int line;

	if ((result = mqt_stsd_set1(stsd, bitrate, msa_ekb, msa_ekb_size, cert, cert_size)) != TC_OK) {
		line = __LINE__;
		goto end;
	}
	if ((result = mqt_stsd_set2(stsd, eck, eck_size, iv, iv_size, sig, sig_size)) != TC_OK) {
		line = __LINE__;
		goto end;
	}
	return TC_OK;

end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}
