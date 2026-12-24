/*
 * libdatabase.c: the music database of the jukebox (/opt1/database/sqlite/music.db, table scei_jukebox), an SQLite
 * database of the tracks and albums of /opt2/MusicCh/contents.
 */

#ifndef LIBDATABASE_H
#define LIBDATABASE_H

#ifdef __cplusplus
extern "C" {
#endif

/* The bytes of a second of the PCM files: 44.1 kHz, 16-bit stereo. */
#define PCM_BYTES_PER_SEC 176400

/* How many times smaller than a PCM file its compressed copy is, at the least. */
#define PCM_PER_COMPRESSED 10

/* The column format of scei_jukebox: what an entry is. */
enum {
	DB_FORMAT_TRACK = 0, /* a track of the hard disk */
	DB_FORMAT_ALBUM = -1,
	DB_FORMAT_FAVORITE = -2, /* a list of favorites */
	DB_FORMAT_PD_LP = -3,    /* and below, a track of the portable device: ATRAC3 at another bitrate */
	DB_FORMAT_PD_LP2 = -4,   /* ATRAC3 at 105 kbps */
	DB_FORMAT_PD_LP4 = -5,   /* ATRAC3 at 66 kbps */
	DB_FORMAT_PD_SP = -6,    /* ATRAC1 stereo */
	DB_FORMAT_PD_MONO = -7,  /* ATRAC1 mono */
};

/* The folder of the albums: one folder for each disc, by its CDDB id, with one for each time it was ripped. */
#define CONTENTS_DIR "/opt2/MusicCh/contents"

#define DB_TRACKS_MAX 99 /* the tracks of an album */

struct dirent;
struct rtc_time;

void FormatLength(char *text, unsigned int size);
void ReadRtc(struct rtc_time *tm);
void DeleteTrackFiles(const char *dir, int track);
void DeleteAlbumFolder(const char *dir);

int dbSalvageDirectories(char *dir, struct dirent ***namelist);
int dbSalvageContents(void);
int dbDeleteContents(void);
int database_init(void);
int database_close(void);
int database_method(char *table, char *method, char *data, char *where);
int database_getvalue(char *buf, int size, int row, int col);

#ifdef __cplusplus
}
#endif

#endif
