/*
 * The SCSI commands of the MagicGate memory stick reader (the PD), sent through the old sg interface.
 */
#ifndef MGPDCMD_H
#define MGPDCMD_H

typedef struct {
	int agid;          /* the AGID byte of the last REPORT KEY (AGID in bits 7-6), -1 for none */
	int key_class;     /* byte 7 of REPORT KEY and SEND KEY */
	int struct_format; /* byte 7 of READ and SEND MS STRUCTURE */
	int fd;            /* the sg device */
	int unit;
	unsigned char unk_14[44];
	unsigned char sg_buf[4196]; /* struct sg_header, then the CDB and the data */
} mgpdcmd_t;

int handle_scsi_cmd(int fd, unsigned int cmd_len, unsigned int in_size, unsigned char *i_buff, unsigned int out_size,
    unsigned char *o_buff);
int MGPDCmd_Init(mgpdcmd_t *cmd, int fd, int unit, int version);
int MGPDCmd_SetVersion(mgpdcmd_t *cmd, int version);
int MGPDCmd_InitializeAGID(mgpdcmd_t *cmd);
int MGPDCmd_IsMediaExist(mgpdcmd_t *cmd);
int MGPDCmd_IsWriteProtected(mgpdcmd_t *cmd);
int MGPDCmd_ExecTestUnitReady(mgpdcmd_t *cmd);
int MGPDCmd_ExecInquiry(mgpdcmd_t *cmd, unsigned char *data);
int MGPDCmd_ExecSendKey(mgpdcmd_t *cmd, int key_format, unsigned char *data, unsigned int len);
int MGPDCmd_ExecReportKey(mgpdcmd_t *cmd, int key_format, unsigned char *data, unsigned int len);
int MGPDCmd_ExecReadMSStructure(mgpdcmd_t *cmd, unsigned char *data, unsigned int len);
int MGPDCmd_ExecSendMSStructure(mgpdcmd_t *cmd, unsigned char *data, unsigned int len);
int MGPDCmd_ExecModeSense10(mgpdcmd_t *cmd, int page, unsigned char *data, unsigned int len);
int MGPDCmd_ExecMemoryStickFormat(mgpdcmd_t *cmd);
int MGPDCmd_ExecInvalidAGID(mgpdcmd_t *cmd, int agid);
int MGPDCmd_ExecGetAGID(mgpdcmd_t *cmd);
int MGPDCmd_Exec(mgpdcmd_t *cmd, unsigned char *cdb, unsigned int cdb_len);
int MGPDCmd_ExecIn(mgpdcmd_t *cmd, unsigned char *cdb, unsigned int cdb_len, unsigned char *data, unsigned int len);
int MGPDCmd_ExecOut(mgpdcmd_t *cmd, unsigned char *cdb, unsigned int cdb_len, unsigned char *data, unsigned int len);

#endif /* MGPDCMD_H */
