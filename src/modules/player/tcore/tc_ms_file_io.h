/*
 * The files of a memory stick, read and written through a temporary copy on the hard disk (tc_ms_file_io.c).
 */
#ifndef TC_MS_FILE_IO_H
#define TC_MS_FILE_IO_H

#include <stdio.h>
#include <sys/time.h>

#include "tc_msio_sub.h"

/*
 * The flags of tc_ms_open_file(): an access mode and, with TC_MS_O_RDWR, the creation flags. TC_MS_O_RDONLY reads
 * the output of mcopy through a temporary copy that can be sought, TC_MS_O_STREAM reads it directly, TC_MS_O_RDWR
 * works on a temporary copy that tc_ms_close_file() writes back.
 */
#define TC_MS_O_RDONLY 0
#define TC_MS_O_STREAM 1
#define TC_MS_O_RDWR 2
#define TC_MS_O_ACCMODE 0x03
#define TC_MS_O_CREAT 0x10
#define TC_MS_O_TRUNC 0x20

/* The temporary copy of the file. */
#define TC_MS_TEMPFILE "/opt1/MusicCh/openmg/.tempmsio"

/* The whence of tc_ms_seek_file(). */
typedef enum {
	TC_MS_SEEK_SET,
	TC_MS_SEEK_CUR,
	TC_MS_SEEK_END
} tc_ms_whence_t;

/* An open file of the memory stick. */
typedef struct {
	/* 0x0000 */ char path[TC_MSSUB_PATH_MAX + 1]; /* the path with its drive */
	/* 0x1004 */ int mode;                         /* TC_MS_O_RDONLY, TC_MS_O_STREAM or TC_MS_O_RDWR */
	/* 0x1008 */ int fd;                           /* the temporary copy, -1 without one */
	/* 0x100c */ FILE *fp;                         /* the output of mcopy, NULL without one */
	/* 0x1010 */ int attr;                         /* the attributes (TC_MSSUB_ATTR_*) */
	/* 0x1014 */ char name[18];                    /* the entry of mdir at the opening, empty for a new file */
	/* 0x1028 */ int size;                         /* the size at the opening */
	/* 0x102c */ int written;                      /* 1 when the copy has to be written back */
	/* 0x1030 */ int error;                        /* the first error, then returned by every call */
	/* 0x1034 */ unsigned int pos;                 /* the position in the temporary copy */
	/* 0x1038 */ int copied;                       /* the bytes of the temporary copy */
	/* 0x103c */ struct timeval time;              /* the time of the last check of the file */
} tc_ms_file_t;

int tc_ms_open_file(int unit, const char *path, int flags, tc_ms_file_t **file);
int tc_ms_read_file(tc_ms_file_t *file, void *data, int *size);
int tc_ms_write_file(tc_ms_file_t *file, const void *data, int *size);
int tc_ms_seek_file(tc_ms_file_t *file, int *offset, tc_ms_whence_t whence);
int tc_ms_close_file(tc_ms_file_t *file);

#endif /* TC_MS_FILE_IO_H */
