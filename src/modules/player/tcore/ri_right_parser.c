/*
 * Decoding of usage rights (snacc, UsageRightWrapping) and the IDs they carry.
 */
#include "tc_types.h"
#include <sys/types.h>
#include "ri_right_parser.h"
#include "tc_log.h"
#include "ri.h"
#include <string.h>

/* The invariable of a usage right that holds its leaf ID, the service ID in bytes 1 to 3. */
#define LEAF_ID_NAME 0x726c6566

/*
 * Reads the service ID of the usage right right_p (size bytes) into service_id_p (3 bytes).
 * Returns TC_OK, TC_ERR_RIGHT_CORRUPT or the result of the decoder, logged.
 */
tc_result_t get_service_id(const char *right_p, size_t size, char *service_id_p)
{
	UsageRightWrapping ur;
	tc_snacc_context_t snacc_context;
	tc_result_t ret;

	/*
	 * The usage right is decoded for the call only.
	 */

	ret = ri_parse_usage_right(right_p, size, &ur, &snacc_context);
	if (ret != TC_OK) {
		/* Nothing to release. */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	if (ri_get_service_id(&ur, service_id_p) == TC_FALSE) {
		ri_free_usage_right(&ur, snacc_context);

		/*
		 * ri_get_service_id() has logged the reason; this logs the
		 * step that failed.
		 */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_RIGHT_CORRUPT, __LINE__);
		return TC_ERR_RIGHT_CORRUPT;
	}

	ri_free_usage_right(&ur, snacc_context);

	/*
	 * *service_id_p holds the ID.
	 */

	return TC_OK;
}

/*
 * Reads the leaf ID of the usage right right_p (size bytes) into leaf_id_p (8 bytes). Returns
 * TC_OK, TC_ERR_RIGHT_CORRUPT or the result of the decoder, logged.
 */
tc_result_t get_leaf_id(const char *right_p, size_t size, char *leaf_id_p)
{
	UsageRightWrapping ur;
	tc_snacc_context_t snacc_context;
	AssocListSeq *elmt;
	tc_result_t ret;

	/*
	 * The usage right is decoded for the call only.
	 */

	ret = ri_parse_usage_right(right_p, size, &ur, &snacc_context);
	if (ret != TC_OK) {
		/* Nothing to release. */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	FOR_EACH_LIST_ELMT (elmt, ur.usageRight->rightData->invariables) {
		if (elmt->name == LEAF_ID_NAME) {
			/* An octet string of 8 bytes. */
			if (elmt->value->choiceId != VALUETYPE_VALOCTETSTRING) {
				ri_free_usage_right(&ur, snacc_context);

				/* Another type. */
				write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_RIGHT_CORRUPT,
				    __LINE__);
				return TC_ERR_RIGHT_CORRUPT;
			}

			if (elmt->value->a.valOctetString->octetLen != 8) {
				ri_free_usage_right(&ur, snacc_context);

				/* Another length. */
				write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_RIGHT_CORRUPT,
				    __LINE__);
				return TC_ERR_RIGHT_CORRUPT;
			}

			memcpy(leaf_id_p, elmt->value->a.valOctetString->octs, 8);

			ri_free_usage_right(&ur, snacc_context);

			/*
			 * *leaf_id_p holds the ID.
			 */

			return TC_OK;
		}
	}

	ri_free_usage_right(&ur, snacc_context);

	/* No leaf ID. */
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_RIGHT_CORRUPT, __LINE__);
	return TC_ERR_RIGHT_CORRUPT;
}

/*
 * Reads the usage rules ID of the usage right right_p (size bytes) into ur_id_p (8 bytes).
 * Returns TC_OK, TC_ERR_RIGHT_CORRUPT or the result of the decoder, logged.
 */
tc_result_t get_ur_id(const char *right_p, size_t size, char *ur_id_p)
{
	UsageRightWrapping ur;
	tc_snacc_context_t snacc_context;
	tc_result_t ret;

	/*
	 * The usage right is decoded for the call only.
	 */

	ret = ri_parse_usage_right(right_p, size, &ur, &snacc_context);
	if (ret != TC_OK) {
		/* Nothing to release. */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, ret, __LINE__);
		return ret;
	}

	if (ur.usageRight->rightData->usageRulesID.octetLen != 8) {
		ri_free_usage_right(&ur, snacc_context);

		/* Another length. */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_RIGHT_CORRUPT, __LINE__);
		return TC_ERR_RIGHT_CORRUPT;
	}

	memcpy(ur_id_p, ur.usageRight->rightData->usageRulesID.octs, 8);

	ri_free_usage_right(&ur, snacc_context);

	/*
	 * *ur_id_p holds the ID.
	 */

	return TC_OK;
}

/*
 * Decodes the usage right ur_buf (ur_size bytes) into *ur_p. The decoded right is allocated from
 * a nibble memory of its own, returned in *snacc_context_p, which ri_free_usage_right() releases.
 * Returns TC_OK, or TC_ERR_RIGHT_CORRUPT, logged, if the usage right does not decode or has a
 * profile this core does not know.
 * The decoder reports its errors with longjmp() to env.
 */
tc_result_t ri_parse_usage_right(const char *ur_buf, size_t ur_size, UsageRightWrapping *ur_p,
    tc_snacc_context_t *snacc_context_p)
{
	static tc_bool_t exp_buf_init_flag = TC_FALSE;
	ExpBuf ebuf;
	ExpBuf *ebp;
	jmp_buf env;
	AsnLen declen;

	/*
	 * The first call sets up the decoder: the size of the blocks of its expanding buffers
	 * and the ANY types of the X.509 module.
	 *
	 * Every call has its own nibble memory, made current for the decoder. The usage right
	 * is decoded straight from ur_buf.
	 *
	 */
	if (exp_buf_init_flag == TC_FALSE) {
		expBufDataBlkSizeG = 1024;
		InitAnyX_509_MG_R();
		exp_buf_init_flag = TC_TRUE;
	}
	InitNibbleMem(512, 512);
	*snacc_context_p = nmG;

	ebp = &ebuf;
	ExpBufInstallDataInBuf(ebp, (char *)ur_buf, ur_size);
	if (setjmp(env) != 0) {
		/*
		 * The decoder failed.
		 */
		ShutdownNibbleMem();

		/* Malformed. */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_RIGHT_CORRUPT, __LINE__);
		return TC_ERR_RIGHT_CORRUPT;
	}

	BDecUsageRightWrappingContent(&ebp, 0, ur_size, ur_p, &declen, env);

	/* Only profile 0 is known. */
	if (ur_p->usageRight->rightData->profile != 0) {
		/*
		 * The usage right has been decoded: its memory goes with the nibble memory.
		 */
		ShutdownNibbleMem();

		/* Another profile. */
		write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_RIGHT_CORRUPT, __LINE__);
		return TC_ERR_RIGHT_CORRUPT;
	}

	/*
	 * *ur_p holds the usage right until ri_free_usage_right().
	 */

	return TC_OK;
}

/*
 * Releases the usage right *ur_p decoded by ri_parse_usage_right() with its nibble memory.
 */
void ri_free_usage_right(UsageRightWrapping *ur_p, tc_snacc_context_t snacc_context)
{
	/* The nibble memory of the usage right is made current again. */
	nmG = snacc_context;

	/*
	 * The decoded usage right is freed into it.
	 */

	FreeUsageRightWrapping(ur_p);

	/* Then released. */
	ShutdownNibbleMem();
}

/*
 * Reads the service ID of the decoded usage right *ur_p into service_id_p (3 bytes): bytes 1 to 3
 * of its leaf ID, with the high bit of the first byte inverted. Returns TC_FALSE, logged, if the
 * usage right has no leaf ID or a malformed one.
 *
 * The usage right itself is left as it is.
 */
tc_bool_t ri_get_service_id(const UsageRightWrapping *ur_p, char *service_id_p)
{
	AssocListSeq *elmt;

	/*
	 * The leaf ID is an invariable of the usage right, an octet string whose first byte
	 * is not part of the service ID.
	 *
	 */

	FOR_EACH_LIST_ELMT (elmt, ur_p->usageRight->rightData->invariables) {
		if (elmt->name == LEAF_ID_NAME) {
			if (elmt->value->choiceId != VALUETYPE_VALOCTETSTRING) {
				/* Another type. */

				write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
				    /* the line of the failing check */
				    __LINE__);
				return TC_FALSE;
			}

			if (elmt->value->a.valOctetString->octetLen < 4) {
				/* Too short. */

				write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
				    /* the line of the failing check */
				    __LINE__);
				return TC_FALSE;
			}

			/* Bytes 1 to 3. */
			memcpy(service_id_p, elmt->value->a.valOctetString->octs + 1, 3);
			service_id_p[0] ^= 0x80;

			/*
			 * *service_id_p holds the ID.
			 */

			return TC_TRUE;
		}
	}

	/* No leaf ID. */
	write_log(TC_LOG_ERR, TC_BOOL_LOG_FORMAT, __FUNCTION__, TC_FALSE,
	    /* the line of the failing check */
	    __LINE__);
	return TC_FALSE;
}
