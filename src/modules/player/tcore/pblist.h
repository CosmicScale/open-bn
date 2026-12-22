/*
 * The playback list of a MagicGate memory stick (/HIFI/PBLIST.MSF, pblist.c): a 16 KB file with the file numbers
 * of the tracks checked out to the stick. Its numbers are big-endian.
 */
#ifndef PBLIST_H
#define PBLIST_H

#include <sys/types.h>

/* The most tracks the list holds; their file numbers go from 1 to PBLIST_MAX_FNO. */
#define PBLIST_MAX_FNO 400

/* The image of the file. */
typedef struct {
	/* 0x0000 */ u_char magic[4];
	/* 0x0004 */ u_char unk_04[2];
	/* 0x0006 */ u_char version[2];
	/* 0x0008 */ u_int update_count; /* big-endian, as all the numbers of the file */
	/* 0x000C */ u_char unk_0C[10];
	/* 0x0016 */ u_char nfno[2]; /* the file numbers in fno */
	/* 0x0018 */ u_char id[2];
	/* 0x001A */ u_char unk_1A[0x30E];
	/* 0x0328 */ u_char content_key[8];
	/* 0x0330 */ u_char unk_330[8];
	/* 0x0338 */ u_char unk_338[8];
	/* 0x0340 */ u_char unk_340[16];
	/* 0x0350 */ u_short fno[PBLIST_MAX_FNO];
	/* 0x0670 */ u_char unk_670[0x3980];
	/* 0x3FF0 */ u_char tail_magic[4];
	/* 0x3FF4 */ u_char unk_3FF4[2];
	/* 0x3FF6 */ u_char tail_version[2];
	/* 0x3FF8 */ u_int tail_update_count; /* a copy of update_count */
	/* 0x3FFC */ u_char unk_3FFC[4];
} /* size = 0x4000 */ PblistFile;

/* The playback list of the memory stick in the drive unit. */
typedef struct {
	/* 0x0000 */ PblistFile file;
	/* 0x4000 */ char path[64];
	/* 0x4040 */ u_int magic;
	/* 0x4044 */ u_short id;
	/* 0x4048 */ int unit;
} /* size = 0x404C */ Pblist;

void Pblist_create(Pblist *pblist, int unit);
int Pblist_init(Pblist *pblist);
int Pblist_load(Pblist *pblist);
int Pblist_save(Pblist *pblist, int update);
int Pblist_reg(Pblist *pblist, int fno);
int Pblist_unreg(Pblist *pblist, int fno);
int Pblist_setContentKey(Pblist *pblist);
int Pblist_unusefno(Pblist *pblist);

#endif /* PBLIST_H */
