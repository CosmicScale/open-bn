/*
 * Steps of the check-out to a Memory Card (VMC) and of the check-in from it.
 */
#include <sys/types.h>
#include <sys/time.h>
#include <time.h>
#include <string.h>
#include <netinet/in.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_error_map.h"
#include "pdlcm.h"
#include "vmc_co.h"
#include "falcon_utils.h"
#include "vmc_utils.h"

static u_int timetofattime(struct tm *tm);

/* Reads the identity, the free space and the next file number of the device of context. */
tc_result_t vmc_co_init(vmc_checkout_context_t *context)
{
	int fd = context->pd.fd;
	VMCDeviceInfo info;
	vmc_co_data_t *data = &context->data;

	memset(&info, 0, sizeof(info));
	if (!VMCDeviceInfoRead(fd, &info)) {
		write_log(TC_LOG_ERR, "%s() %d VMCDeviceInfoRead()", __FUNCTION__, __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	memcpy(data->mgid, info.mgid, sizeof(data->mgid));
	if (info.version - 1 > 0) {
		strcpy(context->data.pd_id, "vmc_t");
		if (VMCReadClock(fd) < 0) { /* NOTE: bug: the clock is unsigned, the test is never true */
			write_log(TC_LOG_ERR, "%s() %d VMCReadClock() error", __FUNCTION__, __LINE__);
			return TC_ERR_DEVICE_IO;
		}
	} else
		strcpy(context->data.pd_id, "vmc");
	data->fno = VMCFileCount(fd);
	if (data->fno < 0) {
		write_log(TC_LOG_ERR, "%s() %d VMCFileCount() fno = %d", __FUNCTION__, __LINE__, data->fno);
		return TC_ERR_DEVICE_IO;
	}
	data->fno++;
	data->space = VMCFileSpace(fd);
	if (data->space < 0) { /* NOTE: bug: space is unsigned, the test is never true */
		write_log(TC_LOG_ERR, "%s() %d Can't read vmc file space.", __FUNCTION__, __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	return TC_OK;
}

/* The mutual authentication of the check-out with the device of context. */
tc_result_t vmc_co_auth(vmc_checkout_context_t *context)
{
	int fd = context->pd.fd;
	lcm_vmc_co_cont_t cont;
	VMCCommand command;
	tc_result_t result;

	cont.pd_id_p = context->data.pd_id;
	if ((result = tc_error_map(lcm_vmc_co_auth_step1(&cont, &context->data.drm_data), "lcm_vmc_co_auth_step1()"))
	    != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d lcm_vmc_co_auth_step1() tc_result_t = %d", __FUNCTION__, __LINE__,
		    result);
		return result;
	}
	memset(&command, 0, sizeof(command));
	command.type = VMC_AUTH_REQ;
	command.length = htonl(24);
	memcpy(command.data, cont.random, sizeof(cont.random));
	command.data[23] = cont.generation;
	if (!VMCSendCommand(fd, &command)) {
		write_log(TC_LOG_ERR, "%s() %d VMCSendCommand() Failed to send Checkout challenge.", __FUNCTION__,
		    __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	memset(&command, 0, sizeof(command));
	command.type = VMC_AUTH_ACK;
	command.length = htonl(40);
	if (!VMCReceiveCommand(fd, &command)) {
		write_log(TC_LOG_ERR, "%s() %d VMCReceiveCommand() Failed to receive checkout response.", __FUNCTION__,
		    __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	memcpy(cont.response, command.data, sizeof(cont.response) + sizeof(cont.seed));
	if ((result = tc_error_map(lcm_vmc_co_auth_step2(context->data.mgid, &cont, &context->data.drm_data),
	         "lcm_vmc_co_auth_step2()"))
	    != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d lcm_vmc_co_auth_step2() tc_result_t = %d", __FUNCTION__, __LINE__,
		    result);
		return result;
	}
	memset(&command, 0, sizeof(command));
	command.type = VMC_CONTENTS_KEY_IND;
	command.length = htonl(32);
	memcpy(command.data, cont.cid_ckey, sizeof(cont.cid_ckey));
	if (!VMCSendCommand(fd, &command)) {
		write_log(TC_LOG_ERR, "%s() %d VMCSendCommand() Failed to send Checkout challenge.", __FUNCTION__,
		    __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	return TC_OK;
}

/* Fills the header of the file of the track and writes it to the device, before the data of the track. */
tc_result_t vmc_co_send_data_prepare(vmc_checkout_context_t *context, vmc_track_name_t *name, VMCFileInfo *vmch)
{
	int fd = context->pd.fd;
	vmc_co_data_t *data = &context->data;
	struct timeval tv;
	tc_result_t result;

	vmch->format = 1;
	vmch->size = htonl(data->total_size - VMC_HEADER_SIZE);
	gettimeofday(&tv, NULL);
	vmch->time = htonl(timetofattime(localtime(&tv.tv_sec)));
	vmch->duration = htonl(context->mqt_context->mqt_info.duration / 1000);
	vmch->unk_34 = 0xFFFF;
	vmch->kbps = htons(data->at3_param.kbps);
	strcpy(vmch->codec, "AT3");
	vmch->joint_stereo = htons(data->at3_param.joint_stereo);
	if (data->at3_param.joint_stereo)
		vmch->frame_size = htons(data->at3_param.su_size);
	else
		vmch->frame_size = htons(data->at3_param.su_size * 2);
	if (name->half_title != NULL) {
		strcpy(vmch->title, name->half_title);
		data->name_set[0] = TC_TRUE;
	} else if (name->title != NULL) {
		strcpy(vmch->title, name->title);
		data->name_set[1] = TC_TRUE;
	}
	if (name->artist != NULL) {
		strcpy(vmch->artist, name->artist);
		data->name_set[2] = TC_TRUE;
	}
	if (name->album != NULL) {
		strcpy(vmch->album, name->album);
		data->name_set[3] = TC_TRUE;
	}
	if (name->genre != NULL) {
		strcpy(vmch->genre, name->genre);
		data->name_set[4] = TC_TRUE;
	}
	if (name->comment != NULL) {
		strcpy(vmch->comment, name->comment);
		data->name_set[5] = TC_TRUE;
	}
	if ((result = tc_error_map(lcm_vmc_get_null_padding(data->iv, data->padding, &data->drm_data),
	         "lcm_vmc_get_null_padding()"))
	    != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d lcm_vmc_get_null_padding() tc_result_t = %d", __FUNCTION__, __LINE__,
		    result);
		return result;
	}
	if (!VMCWriteFileStart(fd, data->fno, data->total_size)) {
		write_log(TC_LOG_ERR, "%s() %d VMCWriteFileStart() error.", __FUNCTION__, __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	if (!VMCWriteFileBlock(fd, (u_char *)vmch, sizeof(*vmch), 0)) {
		write_log(TC_LOG_ERR, "%s() %d VMCWriteFileBlock() error.", __FUNCTION__, __LINE__);
		vmc_cancel_vmc_progress(&context->pd);
		return TC_ERR_DEVICE_IO;
	}
	data->sent_size = VMC_HEADER_SIZE;
	data->header_size = VMC_HEADER_SIZE;
	data->header_offset = VMC_HEADER_SIZE;
	return TC_OK;
}

/*
 * Encrypts the size bytes at data and writes them to the file of the track on the device; the last block is first
 * padded up to the size of the file.
 */
tc_result_t vmc_co_send_data(vmc_checkout_context_t *context, u_char *data, int *size_p)
{
	int fd = context->pd.fd;
	vmc_co_data_t *co_data = &context->data;
	u_char iv[8];
	int last;
	tc_result_t result;

	if (*size_p != 0) {
		memcpy(iv, data + *size_p - sizeof(iv), sizeof(iv));
		if ((result =
		            tc_error_map(lcm_vmc_get_vmc_data(data, *size_p, context->data.iv, &context->data.drm_data),
		                "lcm_vmc_get_vmc_data()"))
		    != TC_OK) {
			write_log(TC_LOG_ERR, "%s() %d lcm_vmc_get_vmc_data() tc_result_t = %d", __FUNCTION__, __LINE__,
			    result);
			return result;
		}
		memcpy(co_data->iv, iv, sizeof(iv));
	}
	last = 0;
	while (*size_p < VMC_CO_BLOCK_MAX) {
		if (co_data->sent_size + *size_p >= co_data->total_size) {
			last = 1;
			break;
		}
		memcpy(data + *size_p, co_data->padding, sizeof(co_data->padding));
		*size_p += sizeof(co_data->padding);
	}
	if (!VMCWriteFileBlock(fd, data, *size_p, last)) {
		write_log(TC_LOG_ERR, "%s() %d VMCWriteFileBlock() error", __FUNCTION__, __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	return TC_OK;
}

/* Reads the identity of the device and removes from it the files of the content of track. */
tc_result_t vmc_ci_init(tc_pd_t *pd_p, struct falcon_track *track)
{
	int fd = pd_p->fd;
	union {
		VMCDeviceInfo device;
		VMCFileInfo file;
	} info;
	int fno;
	int count;

	memset(&info, 0, sizeof(info));
	if (!VMCDeviceInfoRead(fd, &info.device)) {
		write_log(TC_LOG_ERR, "%s() %d VMCDeviceInfoRead() error", __FUNCTION__, __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	memcpy(track->mgid, info.device.mgid, sizeof(track->mgid));
	if (info.device.version - 1 > 0) {
		strcpy(track->pd_id, "vmc_t");
		VMCReadClock(fd);
	} else
		strcpy(track->pd_id, "vmc");
	if ((count = VMCFileCount(fd)) < 0) {
		write_log(TC_LOG_ERR, "%s() %d VMCFileCount() error", __FUNCTION__, __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	if (count == 0)
		return TC_OK;
	for (fno = 1; fno < count + 1; fno++) {
		if (!VMCReadFileInfo(fd, fno, &info.file)) {
			write_log(TC_LOG_ERR, "%s() %d VMCReadFileInfo() error", __FUNCTION__, __LINE__);
			return TC_ERR_DEVICE_IO;
		}
		if (memcmp(track->content_id, info.file.content_id, sizeof(track->content_id)) == 0) {
			if (!VMCDeleteFile(fd, fno)) {
				write_log(TC_LOG_ERR, "%s() %d VMCDeleteFile() error", __FUNCTION__, __LINE__);
				return TC_ERR_DEVICE_IO;
			}
			if ((count = VMCFileCount(fd)) < 0) {
				write_log(TC_LOG_ERR, "%s() %d VMCFileCount() error", __FUNCTION__, __LINE__);
				return TC_ERR_DEVICE_IO;
			}
			if (count == 0)
				return TC_OK;
			fno = 0;
		}
	}
	return TC_OK;
}

/* The mutual authentication of the check-in of track with the device of pd_p. */
tc_result_t vmc_ci_auth(tc_pd_t *pd_p, struct falcon_track *track)
{
	int fd = pd_p->fd;
	lcm_vmc_ci_cont_t cont;
	VMCCommand command;
	tc_result_t result;

	cont.pd_id_p = track->pd_id;
	cont.content_id_p = track->content_id;
	cont.vmc_id_p = track->mgid;
	if ((result = tc_error_map(lcm_vmc_ci_auth_step1(&cont, &track->drm_data), "lcm_vmc_ci_auth_step1()"))
	    != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d lcm_vmc_ci_auth_step1() tc_result_t = %d", __FUNCTION__, __LINE__,
		    result);
		return result;
	}
	memset(&command, 0, sizeof(command));
	command.type = VMC_CHECK_CONTENTS_REQ;
	command.length = htonl(40);
	memcpy(command.data, cont.random, sizeof(cont.random));
	memcpy(command.data + sizeof(cont.random), track->content_id, sizeof(track->content_id));
	command.data[39] = cont.generation;
	if (!VMCSendCommand(fd, &command)) {
		write_log(TC_LOG_ERR, "%s() %d VMCSendCommand()", __FUNCTION__, __LINE__);
		return result; /* NOTE: bug: result is TC_OK here, the failure is not reported */
	}
	memset(&command, 0, sizeof(command));
	command.type = VMC_CHECK_CONTENTS_ACK;
	command.length = htonl(24);
	if (!VMCReceiveCommand(fd, &command)) {
		write_log(TC_LOG_ERR, "%s() %d VMCRecieveCommand()", __FUNCTION__, __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	memcpy(cont.response, command.data, sizeof(cont.response));
	if ((result = tc_error_map(lcm_vmc_ci_auth_step2(&cont, &track->drm_data), "lcm_vmc_ci_auth_step2()"))
	    != TC_OK) {
		write_log(TC_LOG_ERR, "%s() %d lcm_vmc_ci_auth_step2() tc_result_t = %d", __FUNCTION__, __LINE__,
		    result);
		return result;
	}
	return TC_OK;
}

/*
 * The time *tm in the format of the FAT file system: seconds / 2, minutes, hours, day, month and years since 1980
 * from bit 0 up. Leaves *tm with the month from 1 and the year from 1980.
 */
static u_int timetofattime(struct tm *tm)
{
	u_int fattime;

	tm->tm_year -= 80;
	tm->tm_mon++;
	fattime = tm->tm_sec / 2 & 0x1F;
	fattime |= (tm->tm_min & 0x3F) << 5;
	fattime |= (tm->tm_hour & 0x1F) << 11;
	fattime |= (tm->tm_mday & 0x1F) << 16;
	fattime |= (tm->tm_mon & 0xF) << 21;
	fattime |= tm->tm_year << 25;
	return fattime;
}

/* Stops the transfer in progress on the device. */
tc_result_t vmc_cancel_vmc_progress(tc_pd_t *pd)
{
	if (!VMCReadWriteStop(pd->fd)) {
		write_log(TC_LOG_ERR, "%s() %d VMCReadWriteStop() error", __FUNCTION__, __LINE__);
		return TC_ERR_DEVICE_IO;
	}
	return TC_OK;
}
