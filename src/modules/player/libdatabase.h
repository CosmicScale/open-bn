/*
 * libdatabase.c: the music database of the jukebox (/opt1/database/sqlite/music.db, table scei_jukebox), an SQLite
 * database of the tracks and albums of /opt2/MusicCh/contents.
 */

#ifndef LIBDATABASE_H
#define LIBDATABASE_H

#ifdef __cplusplus
extern "C" {
#endif

struct dirent;

int dbSalvageDirectories(char *dir, struct dirent ***namelist);
int dbSalvageContents(void);
int dbDeleteContents(void);
int database_init(void);
int database_close(void);
int database_method(char *table, char *method, char *data, char *where);
int database_getvalue(char *buf, int size, int row, int col);
void free_db_memory(void);

#ifdef __cplusplus
}
#endif

#endif
