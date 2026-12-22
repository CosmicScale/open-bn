/*
 * The playback list of a MagicGate memory stick: the file numbers of the tracks checked out to it, kept in order
 * and without gaps.
 */
#include <sys/types.h>
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "tc_misc.h"
#include "tc_mgekb_utils.h"
#include "pblist.h"

/* The file of the list, and what its header holds. */
#define PBLIST_FILE "/HIFI/PBLIST.MSF"
#define PBLIST_MAGIC 0x544c2d30 /* "TL-0" */
#define PBLIST_VERSION 0x15
#define PBLIST_ID 0x100

/* Sets up pblist for the playback list of the memory stick in the drive unit. */
void Pblist_create(Pblist *pblist, int unit)
{
	strcpy(pblist->path, PBLIST_FILE);
	pblist->magic = PBLIST_MAGIC;
	pblist->id = PBLIST_ID;
	pblist->unit = unit;
}

/* Makes pblist an empty list. */
int Pblist_init(Pblist *pblist)
{
	memset(&pblist->file, 0, sizeof(pblist->file));
	memset(pblist->file.content_key, 0xff, sizeof(pblist->file.content_key));
	memset(pblist->file.unk_338, 0xff, sizeof(pblist->file.unk_338));
	BE_Write4(pblist->file.tail_magic, pblist->magic);
	BE_Write4(pblist->file.magic, pblist->magic);
	BE_Write2(pblist->file.version, PBLIST_VERSION);
	BE_Write2(pblist->file.tail_version, PBLIST_VERSION);
	BE_Write2(pblist->file.id, pblist->id);
	return TC_TRUE;
}

/* Reads the list from the memory stick. Returns TC_FALSE if it cannot be read whole. */
int Pblist_load(Pblist *pblist)
{
	tc_ms_file_t *file;
	int size = sizeof(pblist->file);
	int ret = TC_TRUE;

	if (tc_ms_open_file(pblist->unit, pblist->path, TC_MS_O_RDONLY, &file) != 0) {
		return TC_FALSE;
	}
	if (tc_ms_read_file(file, (u_char *)&pblist->file, &size) != 0 || size != sizeof(pblist->file)) {
		write_log(TC_LOG_ERR, "%s() failed read PBLIST file.", __FUNCTION__);
		ret = TC_FALSE;
	}
	if (tc_ms_close_file(file) != 0) {
		write_log(TC_LOG_ERR, "%s() failed close PBLIST file.", __FUNCTION__);
		ret = TC_FALSE;
	}
	return ret;
}

/* Writes the list to the memory stick, as a new version of it if update. */
int Pblist_save(Pblist *pblist, int update)
{
	int ret = TC_TRUE;
	tc_ms_file_t *file;
	int size = sizeof(pblist->file);

	if (update) {
		BE_Write4((u_char *)&pblist->file.update_count, BE_Read4((u_char *)&pblist->file.update_count) + 1);
		pblist->file.tail_update_count = pblist->file.update_count;
	}
	if (tc_ms_open_file(pblist->unit, pblist->path, TC_MS_O_RDWR | TC_MS_O_CREAT | TC_MS_O_TRUNC, &file) != 0) {
		return TC_FALSE;
	}
	if (tc_ms_write_file(file, (u_char *)&pblist->file, &size) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. write PBLIST file.", __FUNCTION__);
		ret = TC_FALSE;
	}
	if (tc_ms_close_file(file) != 0) {
		write_log(TC_LOG_ERR, "%s() failed. close  PBLIST file.", __FUNCTION__);
		ret = TC_FALSE;
	}
	return ret;
}

/* Adds the file number fno at the end of the list, once. */
int Pblist_reg(Pblist *pblist, int fno)
{
	int nfno;

	Pblist_unreg(pblist, fno);
	nfno = BE_Read2(pblist->file.nfno);
	if (nfno >= PBLIST_MAX_FNO) {
		write_log(TC_LOG_ERR, "%s() failed. PBLIST is FULL. ", __FUNCTION__);
		return TC_FALSE;
	}
	BE_Write2((u_char *)&pblist->file.fno[nfno], fno);
	BE_Write2(pblist->file.nfno, nfno + 1);
	return TC_TRUE;
}

/*
 * Removes the file number fno from the list, closing the gap. The content key is reset when the first track of
 * the list is removed.
 */
int Pblist_unreg(Pblist *pblist, int fno)
{
	int nfno = 0;
	int i;
	int j;
	int val;

	for (i = 0; i < PBLIST_MAX_FNO; i++) {
		val = BE_Read2((u_char *)&pblist->file.fno[i]);
		if (val == 0 || val == fno) {
			if (i == 0 && val == fno) {
				if (Pblist_setContentKey(pblist) == TC_FALSE) {
					return TC_FALSE;
				}
			}
			break;
		}
		nfno++;
	}
	for (j = i + 1; j <= PBLIST_MAX_FNO; j++) {
		val = BE_Read2((u_char *)&pblist->file.fno[j]);
		if (val == 0) {
			continue;
		}
		if (val == fno) {
			continue;
		}
		if (j < PBLIST_MAX_FNO) {
			pblist->file.fno[i] = pblist->file.fno[j];
		} else {
			pblist->file.fno[i] = 0;
		}
		i++;
		nfno++;
	}
	for (; i < PBLIST_MAX_FNO; i++) {
		pblist->file.fno[i] = 0;
	}
	if (nfno > PBLIST_MAX_FNO) {
		write_log(TC_LOG_WARNING, "%s() failed. Not found fno.[%d]", __FUNCTION__, fno);
		return TC_FALSE;
	}
	BE_Write2(pblist->file.nfno, nfno);
	return TC_TRUE;
}

/* Resets the content key of the list. */
int Pblist_setContentKey(Pblist *pblist)
{
	memset(pblist->file.content_key, 0xff, sizeof(pblist->file.content_key));
	return TC_TRUE;
}

/* Returns the lowest file number the list does not hold, or 0 if it holds them all. */
int Pblist_unusefno(Pblist *pblist)
{
	int fno;
	int i;

	for (fno = 1; fno <= PBLIST_MAX_FNO; fno++) {
		for (i = 0; i < PBLIST_MAX_FNO; i++) {
			if (BE_Read2((u_char *)&pblist->file.fno[i]) == fno) {
				break;
			}
		}
		if (i == PBLIST_MAX_FNO) {
			return fno;
		}
	}
	write_log(TC_LOG_ERR, "%s() failed. Not found unuse FNO.", __FUNCTION__);
	return 0;
}
