/*
 * The parameters an MQT file gives the SAL: the security information of a track, rebuilt from its atoms, and
 * the content attributes of the track as rule parameters.
 */
#include "tc_types.h"
#include <sys/types.h>
#include "tsalwrap_drm.h"
#include "ri_elm.h"
#include "tc_log.h"
#include "tc_mqt.h"
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include "ri_mqt_params.h"

/* Reads the big-endian 32-bit value at p. */
#define I_GET_UINT32(p) (((p)[0] << 24) | ((p)[1] << 16) | ((p)[2] << 8) | (p)[3])
#define I_ALIGN4(n) (((n) + 3) / 4 * 4) /* n rounded up to a multiple of four */
#define I_PUT_UINT32(v, p) (i_set_uint32((v), (p)), (p) += 4) /* writes v big-endian at p and advances p */

#define I_INT_LOG_FORMAT "%s() int = [%d] line = [%d]" /* how the functions returning an int log failures */

/* The atom types the security information is rebuilt with. */
#define ATOM_CATB 0x63617462 /* 'catb' */
#define ATOM_EKBL 0x656b626c /* 'ekbl' */
#define ATOM_CERT 0x63657274 /* 'cert' */
#define ATOM_CSIG 0x63736967 /* 'csig' */

/* The content attributes, by the four characters of their IDs. */
#define CATTR_A000 I_GET_UINT32("A000")
#define CATTR_A001 I_GET_UINT32("A001")
#define CATTR_A002 I_GET_UINT32("A002")
#define CATTR_A016 I_GET_UINT32("A016")
#define CATTR_A017 I_GET_UINT32("A017")
#define CATTR_A018 I_GET_UINT32("A018")
#define CATTR_A020 I_GET_UINT32("A020")
#define CATTR_A021 I_GET_UINT32("A021")
#define CATTR_RURL I_GET_UINT32("RURL")
#define CATTR_A256 I_GET_UINT32("A256")
#define CATTR_A019 I_GET_UINT32("A019")
#define CATTR_A022 I_GET_UINT32("A022")
#define CATTR_A023 I_GET_UINT32("A023")

/* The SAL types of the rule parameters. */
#define SALTYPE_INT 0
#define SALTYPE_STR 2

static tc_bool_t i_get_mqt_secinfo(int cfd, off_t track_offset, char *secinfo_p, size_t *size_p);
static void i_set_uint32(u_int32_t v, u_char *buff);
static int i_fill_atom(u_int8_t *dest, const u_int8_t *src);
static int i_conv_cert(u_int8_t *dest, const u_int8_t *src, u_int32_t entity_id, u_int32_t algo_id);
static int i_conv_csig(u_int8_t *dest, const u_int8_t *src, u_int32_t entity_id, u_int32_t algo_id);
static void i_set_salattr_prm(u_char **buff, u_int id, u_char saltype, const u_char *data, u_int data_size);

/*
 * Reads the security information of track track_no of the open MQT file mqt_context into secinfo_p and its
 * size into *size_p. Returns TC_FALSE, logged, if the track has none or it does not fit.
 */
tc_bool_t get_mqt_secinfo(tc_mqt_context_t mqt_context, unsigned int track_no, char *secinfo_p, size_t *size_p)
{
	off_t track_offset;

	/* The track atom of the track, then the security information below it. */
	get_track_offset(mqt_context, track_no, &track_offset);

	/* i_get_mqt_secinfo() logs its failures. */
	return i_get_mqt_secinfo(mqt_context->fd, track_offset, secinfo_p, size_p);
}

/*
 * Appends the content attributes of the track at track_offset of the MQT file cfd to the rule parameters
 * *param_buf, at the offset *param_offset of their data, and advances it: the attributes are those of the
 * content attribute atom of the security information, each one parameter. Returns TC_ERR_MQT_CORRUPT, logged,
 * if the track has no security information or an attribute is unknown.
 */
tc_result_t ri_extract_content_params(int cfd, off_t track_offset, rule_params_set_t *param_buf, off_t *param_offset)
{
	char secinfo[10240];
	size_t secinfo_size;
	u_char *mqtsinf_idx;
	u_char *cattr_idx;
	u_int size;
	u_int type;
	u_int saltype;
	u_char *end;
	unsigned int num_of_params;
	size_t size_of_params;

	/*
	 * The security information of the track, as i_get_mqt_secinfo() rebuilds it: its atoms one after the
	 * other, each its size, its type and its body. The body of the content attribute atom (catb) is a list of
	 * attributes, each its size, its ID and its value.
	 *
	 */
	if (i_get_mqt_secinfo(cfd, track_offset, secinfo, &secinfo_size) == TC_FALSE) {
		/*
		 * i_get_mqt_secinfo() has logged the reason; the failure of the extraction is logged with the line
		 * of this step.
		 */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_MQT_CORRUPT, __LINE__);
		return TC_ERR_MQT_CORRUPT;
	}

	num_of_params = 0;

	cattr_idx = (u_char *)param_buf->data + *param_offset;
	mqtsinf_idx = (u_char *)secinfo;
	/* The content attribute atom, which is always there. */
	do {
		size = I_GET_UINT32(mqtsinf_idx);
		type = I_GET_UINT32(mqtsinf_idx + 4);
		mqtsinf_idx += I_ALIGN4(size);
	} while (type != ATOM_CATB);

	mqtsinf_idx -= I_ALIGN4(size) - 8; /* back to its body */
	/*
	 * Each attribute becomes a rule parameter of the same ID.
	 */
	end = mqtsinf_idx + size - 8;
	while (mqtsinf_idx < end) {
		size = I_GET_UINT32(mqtsinf_idx);
		mqtsinf_idx += 4;
		type = I_GET_UINT32(mqtsinf_idx);
		mqtsinf_idx += 4;
		if (type == CATTR_A000 || type == CATTR_A001 || type == CATTR_A002 || type == CATTR_A016
		    || type == CATTR_A017 || type == CATTR_A018 || type == CATTR_A020 || type == CATTR_A021
		    || type == CATTR_RURL || type == CATTR_A256)
			/*
			 * The attributes whose values are strings.
			 */
			saltype = SALTYPE_STR;
		else if (type == CATTR_A019 || type == CATTR_A022 || type == CATTR_A023)
			/* The attributes whose values are integers. */
			saltype = SALTYPE_INT;
		else {
			/*
			 * An attribute the SAL does not know: the content is taken as corrupt rather than played
			 * without it.
			 */
			write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_MQT_CORRUPT, __LINE__);
			return TC_ERR_MQT_CORRUPT;
		}
		i_set_salattr_prm(&cattr_idx, type, saltype, mqtsinf_idx, size - 8);

		num_of_params++;
		mqtsinf_idx += size - 8;
	}
	size_of_params = cattr_idx - (u_char *)param_buf;

	param_buf->numofparam += num_of_params;
	*param_offset += size_of_params;

	/*
	 * NOTE: bug: size_of_params counts the header of the parameters and the old offset again (the callers
	 * ignore it).
	 */
	return TC_OK;
}

/*
 * Reads the security information of the track at track_offset of the MQT file cfd into secinfo_p and its size
 * into *size_p. It is rebuilt from the six atoms the MQT library reads: the scheme (schm), the content key
 * (ckdt) and the content attributes (catb) as they are, the EKB (tekb) in the form of the memory stick, and
 * only the ECDSA certificate and signature of the certificate (cert) and signature (csig) atoms.
 *
 * Returns TC_FALSE, logged with the line of the failing step, if an atom cannot be read or does not fit.
 */
static tc_bool_t i_get_mqt_secinfo(int cfd, off_t track_offset, char *secinfo_p, size_t *size_p)
{
	mqt_ret_t res;
	int sz;
	MqtExtSecInfoSize ext_sinf_size;
	MqtExtSecInfo ext_sinf;
	u_int8_t schm_str[8192];
	u_int8_t ckdt_str[8192];
	u_int8_t tekb_str[8192];
	u_int8_t catb_str[8192];
	u_int8_t cert_str[8192];
	u_int8_t csig_str[8192];
	EKBCore ekb;
	u_int8_t *p;

	/*
	 * Every atom is read into its own buffer, then copied to secinfo_p.
	 */
	ext_sinf.schm_str = schm_str;
	ext_sinf.ckdt_str = ckdt_str;
	ext_sinf.tekb_str = tekb_str;
	ext_sinf.catb_str = catb_str;
	ext_sinf.cert_str = cert_str;
	ext_sinf.csig_str = csig_str;
	/* The sizes of the atoms first. */
	res = mqtFGetSecInfoSize(cfd, track_offset, 0, &ext_sinf_size);
	if (res != MQT_RET_OK) {
		/*
		 * No security information, or a malformed one.
		 *
		 * The MQT library has checked the types of the atoms and that they are all there; their sizes are
		 * checked below.
		 */
		write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
		return TC_FALSE;
	}

	/*
	 * The size of the security information is the sum of the sizes of the atoms as the MQT file has them,
	 * which is not exactly what is written below: schm and catb are padded to four bytes, ckdt is copied as
	 * it is, tekb is the EKB decoded and encoded again in the form of the memory stick (its size is checked
	 * against the buffer on its own), cert and csig are only the ECDSA certificate and signature, without
	 * the other entries and the entity they belong to.
	 *
	 * *size_p is set even when the check below fails.
	 */
	*size_p = ext_sinf_size.schm_sz + ext_sinf_size.ckdt_sz + ext_sinf_size.tekb_sz + ext_sinf_size.catb_sz
	    + ext_sinf_size.cert_sz + ext_sinf_size.csig_sz;

	if (ext_sinf_size.schm_sz > sizeof(schm_str) || ext_sinf_size.ckdt_sz > sizeof(ckdt_str)
	    || ext_sinf_size.tekb_sz > sizeof(tekb_str) || ext_sinf_size.catb_sz > sizeof(catb_str)
	    || ext_sinf_size.cert_sz > sizeof(cert_str) || ext_sinf_size.csig_sz > sizeof(csig_str)) {
		/*
		 * The size of each atom must not exceed its buffer.
		 *
		 * The buffers are as large as the security information of an MQT file can be: an atom that
		 * does not fit means a malformed file.
		 *
		 */
		write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
		return TC_FALSE;
	}

	/*
	 * Then the atoms themselves, into the buffers.
	 */
	if (mqtFGetSecInfo(cfd, track_offset, 0, &ext_sinf) != MQT_RET_OK) {
		/*
		 * The MQT library reads them from the same offset of the same file, so their sizes are those just
		 * checked; it also checks their types.
		 *
		 */
		write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
		return TC_FALSE;
	}

	if (setMqtEKB(ext_sinf.tekb_str, &ekb) != MQT_RET_OK) {
		/*
		 * The EKB, decoded from its atom: setMqtEKB() allocates the memory of its parts, which
		 * freeEKBCore() releases.
		 */
		write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
		return TC_FALSE;
	}

	if ((ext_sinf_size.tekb_sz = getMsaEKBSize(&ekb) + 8) > sizeof(tekb_str)) {
		/*
		 * It is encoded again over its atom, in the form of the memory stick, which must fit the same
		 * buffer.
		 *
		 */
		write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
		return TC_FALSE;
	}
	p = ext_sinf.tekb_str;
	i_set_uint32(ext_sinf_size.tekb_sz, p);
	p += 4;
	i_set_uint32(ATOM_EKBL, p);
	p += 4;
	getMsaEKB(&ekb, p);
	freeEKBCore(&ekb);
	/* Then the atoms are copied in their order. */
	sz = i_fill_atom(secinfo_p, ext_sinf.schm_str);
	if (sz < 0) {
		/*
		 * The scheme, padded to four bytes.
		 *
		 */
		write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
		return TC_FALSE;
	}
	ext_sinf_size.schm_sz = sz;
	secinfo_p += sz;
	/* The content key and the EKB as they are, with the sizes the MQT library and getMsaEKBSize() gave. */
	memmove(secinfo_p, ext_sinf.ckdt_str, ext_sinf_size.ckdt_sz);
	secinfo_p += ext_sinf_size.ckdt_sz;

	memmove(secinfo_p, ext_sinf.tekb_str, ext_sinf_size.tekb_sz);
	secinfo_p += ext_sinf_size.tekb_sz;

	sz = i_fill_atom(secinfo_p, ext_sinf.catb_str);
	if (sz < 0) {
		/*
		 * The content attributes, padded to four bytes.
		 *
		 */
		write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
		return TC_FALSE;
	}
	ext_sinf_size.catb_sz = sz;
	secinfo_p += sz;

	/* Of the certificates and the signatures only the ECDSA ones (algorithm 1) are kept. */
	sz = i_conv_cert(secinfo_p, ext_sinf.cert_str, 0, 1);
	/* sz is -1 if there is none */
	if (sz < 0) {
		/*
		 * The certificate atom with a single entry.
		 *
		 */
		write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
		return TC_FALSE;
	}
	ext_sinf_size.cert_sz = sz;
	secinfo_p += sz;
	/*
	 * The signature is the last atom.
	 */
	sz = i_conv_csig(secinfo_p, ext_sinf.csig_str, 0, 1);
	/* sz is -1 if there is none */
	if (sz < 0) {
		/* The signature atom with a single entry. */
		/* Nothing is freed: the buffers are on the stack. */
		write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE, __LINE__);
		return TC_FALSE;
	}
	ext_sinf_size.csig_sz = sz;

	/* Its size is kept in ext_sinf_size like those of the other atoms, although nothing reads it any more. */
	return TC_TRUE;
}

/*
 * Writes v big-endian at buff.
 */
static void i_set_uint32(u_int32_t v, u_char *buff)
{
	buff[0] = v >> 24;
	buff[1] = v >> 16;
	buff[2] = v >> 8;
	buff[3] = v;
}

/*
 * Copies the atom at src to dest, padded to four bytes; returns its padded size.
 */
static int i_fill_atom(u_int8_t *dest, const u_int8_t *src)
{
	u_int32_t real_sz, fill_sz;

	real_sz = I_GET_UINT32(src);
	fill_sz = I_ALIGN4(real_sz);
	memmove(dest, src, real_sz);
	memset(dest + real_sz, 0, fill_sz - real_sz);
	return fill_sz;
}

/*
 * Writes to dest a certificate atom with the one certificate of algorithm algo_id of the certificate atom at
 * src; returns its size, or -1, logged, if src has none. Only the certificates of the first entity of src are
 * searched, whatever entity_id is.
 */
static int i_conv_cert(u_int8_t *dest, const u_int8_t *src, u_int32_t entity_id, u_int32_t algo_id)
{
	u_int32_t i;
	u_int32_t sz;
	u_int32_t n_cert;
	u_int32_t id;

	/*
	 * The certificate atom at src:
	 *
	 *   0    size
	 *   4    type ('cert')
	 *   8    version (1 byte) and flags (3 bytes)
	 *   12   the number of entities
	 *   16   the entities, each:
	 *          0    size
	 *          4    the entity ID (8 bytes)
	 *          12   the number of certificates
	 *          16   the certificates, each:
	 *                 0    size (of the certificate and the two fields before it)
	 *                 4    the algorithm ID
	 *                 8    the certificate, padded to four bytes
	 *
	 * The atom written to dest:
	 *
	 *   0    size
	 *   4    type ('cert')
	 *   8    version and flags, 0
	 *   12   the number of entities, 1
	 *   16   size (of the certificate and the two fields before it)
	 *   20   the algorithm ID
	 *   24   the certificate, padded to four bytes
	 *
	 * that is the certificate without the entity it belongs to.
	 *
	 * The size of the atom is the padded size of the certificate entry and the 16 bytes before it.
	 *
	 *
	 */
	src += 28;
	n_cert = I_GET_UINT32(src);
	src += 4;

	/* The certificate of algorithm algo_id. */
	for (i = 0; i < n_cert; i++) {
		sz = I_GET_UINT32(src);
		src += 4;
		id = I_GET_UINT32(src);
		src += 4;
		if (id == algo_id) {
			break;
		}
		src += I_ALIGN4(sz - 8);
	}

	if (i >= n_cert) {
		/* None: the content cannot be played. */
		write_log(TC_LOG_ERR, I_INT_LOG_FORMAT, __FUNCTION__, -1, __LINE__);
		return -1;
	}

	/* The atom: its header, the version and flags, the number of entities and the certificate entry. */
	n_cert = I_ALIGN4(sz);
	i_set_uint32(I_ALIGN4(sz) + 16, dest);
	dest += 4;
	i_set_uint32(ATOM_CERT, dest);
	dest += 4;
	I_PUT_UINT32(0, dest);
	I_PUT_UINT32(1, dest);
	I_PUT_UINT32(sz, dest);
	I_PUT_UINT32(algo_id, dest);
	memmove(dest, src, sz - 8);
	memset(dest + (sz - 8), 0, I_ALIGN4(sz) - sz);
	return I_ALIGN4(sz) + 16;
}

/*
 * Writes to dest a signature atom with the one signature of algorithm algo_id of the signature atom at src;
 * returns its size, or -1, logged, if src has none. Only the signatures of the first entity of src are
 * searched, whatever entity_id is.
 */
static int i_conv_csig(u_int8_t *dest, const u_int8_t *src, u_int32_t entity_id, u_int32_t algo_id)
{
	u_int32_t i;
	u_int32_t sz;
	u_int32_t n_sig;
	u_int32_t id;
	u_int32_t fill_sz;

	/*
	 * The signature atom at src:
	 *
	 *   0    size
	 *   4    type ('csig')
	 *   8    version (1 byte) and flags (3 bytes)
	 *   12   the number of entities
	 *   16   the entities, each:
	 *          0    size
	 *          4    the entity ID (8 bytes)
	 *          12   the number of signatures
	 *          16   the signatures, each:
	 *                 0    size (of the signature and the two fields before it)
	 *                 4    the algorithm ID
	 *                 8    the signature
	 *
	 * The atom written to dest:
	 *
	 *   0    size (of the signature entry)
	 *   4    type ('csig')
	 *   8    the signature, padded to four bytes
	 *
	 * that is the signature entry with the type of the atom in place of the algorithm ID.
	 *
	 * NOTE: bug: the signatures are skipped by their size, not padded to four bytes like the
	 * certificates, and the size of the atom written is that of the entry, not padded.
	 *
	 *
	 *
	 *
	 *
	 */
	src += 28;
	n_sig = I_GET_UINT32(src);
	src += 4;
	/* The signature of algorithm algo_id. */
	for (i = 0; i < n_sig; i++) {
		sz = I_GET_UINT32(src);
		src += 4;
		id = I_GET_UINT32(src);
		src += 4;
		if (id == algo_id) {
			break;
		}
		src += sz - 8;
	}

	if (i >= n_sig) {
		/* None: the content cannot be played. */
		write_log(TC_LOG_ERR, I_INT_LOG_FORMAT, __FUNCTION__, -1, __LINE__);
		return -1;
	}

	/* The atom: its header and the signature. */
	fill_sz = I_ALIGN4(sz);
	i_set_uint32(sz, dest);
	dest += 4;
	i_set_uint32(ATOM_CSIG, dest);
	dest += 4;
	memmove(dest, src, sz - 8);
	memset(dest + sz - 8, 0, fill_sz - sz);
	return fill_sz;
}

/*
 * Appends to *buff the rule parameter id of SAL type saltype with the data_size bytes at data: the header of the
 * parameter, its ID, its type and the size of its value, then the value.
 */
static void i_set_salattr_prm(u_char **buff, u_int id, u_char saltype, const u_char *data, u_int data_size)
{
	struct {
		u_int id;
		u_char saltype;
		char filler[3];
		u_int size;
	} prm_head;

	prm_head.id = id;
	prm_head.saltype = saltype;
	memset(prm_head.filler, 0, sizeof(prm_head.filler));
	prm_head.size = data_size;
	memmove(*buff, &prm_head, sizeof(prm_head));
	*buff += sizeof(prm_head);
	memmove(*buff, data, data_size);
	*buff += data_size;
}
