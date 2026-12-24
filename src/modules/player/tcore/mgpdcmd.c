/*
 * The SCSI commands of the MagicGate memory stick reader: TEST UNIT READY, INQUIRY, MODE SENSE, the key exchange
 * (REPORT KEY, SEND KEY) and the MagicGate structures, each built in a CDB and sent through the old sg interface.
 */
#include <string.h>
#include <unistd.h>
#include <scsi/sg.h>

#include "tc_log.h"
#include "mgpdcmd.h"

/* The old sg interface: a struct sg_header before the CDB, as in the SCSI Generic HOWTO. */
#define SCSI_OFF sizeof(struct sg_header)

/* The operation codes of the commands; the MagicGate structures use those of the DVD structures. */
#define SCSI_TEST_UNIT_READY 0x00
#define SCSI_INQUIRY 0x12
#define SCSI_MODE_SENSE_10 0x5a
#define SCSI_SEND_KEY 0xa3
#define SCSI_REPORT_KEY 0xa4
#define SCSI_READ_MS_STRUCTURE 0xad
#define SCSI_SEND_MS_STRUCTURE 0xbf

#define SCSI_SENSE_CURRENT_ERRORS 0x70 /* the response code of fixed-format sense data */
#define SCSI_MODE_PAGE_ALL 0x3f

/* The key formats of REPORT KEY. */
#define KEY_FORMAT_AGID 0x00
#define KEY_FORMAT_INVALIDATE_AGID 0x3f

int handle_scsi_cmd(int fd, unsigned int cmd_len, unsigned int in_size, unsigned char *i_buff, unsigned int out_size,
    unsigned char *o_buff)
{
	int status = 0;
	struct sg_header *sg_hd;

	/* safety checks */
	if (!cmd_len)
		return -1;
	if (!i_buff)
		return -1;
	if (SCSI_OFF + cmd_len + in_size > SG_BIG_BUFF)
		return -1;
	if (SCSI_OFF + out_size > SG_BIG_BUFF)
		return -1;

	if (!o_buff)
		out_size = 0;

	/* generic SCSI device header construction */
	sg_hd = (struct sg_header *)i_buff;
	sg_hd->reply_len = SCSI_OFF + out_size;
	sg_hd->twelve_byte = cmd_len == 12;
	sg_hd->result = 0;

	/* send command */
	status = write(fd, i_buff, SCSI_OFF + cmd_len + in_size);
	if (status < 0 || status != SCSI_OFF + cmd_len + in_size || sg_hd->result) {
		write_log(TC_LOG_ERR, "write(generic) result = 0x%x cmd = 0x%x\n", sg_hd->result, i_buff[SCSI_OFF]);
		return status;
	}

	if (!o_buff)
		o_buff = i_buff;
	memset(o_buff, 0, SCSI_OFF + out_size);

	/* retrieve result */
	status = read(fd, o_buff, SCSI_OFF + out_size);
	if (status < 0 || status != SCSI_OFF + out_size || sg_hd->result
	    || sg_hd->sense_buffer[0] == SCSI_SENSE_CURRENT_ERRORS) {
		write_log(TC_LOG_ERR, "read(generic) result = 0x%x cmd = 0x%x\n", sg_hd->result, o_buff[SCSI_OFF]);
		write_log(TC_LOG_ERR, "read(generic) sense %x %x %x %x %x %x %x %x %x %x %x %x %x %x %x %x\n",
		    sg_hd->sense_buffer[0], sg_hd->sense_buffer[1], sg_hd->sense_buffer[2], sg_hd->sense_buffer[3],
		    sg_hd->sense_buffer[4], sg_hd->sense_buffer[5], sg_hd->sense_buffer[6], sg_hd->sense_buffer[7],
		    sg_hd->sense_buffer[8], sg_hd->sense_buffer[9], sg_hd->sense_buffer[10], sg_hd->sense_buffer[11],
		    sg_hd->sense_buffer[12], sg_hd->sense_buffer[13], sg_hd->sense_buffer[14], sg_hd->sense_buffer[15]);
		return -1;
	}
	return 0;
}

int MGPDCmd_Init(mgpdcmd_t *cmd, int fd, int unit, int version)
{
	cmd->fd = fd;
	cmd->agid = -1;
	cmd->unit = unit;
	return MGPDCmd_SetVersion(cmd, version);
}

/* Version 1 and 2 of the reader take different key classes; any other version is refused with 0. */
int MGPDCmd_SetVersion(mgpdcmd_t *cmd, int version)
{
	switch (version) {
	case 1:
		cmd->key_class = 0xc0;
		cmd->struct_format = 0xc0;
		break;
	case 2:
		cmd->key_class = 0xbf;
		cmd->struct_format = 0xbf;
		break;
	default:
		version = 0;
		break;
	}
	return version;
}

/* Gets an AGID; when the reader has none free, invalidates the four AGIDs and asks again. */
int MGPDCmd_InitializeAGID(mgpdcmd_t *cmd)
{
	int i;

	if (MGPDCmd_ExecGetAGID(cmd))
		return 1;
	for (i = 0; i < 4; i++) {
		if (!MGPDCmd_ExecInvalidAGID(cmd, i << 6))
			return 0;
	}
	return MGPDCmd_ExecGetAGID(cmd);
}

/* TEST UNIT READY, tried five times. */
int MGPDCmd_IsMediaExist(mgpdcmd_t *cmd)
{
	int exist = 0;

	if (MGPDCmd_ExecTestUnitReady(cmd) || MGPDCmd_ExecTestUnitReady(cmd) || MGPDCmd_ExecTestUnitReady(cmd)
	    || MGPDCmd_ExecTestUnitReady(cmd) || MGPDCmd_ExecTestUnitReady(cmd))
		exist = 1;
	return exist;
}

/* The WP bit of the device-specific parameter in the mode parameter header. */
int MGPDCmd_IsWriteProtected(mgpdcmd_t *cmd)
{
	unsigned char data[8];
	int protect = 0;

	if (MGPDCmd_ExecModeSense10(cmd, SCSI_MODE_PAGE_ALL, data, sizeof(data)))
		protect = data[3] >> 7;
	return protect;
}

int MGPDCmd_ExecTestUnitReady(mgpdcmd_t *cmd)
{
	unsigned char cdb[6];

	memset(cdb, 0, sizeof(cdb));
	cdb[0] = SCSI_TEST_UNIT_READY;
	return MGPDCmd_Exec(cmd, cdb, sizeof(cdb));
}

int MGPDCmd_ExecInquiry(mgpdcmd_t *cmd, unsigned char *data)
{
	unsigned char cdb[6];
	unsigned int len = 0x38;

	memset(cdb, 0, sizeof(cdb));
	cdb[0] = SCSI_INQUIRY;
	cdb[4] = len;
	return MGPDCmd_ExecIn(cmd, cdb, sizeof(cdb), data, len);
}

int MGPDCmd_ExecSendKey(mgpdcmd_t *cmd, int key_format, unsigned char *data, unsigned int len)
{
	unsigned char cdb[12];

	memset(cdb, 0, sizeof(cdb));
	cdb[0] = SCSI_SEND_KEY;
	cdb[7] = cmd->key_class;
	cdb[8] = len >> 8;
	cdb[9] = len;
	cdb[10] = cmd->agid | key_format;
	return MGPDCmd_ExecOut(cmd, cdb, sizeof(cdb), data, len);
}

/* The formats that report an AGID or need none are sent with AGID 0. */
int MGPDCmd_ExecReportKey(mgpdcmd_t *cmd, int key_format, unsigned char *data, unsigned int len)
{
	unsigned char cdb[12];
	int agid;

	switch (key_format) {
	case KEY_FORMAT_AGID:
	case 0x1a:
	case 0x21:
		agid = 0;
		break;
	default:
		agid = cmd->agid;
		break;
	}
	memset(cdb, 0, sizeof(cdb));
	cdb[0] = SCSI_REPORT_KEY;
	cdb[7] = cmd->key_class;
	cdb[8] = len >> 8;
	cdb[9] = len;
	cdb[10] = agid | key_format;
	return MGPDCmd_ExecIn(cmd, cdb, sizeof(cdb), data, len);
}

int MGPDCmd_ExecReadMSStructure(mgpdcmd_t *cmd, unsigned char *data, unsigned int len)
{
	unsigned char cdb[12];

	memset(cdb, 0, sizeof(cdb));
	cdb[0] = SCSI_READ_MS_STRUCTURE;
	cdb[7] = cmd->struct_format;
	cdb[8] = len >> 8;
	cdb[9] = len;
	if (data == NULL)
		return MGPDCmd_Exec(cmd, cdb, sizeof(cdb));
	else
		return MGPDCmd_ExecIn(cmd, cdb, sizeof(cdb), data, len);
}

int MGPDCmd_ExecSendMSStructure(mgpdcmd_t *cmd, unsigned char *data, unsigned int len)
{
	unsigned char cdb[12];

	memset(cdb, 0, sizeof(cdb));
	cdb[0] = SCSI_SEND_MS_STRUCTURE;
	cdb[7] = cmd->struct_format;
	cdb[8] = len >> 8;
	cdb[9] = len;
	if (data == NULL)
		return MGPDCmd_Exec(cmd, cdb, sizeof(cdb));
	else
		return MGPDCmd_ExecOut(cmd, cdb, sizeof(cdb), data, len);
}

int MGPDCmd_ExecModeSense10(mgpdcmd_t *cmd, int page, unsigned char *data, unsigned int len)
{
	unsigned char cdb[10];

	memset(cdb, 0, sizeof(cdb));
	cdb[0] = SCSI_MODE_SENSE_10;
	cdb[2] = page;
	cdb[7] = len >> 8;
	cdb[8] = len;
	return MGPDCmd_ExecIn(cmd, cdb, sizeof(cdb), data, len);
}

/* A vendor command: 0xfa with the signature "MGfmt". */
int MGPDCmd_ExecMemoryStickFormat(mgpdcmd_t *cmd)
{
	unsigned char cdb[12] = { 0xfa, 0x00, 0xa0, 'M', 'G', 'f', 'm', 't' };

	return MGPDCmd_Exec(cmd, cdb, sizeof(cdb));
}

/* REPORT KEY with the key format that invalidates the AGID. */
int MGPDCmd_ExecInvalidAGID(mgpdcmd_t *cmd, int agid)
{
	unsigned char cdb[12];

	memset(cdb, 0, sizeof(cdb));
	cdb[0] = SCSI_REPORT_KEY;
	cdb[7] = cmd->key_class;
	cdb[10] = agid | KEY_FORMAT_INVALIDATE_AGID;
	return MGPDCmd_Exec(cmd, cdb, sizeof(cdb));
}

int MGPDCmd_ExecGetAGID(mgpdcmd_t *cmd)
{
	unsigned char data[8];

	if (MGPDCmd_ExecReportKey(cmd, KEY_FORMAT_AGID, data, sizeof(data))) {
		cmd->agid = data[7];
		return 1;
	}
	cmd->agid = -1;
	return 0;
}

/* A command without data. */
int MGPDCmd_Exec(mgpdcmd_t *cmd, unsigned char *cdb, unsigned int cdb_len)
{
	memset(cmd->sg_buf, 0, sizeof(cmd->sg_buf));
	memcpy(cmd->sg_buf + SCSI_OFF, cdb, cdb_len);
	return handle_scsi_cmd(cmd->fd, cdb_len, 0, cmd->sg_buf, 0, NULL) == 0;
}

/* A command that reads len bytes to data. */
int MGPDCmd_ExecIn(mgpdcmd_t *cmd, unsigned char *cdb, unsigned int cdb_len, unsigned char *data, unsigned int len)
{
	int status;

	memset(cmd->sg_buf, 0, sizeof(cmd->sg_buf));
	memcpy(cmd->sg_buf + SCSI_OFF, cdb, cdb_len);
	status = handle_scsi_cmd(cmd->fd, cdb_len, 0, cmd->sg_buf, len, cmd->sg_buf);
	memcpy(data, cmd->sg_buf + SCSI_OFF, len);
	return status == 0;
}

/* A command that writes len bytes of data after the CDB. */
int MGPDCmd_ExecOut(mgpdcmd_t *cmd, unsigned char *cdb, unsigned int cdb_len, unsigned char *data, unsigned int len)
{
	memset(cmd->sg_buf, 0, sizeof(cmd->sg_buf));
	memcpy(cmd->sg_buf + SCSI_OFF, cdb, cdb_len);
	memcpy(cmd->sg_buf + SCSI_OFF + cdb_len, data, len);
	return handle_scsi_cmd(cmd->fd, cdb_len, len, cmd->sg_buf, 0, NULL) == 0;
}
