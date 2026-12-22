/*
 * The MagicGate memory stick in the reader (MGRMS): its identifiers, the check and the update of its ICV, the KEK it
 * shares with the core, the migration of content keys and the reference counts of the EKB files kept on it.
 */
#include <stdlib.h>
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_misc.h"
#include "tc_error_map.h"
#include "tc_ekbman.h"
#include "tc_mgekb_file.h"
#include "tc_mgekb_utils.h"
#include "mgpdcmd.h"
#include "mgcrl.h"
#include "mgrms.h"
#include "mswm_co.h"

/* The key formats of SEND KEY and REPORT KEY. */
#define MG_KEY_LEAF_ID 0x21
#define MG_KEY_LOCAL_EKB 0x22
#define MG_KEY_REQUEST_ICV 0x23
#define MG_KEY_SET_ICV 0x24
#define MG_KEY_MEDIA_ID_AND_ICV 0x25
#define MG_KEY_CK_WITH_KEK 0x26
#define MG_KEY_CK_WITH_KEK_OUT 0x27
#define MG_KEY_CK_WITH_KSTM 0x28
#define MG_KEY_CK_WITH_KSTM_OUT 0x29

/*
 * The bytes of the media identifier and ICV the stick reports: the MGID at 4, the EKB version of the ICV at 20, and at
 * 60 eight bytes that are zero when the ICV entry is not certified.
 */
#define MG_ICV_REPORT_SIZE 76

/* The highest file number of a track on a memory stick. */
#define MGRMS_MAX_FNO 400

/* The EKB of the stick being read or written. */
static u_char ms_ekb[4096] __attribute__((aligned(64)));

/* Reads the EKB ekb_version of the stick into the EKB table of the core, unless the core already has it. */
static tc_result_t MGMS_EKB_Read(tc_mgms_ekb_t *ekb, u_int ekb_version)
{
	int size = sizeof(ms_ekb);
	u_char *image = ms_ekb;

	tc_mgms_ekb_read_salfile(ekb);
	if (tc_ekb_isExist(ekb_version) == TC_TRUE) {
		return TC_OK;
	}
	if (tc_mgms_ekb_getImage(ekb, ekb_version, image, &size) != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. tc_mgms_ekb_getImage error.", __FUNCTION__);
		return TC_ERR_DEVICE_AUTH;
	}
	return tc_mgms_registEKB(ekb_version, image, size);
}

static tc_bool_t IsZeroMemory(void *mem, int size)
{
	char *p = mem;
	char *end = p + size;

	while (p < end) {
		if (*p++ != 0) {
			return TC_FALSE;
		}
	}
	return TC_TRUE;
}

/* Returns the MagicGate identifier of the stick, NULL when the stick does not report it. */
u_char *MGRMS_GetMemoryStickMGID(MGRMS *mgrms)
{
	u_char request[14];
	u_char report[MG_ICV_REPORT_SIZE];

	memset(request, 0, sizeof(request));
	BE_Write2(request, sizeof(request) - 2);
	if (!MGPDCmd_InitializeAGID(&mgrms->cmd)) {
		return NULL;
	}
	if (!MGPDCmd_ExecSendKey(&mgrms->cmd, MG_KEY_REQUEST_ICV, request, sizeof(request))) {
		return NULL;
	}
	if (!MGPDCmd_ExecReportKey(&mgrms->cmd, MG_KEY_MEDIA_ID_AND_ICV, report, sizeof(report))) {
		return NULL;
	}
	memcpy(mgrms->mgid, &report[4], sizeof(mgrms->mgid));
	return mgrms->mgid;
}

/* Checks the ICV of the stick and, on a writable stick without a CRL file, updates the ICV and writes the CRL. */
tc_result_t MGRMS_Init(MGRMS *mgrms)
{
	MGCRL crl;
	tc_result_t result;

	result = MGRMS_CheckICV(mgrms);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. MGRMS_CheckICV error.", __FUNCTION__);
		return result;
	}
	MGCRL_create(&crl, mgrms->unit);
	if (mgrms->writable && !MGCRL_IsExist(&crl)) {
		result = MGRMS_UpdateICV(mgrms);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s() failed. MGRMS_UpdateICV error.", __FUNCTION__);
			return result;
		}
		if (!MGCRL_Write(&crl, TC_FALSE)) {
			write_log(TC_LOG_ERR, "%s() failed. MGCRL_Write error.", __FUNCTION__);
			return TC_ERR_DEVICE_IO;
		}
	}
	return TC_OK;
}

/* Removes the count files of the numbers fnos from the ICV and writes the ICV to the stick. */
tc_result_t MGRMS_DeleteFiles(MGRMS *mgrms, int *fnos, int count)
{
	tc_result_t result;

	if (!mgrms->writable) {
		write_log(TC_LOG_ERR, "%s() failed. write protected.", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	result = tc_error_map(lcm_mgr_delete_files(mgrms->icv, &mgrms->icv_size, fnos, count), "lcm_mgr_delete_files");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. lcm_mgr_delete_files = %d", __FUNCTION__, result);
		return result;
	}
	result = MGRMS_UpdateICV(mgrms);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. MGRMS_UpdateICV error.", __FUNCTION__);
		return result;
	}
	return TC_OK;
}

/*
 * Clears the ICV of the stick and checks it again. Both steps return a tc_result_t but are tested as booleans, so a
 * step that succeeds is reported as failed.
 */
tc_bool_t MGRMS_Format(MGRMS *mgrms)
{
	if (!mgrms->writable) {
		write_log(TC_LOG_ERR, "%s() failed, write protected.", __FUNCTION__);
		return TC_FALSE;
	}
	if (!MGRMS_FormatICVEntry0(mgrms)) {
		write_log(TC_LOG_ERR, "%s() failed, MGRMS_FormatICVEntry0.", __FUNCTION__);
		return TC_FALSE;
	}
	if (!MGRMS_CheckICV_Ver_Zero(mgrms)) {
		write_log(TC_LOG_ERR, "%s() failed, MGRMS_CheckICV_Ver_Zero.", __FUNCTION__);
		return TC_FALSE;
	}
	return TC_TRUE;
}

/*
 * Removes from the ICV the files of every number not in fnos, the big-endian file numbers of the tracks of the
 * playback list, ended by 0.
 */
tc_result_t MGRMS_GarbageCollection(MGRMS *mgrms, u_short *fnos)
{
	int unused[MGRMS_MAX_FNO + 1];
	u_short *end = fnos + MGRMS_MAX_FNO;
	int *src = &unused[1];
	int *last = &unused[MGRMS_MAX_FNO + 1];
	int *dst = unused;
	int i;
	int fno;

	for (i = 0; i <= MGRMS_MAX_FNO; i++) {
		unused[i] = i;
	}
	while (fnos < end) {
		fno = ((*fnos & 0xFF) << 8) + (*fnos >> 8);
		if (fno == 0) {
			break;
		}
		if (fno <= MGRMS_MAX_FNO) {
			unused[fno] = 0;
		}
		fnos++;
	}
	while (src < last) {
		if (*src != 0) {
			*dst++ = *src;
		}
		src++;
	}
	return MGRMS_DeleteFiles(mgrms, unused, ((char *)dst - (char *)unused) / sizeof(int));
}

/* Reads the identifiers and the ICV of the stick and checks the ICV against the EKB it was made with. */
tc_result_t MGRMS_CheckICV(MGRMS *mgrms)
{
	if (!MGRMS_InitializeDevice(mgrms)) {
		write_log(TC_LOG_ERR, "%s() failed, MGRMS_InitializeDevice error.", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	if (mgrms->icv_version == 0) {
		return MGRMS_CheckICV_Ver_Zero(mgrms);
	}
	if (MGMS_EKB_Read(&mgrms->ekb, mgrms->icv_version) != TC_OK) {
		return MGRMS_CheckICV_Ver_Unknown(mgrms);
	}
	return MGRMS_CheckICV_Ver_Known(mgrms);
}

/* Reads the MGID, the version of the ICV and the leaf identifier of the stick. */
tc_bool_t MGRMS_InitializeDevice(MGRMS *mgrms)
{
	u_char request[14];
	u_char report[MG_ICV_REPORT_SIZE];
	u_char leaf[12];

	if (!MGPDCmd_InitializeAGID(&mgrms->cmd)) {
		write_log(TC_LOG_ERR, "%s() failed. cannot get AGID.", __FUNCTION__);
		return TC_FALSE;
	}
	mgrms->icv_version = 0;
	mgrms->kek_version = 0;
	memset(request, 0, sizeof(request));
	BE_Write2(request, sizeof(request) - 2);
	if (!MGPDCmd_ExecSendKey(&mgrms->cmd, MG_KEY_REQUEST_ICV, request, sizeof(request))) {
		write_log(TC_LOG_ERR, "%s() failed. Request ICV (0) error.", __FUNCTION__);
		return TC_FALSE;
	}
	if (!MGPDCmd_ExecReportKey(&mgrms->cmd, MG_KEY_MEDIA_ID_AND_ICV, report, sizeof(report))) {
		write_log(TC_LOG_ERR, "%s() failed. Report Media Unique ID and ICV (0) error.", __FUNCTION__);
		return TC_FALSE;
	}
	memcpy(mgrms->mgid, &report[4], sizeof(mgrms->mgid));
	mgrms->icv_version = BE_Read4(&report[20]);
	if (IsZeroMemory(mgrms->mgid, sizeof(mgrms->mgid))) {
		write_log(TC_LOG_ERR, "%s() failed. invalid MemoryStick MGID.", __FUNCTION__);
		return TC_FALSE;
	}
	if (!MGPDCmd_ExecReportKey(&mgrms->cmd, MG_KEY_LEAF_ID, leaf, sizeof(leaf))) {
		write_log(TC_LOG_ERR, "%s() failed. cannot get leaf ID.", __FUNCTION__);
		return TC_FALSE;
	}
	memcpy(mgrms->leaf_id, &leaf[4], sizeof(mgrms->leaf_id));
	return TC_TRUE;
}

/* Checks a stick whose ICV has no EKB yet: with the newest EKB, or as a formatted stick. */
tc_result_t MGRMS_CheckICV_Ver_Zero(MGRMS *mgrms)
{
	u_char report[MG_ICV_REPORT_SIZE];
	u_int newest;
	u_int version;
	tc_result_t result;

	result = tc_ekb_getNewestVersion(1, 1, &newest);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed, tc_ekb_getNewestVersion error.", __FUNCTION__);
		return result;
	}
	result = MGRMS_ShareKEK(mgrms, newest);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed, MGRMS_ShareKEK error.", __FUNCTION__);
		return result;
	}
	result = MGRMS_AttemptCheckICV(mgrms, report, sizeof(report));
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed, MGRMS_AttemptCheckICV error.", __FUNCTION__);
		return result;
	}
	version = BE_Read4(&report[20]);
	if (!IsZeroMemory(&report[60], 8) && version == mgrms->kek_version) {
		result = MGRMS_CompleteCheckICV(mgrms, report, sizeof(report));
	} else if (!IsZeroMemory(&report[60], 8) && version == 0) {
		result = MGRMS_CheckFormatICV(mgrms, report, sizeof(report), mgrms->kek_version);
	} else {
		write_log(TC_LOG_ERR, "%s() failed. cannot get certificated icv entry. (Z)", __FUNCTION__);
		result = TC_ERR_FATAL;
	}
	return result;
}

/* Checks a stick whose ICV was made with an EKB the core does not have: the ICV is formatted again. */
tc_result_t MGRMS_CheckICV_Ver_Unknown(MGRMS *mgrms)
{
	u_char report[MG_ICV_REPORT_SIZE];
	u_int newest;
	u_int version;
	tc_result_t result;

	result = tc_ekb_getNewestVersion(1, 1, &newest);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed, tc_ekb_getNewestVersion error.", __FUNCTION__);
		return result;
	}
	result = MGRMS_ShareKEK(mgrms, newest);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed, MGRMS_ShareKEK error.", __FUNCTION__);
		return result;
	}
	result = MGRMS_AttemptCheckICV(mgrms, report, sizeof(report));
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed, MGRMS_AttemptCheckICV error.", __FUNCTION__);
		return result;
	}
	version = BE_Read4(&report[20]);
	if (!IsZeroMemory(&report[60], 8) && version == mgrms->kek_version) {
		result = MGRMS_CompleteCheckICV(mgrms, report, sizeof(report));
	} else if (IsZeroMemory(&report[60], 8) && version == mgrms->icv_version) {
		result = MGRMS_FormatICVEntry0(mgrms);
		if (result != TC_OK) {
			return result;
		}
		result = MGRMS_CheckICV_Ver_Zero(mgrms);
		if (result != TC_OK) {
			return result;
		}
	} else {
		write_log(TC_LOG_ERR, "%s() failed. cannot get certificated icv entry. (U)", __FUNCTION__);
		result = TC_ERR_FATAL;
	}
	return result;
}

/* Checks a stick whose ICV was made with an EKB the core has. */
tc_result_t MGRMS_CheckICV_Ver_Known(MGRMS *mgrms)
{
	u_char report[MG_ICV_REPORT_SIZE];
	u_int version;
	tc_result_t result;

	result = MGRMS_ShareKEK(mgrms, mgrms->icv_version);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed, MGRMS_ShareKEK error.", __FUNCTION__);
		return result;
	}
	result = MGRMS_AttemptCheckICV(mgrms, report, sizeof(report));
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed, MGRMS_AttemptCheckICV error.", __FUNCTION__);
		return result;
	}
	version = BE_Read4(&report[20]);
	if (!IsZeroMemory(&report[60], 8) && version == mgrms->kek_version) {
		result = MGRMS_CompleteCheckICV(mgrms, report, sizeof(report));
	} else if (IsZeroMemory(&report[60], 8) && version != mgrms->kek_version) {
		if (version != 0 && MGMS_EKB_Read(&mgrms->ekb, version) == TC_OK) {
			result = MGRMS_AttemptCheckICV(mgrms, report, sizeof(report));
			if (result != TC_OK) {
				return result;
			}
			version = BE_Read4(&report[20]);
			if (!IsZeroMemory(&report[60], 8) && version == mgrms->kek_version) {
				result = MGRMS_CompleteCheckICV(mgrms, report, sizeof(report));
				if (result != TC_OK) {
					return result;
				}
			} else {
				result = MGRMS_FormatICVEntry0(mgrms);
				if (result != TC_OK) {
					return result;
				}
				result = MGRMS_CheckICV_Ver_Zero(mgrms);
				if (result != TC_OK) {
					return result;
				}
			}
		} else {
			result = MGRMS_FormatICVEntry0(mgrms);
			if (result != TC_OK) {
				return result;
			}
			result = MGRMS_CheckICV_Ver_Zero(mgrms);
			if (result != TC_OK) {
				return result;
			}
		}
	} else {
		write_log(TC_LOG_ERR, "%s() failed. cannot get certificated icv entry. (K)", __FUNCTION__);
		result = TC_ERR_FATAL;
	}
	return result;
}

/* Asks the stick for its ICV: the request is made by the LCM from the ICV of the core, the report goes to icv. */
tc_result_t MGRMS_AttemptCheckICV(MGRMS *mgrms, u_char *icv, int size)
{
	u_char request[14];
	tc_result_t result;

	memset(request, 0, sizeof(request));
	BE_Write2(request, sizeof(request) - 2);
	result = tc_error_map(lcm_mgr_icv_initialize1(mgrms->icv, &mgrms->icv_size, &request[6], mgrms->mgid),
	    "lcm_mgr_icv_initialize1");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. lcm_mgr_icv_initialize1 = %d", __FUNCTION__, result);
		return result;
	}
	if (!MGPDCmd_ExecSendKey(&mgrms->cmd, MG_KEY_REQUEST_ICV, request, sizeof(request))) {
		write_log(TC_LOG_ERR, "%s() failed. Request ICV (1) error.", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	if (!MGPDCmd_ExecReportKey(&mgrms->cmd, MG_KEY_MEDIA_ID_AND_ICV, icv, size)) {
		write_log(TC_LOG_ERR, "%s() failed. Report Media Unique ID and ICV (1) error.", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	return TC_OK;
}

/* Takes the ICV the stick reported in icv, and the MS structure of the stick, into the ICV of the core. */
tc_result_t MGRMS_CompleteCheckICV(MGRMS *mgrms, u_char *icv, int size)
{
	u_char ms_structure[4096];
	size_t ekb_size = sizeof(lcm_ekb);
	u_char *ekb = lcm_ekb;
	tc_result_t result;

	memset(ms_structure, 0, 32);
	if (!MGPDCmd_ExecReadMSStructure(&mgrms->cmd, &ms_structure[32], sizeof(ms_structure) - 32)) {
		write_log(TC_LOG_ERR, "%s() failed. Read MS Structure error.", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	result = tc_ekb_getImage(BE_Read4(&icv[20]), ekb, &ekb_size);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. Can't get EKB image.", __FUNCTION__);
		return result;
	}
	result =
	    tc_error_map(lcm_mgr_icv_initialize2(mgrms->icv, &mgrms->icv_size, ekb, ekb_size, &icv[4], ms_structure),
	        "lcm_mgr_icv_initialize2");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. lcm_mgr_icv_initialize2 = %d", __FUNCTION__, result);
		return result;
	}
	return TC_OK;
}

/* The same for a formatted stick, whose ICV takes the EKB ekb_version. */
tc_result_t MGRMS_CheckFormatICV(MGRMS *mgrms, u_char *icv, int size, u_int ekb_version)
{
	u_char ms_structure[4064];
	size_t ekb_size = sizeof(lcm_ekb);
	u_char *ekb = lcm_ekb;
	u_int format_version;
	tc_result_t result;

	if (!MGPDCmd_ExecReadMSStructure(&mgrms->cmd, ms_structure, sizeof(ms_structure))) {
		write_log(TC_LOG_ERR, "%s() failed.  Read MS Structure error.", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	format_version = BE_Read4(&ms_structure[4060]);
	result = tc_ekb_getImage(ekb_version, ekb, &ekb_size);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. Can't get EKB image.", __FUNCTION__);
		return result;
	}
	result = tc_error_map(
	    lcm_mgr_icv_initialize_format_ms2(mgrms->icv, &mgrms->icv_size, ekb, ekb_size, &icv[4], format_version),
	    "lcm_mgr_icv_initialize_format_ms2");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. lcm_mgr_icv_initialize_format_ms2 = %d", __FUNCTION__, result);
		return result;
	}
	return TC_OK;
}

/* Clears the ICV of the stick and moves its EKB file off the ICV. */
tc_result_t MGRMS_FormatICVEntry0(MGRMS *mgrms)
{
	u_char request[62];
	int ekb_size;
	u_char *ekb = lcm_ekb;

	if (!mgrms->writable) {
		write_log(TC_LOG_ERR, "%s() failed, write protected.", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	if (!MGPDCmd_InitializeAGID(&mgrms->cmd)) {
		goto agid_error;
	}
	memset(request, 0, sizeof(request));
	BE_Write2(request, sizeof(request) - 2);
	if (!MGPDCmd_ExecSendKey(&mgrms->cmd, MG_KEY_SET_ICV, request, sizeof(request))) {
		write_log(TC_LOG_ERR, "%s() failed. Set ICV (All 0) error.", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	if (tc_mgms_ekb_getImage(&mgrms->ekb, mgrms->icv_version, ekb, &ekb_size) == TC_OK) {
		tc_mgms_ekb_changeICVVersion(0, NULL, 0, mgrms->icv_version, ekb, ekb_size);
	}
	if (!MGPDCmd_InitializeAGID(&mgrms->cmd)) {
		goto agid_error;
	}
	mgrms->icv_version = 0;
	mgrms->kek_version = 0;
	return TC_OK;

agid_error:
	write_log(TC_LOG_ERR, "%s() failed. cannot get AGID.", __FUNCTION__);
	return TC_ERR_DEVICE_IO;
}

/*
 * Writes the ICV of the core to the stick with the newest EKB, moves the EKB files of the stick from the EKB of the
 * old ICV to it, and takes the ICV the stick reports back into the ICV of the core.
 */
tc_result_t MGRMS_UpdateICV(MGRMS *mgrms)
{
	u_char request[62];
	u_char report[MG_ICV_REPORT_SIZE];
	u_char ms_structure[4096];
	u_char new_ekb[4096];
	u_char old_ekb[4096];
	u_int newest;
	size_t ekb_size = sizeof(lcm_ekb);
	int new_size = sizeof(new_ekb);
	int old_size = sizeof(old_ekb);
	u_int version;
	u_char *ekb = lcm_ekb;
	tc_result_t result;

	result = tc_ekb_getNewestVersion(1, 1, &newest);
	if (result != TC_OK) {
		return result;
	}
	result = MGRMS_ShareKEK(mgrms, newest);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed, MGRMS_ShareKEK error.", __FUNCTION__);
		return result;
	}
	memset(request, 0, sizeof(request));
	BE_Write2(request, sizeof(request) - 2);
	result = tc_ekb_getImage(newest, ekb, &ekb_size);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. Can't get EKB image.", __FUNCTION__);
		return result;
	}
	result = tc_error_map(
	    lcm_mgr_icv_update1(mgrms->icv, &mgrms->icv_size, newest, ekb, ekb_size, &request[6], ms_structure),
	    "lcm_mgr_icv_update1");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. lcm_mgr_icv_update1 = %d", __FUNCTION__, result);
		return result;
	}
	if (!MGPDCmd_ExecSendMSStructure(&mgrms->cmd, &ms_structure[32], sizeof(ms_structure) - 32)) {
		write_log(TC_LOG_ERR, "%s() failed. Send MS Structure error.", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	if (!MGPDCmd_ExecSendKey(&mgrms->cmd, MG_KEY_SET_ICV, request, sizeof(request))) {
		write_log(TC_LOG_ERR, "%s() failed. Set ICV error.", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	if (!MGPDCmd_ExecReportKey(&mgrms->cmd, MG_KEY_MEDIA_ID_AND_ICV, report, sizeof(report))) {
		write_log(TC_LOG_ERR, "%s() failed. Report Media Unique ID and ICV (2) error.", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	tc_mgms_ekb_getImage(&mgrms->ekb, mgrms->kek_version, new_ekb, &new_size);
	tc_mgms_ekb_getImage(&mgrms->ekb, mgrms->icv_version, old_ekb, &old_size);
	tc_mgms_ekb_changeICVVersion(mgrms->kek_version, new_ekb, new_size, mgrms->icv_version, old_ekb, old_size);
	if (mgrms->kek_version != 0) {
		tc_mgms_ekb_setfile(&mgrms->ekb, mgrms->kek_version, new_ekb, &new_size);
		result = tc_mgms_ekb_write_salfile(&mgrms->ekb);
		if (result != TC_OK) {
			write_log(TC_LOG_ERR, "%s() failed. Can't write device.sal.", __FUNCTION__);
			return result;
		}
	}
	if (mgrms->icv_version != 0) {
		tc_mgms_ekb_resetfile(&mgrms->ekb, mgrms->icv_version, old_ekb, &old_size);
	}
	mgrms->icv_version = mgrms->kek_version;
	result = tc_ekb_getNewestVersion(1, 1, &version);
	if (result != TC_OK) {
		return result;
	}
	result = tc_ekb_getImage(version, ekb, &ekb_size);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. Can't get EKB image.", __FUNCTION__);
		return result;
	}
	result = tc_error_map(lcm_mgr_icv_update2(mgrms->icv, &mgrms->icv_size, version, ekb, ekb_size, &report[4]),
	    "lcm_mgr_icv_update2");
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. lcm_mgr_icv_update2 = %d", __FUNCTION__, result);
		return result;
	}
	return TC_OK;
}

/*
 * Moves the content key of the track trkinf between the KEK of its EKB and the storage key of the stick: a key
 * without an EKB is encrypted with the KEK of the newest EKB, a key with an EKB but no storage key copy gets one.
 */
tc_result_t MGRMS_MigrateContentKey(MGRMS *mgrms, mswm_trkinf_t *trkinf)
{
	u_char buf[12];
	u_int newest;
	u_int version;
	tc_result_t result;
	mswm_trkinf_t *info = trkinf;

	version = BE_Read4(trkinf->ekb_version);
	if ((trkinf->unk_2D & 0x3F) == 0) {
		if (version == 0) {
			result = tc_ekb_getNewestVersion(1, 1, &newest);
			if (result != TC_OK) {
				return result;
			}
			result = MGRMS_ShareKEK(mgrms, newest);
			if (result != TC_OK) {
				write_log(TC_LOG_ERR, "%s() failed, MGRMS_ShareKEK error.", __FUNCTION__);
				return result;
			}
			BE_Write4(trkinf->ekb_version, mgrms->kek_version);
			memset(buf, 0, sizeof(buf));
			BE_Write2(buf, sizeof(buf) - 2);
			memcpy(&buf[4], trkinf->ck_kstm, sizeof(trkinf->ck_kstm));
			if (!MGPDCmd_ExecSendKey(&mgrms->cmd, MG_KEY_CK_WITH_KSTM, buf, sizeof(buf))) {
				write_log(TC_LOG_ERR, "%s() failed. Set CK with Kstm.", __FUNCTION__);
				return TC_ERR_DEVICE_IO;
			}
			if (!MGPDCmd_ExecReportKey(&mgrms->cmd, MG_KEY_CK_WITH_KEK_OUT, buf, sizeof(buf))) {
				write_log(TC_LOG_ERR, "%s() failed. Get CK with KEK.", __FUNCTION__);
				return TC_ERR_DEVICE_IO;
			}
			memcpy(trkinf->ck_kek, &buf[4], sizeof(trkinf->ck_kek));
			return TC_OK;
		}
		if (IsZeroMemory(trkinf->ck_kstm, sizeof(trkinf->ck_kstm))) {
			result = MGRMS_ShareKEK(mgrms, version);
			if (result != TC_OK) {
				write_log(TC_LOG_ERR, "%s() failed, MGRMS_ShareKEK error.", __FUNCTION__);
				return result;
			}
			memset(buf, 0, sizeof(buf));
			BE_Write2(buf, sizeof(buf) - 2);
			memcpy(&buf[4], info->ck_kek, sizeof(info->ck_kek));
			if (MGPDCmd_ExecSendKey(&mgrms->cmd, MG_KEY_CK_WITH_KEK, buf, sizeof(buf))
			    && MGPDCmd_ExecReportKey(&mgrms->cmd, MG_KEY_CK_WITH_KSTM_OUT, buf, sizeof(buf))) {
				memcpy(info->ck_kstm, &buf[4], sizeof(info->ck_kstm));
				return TC_OK;
			}
			return TC_ERR_FATAL;
		}
	}
	return TC_OK;
}

/* Gives the stick the KEK of the EKB ekb_version, through the local EKB of its leaf. */
tc_result_t MGRMS_ShareKEK(MGRMS *mgrms, u_int ekb_version)
{
	u_char local_ekb[1052];
	int size;
	tc_result_t result;

	if (ekb_version == 0) {
		write_log(TC_LOG_ERR, "%s() failed. EKB Share Error.", __FUNCTION__);
		return TC_ERR_FATAL;
	}
	result = MGMS_EKB_Read(&mgrms->ekb, ekb_version);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. EKB Share Error.", __FUNCTION__);
		return result;
	}
	if (ekb_version == mgrms->kek_version) {
		return TC_OK;
	}
	memset(local_ekb, 0, sizeof(local_ekb));
	BE_Write2(local_ekb, sizeof(local_ekb) - 2);
	size = sizeof(local_ekb) - 4;
	result = tc_ekb_getLocalImage(ekb_version, mgrms->leaf_id, &local_ekb[4], &size);
	if (result != TC_OK) {
		write_log(TC_LOG_ERR, "%s() failed. tc_ekb_getLocalImage() failed = %d", __FUNCTION__, result);
		return result;
	}
	mgrms->kek_version = 0;
	if (!MGPDCmd_ExecSendKey(&mgrms->cmd, MG_KEY_LOCAL_EKB, local_ekb, sizeof(local_ekb))) {
		write_log(TC_LOG_ERR, "%s() failed. cannot set local EKB.", __FUNCTION__);
		return TC_ERR_DEVICE_IO;
	}
	mgrms->kek_version = ekb_version;
	return TC_OK;
}

void MGRMS_StoreEKBVersion(MGRMS *mgrms, mswm_trkinf_t *trkinf)
{
	mgrms->ekb_version = BE_Read4(trkinf->ekb_version);
}

/*
 * Counts one more track on the EKB file of the stored EKB version, creating the file from the initial EKB when the
 * stick has none.
 */
tc_result_t MGRMS_IncrementEKBVersion(MGRMS *mgrms)
{
	int size = sizeof(ms_ekb);
	u_char *image = ms_ekb;
	u_char *initial_ekb = NULL;
	int initial_size;
	tc_result_t result = TC_OK;

	if (mgrms->ekb_version != 0) {
		if (tc_mgms_ekb_getImage(&mgrms->ekb, mgrms->ekb_version, image, &size) != TC_OK) {
			result = tc_mgms_getInitialEKB(mgrms->ekb_version, TC_FALSE, &initial_ekb, &initial_size);
			if (result != TC_OK) {
				write_log(TC_LOG_ERR, "%s() failed. Can't get initial EKB.", __FUNCTION__);
				return result;
			}
			if ((u_int)initial_size <= (u_int)size) {
				memcpy(image, initial_ekb, initial_size);
				size = initial_size;
				result = tc_mgms_ekb_write_salfile(&mgrms->ekb);
				if (result == TC_OK) {
					result = tc_mgms_ekb_setImage(&mgrms->ekb, mgrms->ekb_version, image, &size);
				} else {
					write_log(TC_LOG_ERR, "%s() failed. Can't write device.sal.", __FUNCTION__);
				}
			} else {
				result = TC_ERR_SYSTEM_DATA;
			}
			free(initial_ekb);
			return result;
		}
		if (!tc_mgms_ekb_increment(image, size)) {
			result = TC_ERR_DEVICE_AUTH;
		} else {
			result = tc_mgms_ekb_setImage(&mgrms->ekb, mgrms->ekb_version, image, &size);
		}
		mgrms->ekb_version = 0;
	}
	return result;
}

/* Counts one track less on the EKB file ekb_version of the stick, deleting the file when no track is left. */
tc_result_t MGRMS_ReleaseEKB(MGRMS *mgrms, u_int ekb_version)
{
	int size = sizeof(ms_ekb);
	u_char *image = ms_ekb;
	tc_result_t result = TC_OK;

	if (ekb_version != 0) {
		result = tc_mgms_ekb_getImage(&mgrms->ekb, ekb_version, image, &size);
		if (result != TC_OK) {
			return result;
		}
		if (!tc_mgms_ekb_decrement(image, size)) {
			tc_mgms_ekb_delete(&mgrms->ekb, ekb_version);
		} else {
			result = tc_mgms_ekb_setImage(&mgrms->ekb, ekb_version, image, &size);
		}
		mgrms->ekb_version = 0;
	}
	return result;
}
