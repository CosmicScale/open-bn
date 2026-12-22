/*
 * The music database of the jukebox: the SQLite database /opt1/database/sqlite/music.db with the table scei_jukebox
 * of the tracks and albums of /opt2/MusicCh/contents. database_method builds and runs one statement; the rows of a
 * SELECT are collected in DB_Music, where database_getvalue reads them.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <linux/rtc.h>
#include "sqlite.h"
#include "modules/player/libdatabase.h"
#include "modules/player/musictext.h"

/* Debug output, compiled out. */
#define DPRINTF(x)

#define DB_FILE "/opt1/database/sqlite/music.db"
#define DB_TABLE "scei_jukebox"
#define CONTENTS_DIR "/opt2/MusicCh/contents"

/* The bytes of a second of the PCM files: 44.1 kHz, 16-bit stereo. */
#define PCM_BYTES_PER_SEC 176400

#define DB_MAX_COLUMNS 25
#define DB_VALUE_SIZE 512
#define DB_ROWS_STEP 1000 /* the rows are allocated 1000 at a time */

/* One row of a SELECT. */
typedef struct {
	int ncols;
	char cols[DB_MAX_COLUMNS][DB_VALUE_SIZE];
} DB_ROW;

/* The rows of the last SELECT. */
typedef struct {
	char valid; /* 1: rows holds the rows of an earlier statement, to free */
	int count;
	int reserved;
	DB_ROW *rows;
} DB_MUSIC;

static sqlite *sConn = NULL;
static int sResult = 0;
static int sDatabaseInitFlag = 0;
static char *errmsg;
static DB_MUSIC DB_Music;

static int call_back(void *arg, int argc, char **argv, char **colnames)
{
	int i;

	for (i = 0; i < argc; i++)
		DPRINTF(("%s = %s\n", colnames[i], argv[i] ? argv[i] : "NULL"));
	return 0;
}

static int call_back_getversion(void *arg, int argc, char **argv, char **colnames)
{
	int ret = 0;

	if (arg == NULL)
		return -1;
	if (argv[0] != NULL)
		*(int *)arg = atoi(argv[0]);
	else
		ret = -1;
	return ret;
}

/* Appends a row of a SELECT to DB_Music. */
static int call_back_db(void *arg, int argc, char **argv, char **colnames)
{
	DB_MUSIC *db;
	int n, i;
	DB_ROW *rows;

	if (DB_Music.valid == 1 && DB_Music.rows != NULL) {
		free(DB_Music.rows);
		DB_Music.rows = NULL;
	}
	DB_Music.valid = 0;
	if (argv[0] == NULL)
		return -1;
	db = &DB_Music;
	n = db->count;
	if (n % DB_ROWS_STEP == 0) {
		if (n == 0)
			rows = malloc(sizeof(DB_ROW) * DB_ROWS_STEP);
		else
			rows = realloc(db->rows, sizeof(DB_ROW) * DB_ROWS_STEP * (n / DB_ROWS_STEP + 1));
		if (rows == NULL)
			return -1;
		db->rows = rows;
		if (DB_Music.rows == NULL)
			return -1;
	}
	for (i = 0; i < argc; i++)
		strcpy(DB_Music.rows[n].cols[i], argv[i] ? argv[i] : "");
	DB_Music.rows[n].ncols = argc;
	DB_Music.count++;
	return 0;
}

static int SQLITE_EXEC(char *sql)
{
	int ret;

	ret = sqlite_exec(sConn, sql, call_back, NULL, &errmsg);
	sResult = 0;
	return ret == 0 ? 0 : -1;
}

/* Creates the tables of a new database. */
static void database_init_first(void)
{
	char jukebox[] = "CREATE TABLE SCEI_Jukebox (    version         INT2 DEFAULT 1, "
	                 "    url             VARCHAR, "
	                 "    trackno         INTEGER, "
	                 "    discid          CHAR(8), "
	                 "    language        INT2 DEFAULT 0, "
	                 "    albumname       VARCHAR DEFAULT 'Unknown title', "
	                 "    albumname2      VARCHAR DEFAULT 'Unknown title', "
	                 "    songname        VARCHAR DEFAULT 'Unknown title', "
	                 "    songname2       VARCHAR DEFAULT 'Unknown title', "
	                 "    artistname      VARCHAR DEFAULT 'Unknown Artist', "
	                 "    artistname2     VARCHAR DEFAULT 'Unknown Artist', "
	                 "    length          TIME, "
	                 "    datasize        INTEGER, "
	                 "    playtimes       INTEGER DEFAULT 0, "
	                 "    checkouttimes   INTEGER DEFAULT 0, "
	                 "    importdate      TIMESTAMP, "
	                 "    lastplaydate    TIMESTAMP, "
	                 "    genre           VARCHAR, "
	                 "    format          INT2, "
	                 "    usagerule       VARCHAR, "
	                 "    album_no        INTEGER   )";
	char pd[] = "CREATE TABLE SCEI_Jukebox_pd (    version         INT2 DEFAULT 1, "
	            "   pdtype          INT2, "
	            "    contenturi      VARCHAR, "
	            "    usageruleuri    VARCHAR, "
	            "    mgid            CHAR(32), "
	            "    fileno          INTEGER, "
	            "    hashid          CHAR(16), "
	            "    contentid       CHAR(40)   )";
	char favorite[] = "CREATE TABLE SCEI_Jukebox_favorite_color ( \t  version         INT2 DEFAULT 1, "
	                  "\t  url             VARCHAR, "
	                  "\t  favorite        INT2, "
	                  "\t  entrydate       TIMESTAMP \t  )";

	SQLITE_EXEC(jukebox);
	SQLITE_EXEC(pd);
	SQLITE_EXEC(favorite);
	DB_Music.valid = 1;
}

/* Brings a database of an older version up to version 2. */
static void database_init_update(int version)
{
	int i;

	if (version == 0) {
		char *update1[] = {
			"ALTER TABLE SCEI_Jukebox ADD album_no INTEGER",
			"UPDATE SCEI_Jukebox SET version = 1",
			"UPDATE SCEI_Jukebox_pd SET version = 1",
			"CREATE TABLE SCEI_Jukebox_favorite_color ( \t  \t\t    version         INT2 DEFAULT 1, "
			"\t  \t \t    url             VARCHAR, "
			"\t  \t\t    favorite        INT2, "
			"\t  \t\t    entrydate       TIMESTAMP \t  \t\t    )",
			NULL,
		};

		SQLITE_EXEC("BEGIN");
		for (i = 0; update1[i] != NULL; i++)
			SQLITE_EXEC(update1[i]);
	}
	if (version < 2) {
		char *update2[] = {
			"ALTER TABLE SCEI_Jukebox RENAME COLUMN songname TO title",
			"ALTER TABLE SCEI_Jukebox RENAME COLUMN importdate TO create_date",
			"ALTER TABLE SCEI_Jukebox RENAME COLUMN url TO uri",
			"ALTER TABLE SCEI_Jukebox_favorite_color RENAME COLUMN url TO uri",
			"UPDATE SCEI_Jukebox SET version = 2",
			"UPDATE SCEI_Jukebox_pd SET version = 2",
			"UPDATE SCEI_Jukebox_favorite_color SET version = 2",
			NULL,
		};

		SQLITE_EXEC("BEGIN");
		for (i = 0; update2[i] != NULL; i++)
			SQLITE_EXEC(update2[i]);
		SQLITE_EXEC("COMMIT");
	}
}

/* Adds to the database the tracks found in the album directories of CONTENTS_DIR, and an entry for each album. */
int dbSalvageContents(void)
{
	char dir[1025], pcm[1025], mqt[1025];
	struct stat pcmStat, mqtStat;
	char values[3073];
	char length[32], date[32];
	struct dirent **discs, **albums;
	int ndiscs, nalbums, i, j, track, found;
	int albumNo = 1;
	int tracks;
	unsigned int secs, total;
	int hour, min, sec;

	ndiscs = scandir(CONTENTS_DIR, &discs, NULL, alphasort);
	if (ndiscs < 0)
		return 1;
	LoadMusicTexts(0);
	for (i = 2; i < ndiscs; i++) {
		sprintf(dir, "%s/%s", CONTENTS_DIR, discs[i]->d_name);
		nalbums = scandir(dir, &albums, NULL, alphasort);
		for (j = 2; j < nalbums; j++) {
			found = 0;
			total = 0;
			tracks = 0;
			for (track = 1; track < 100; track++) {
				sprintf(pcm, "%s/%s/track%02d.pcm", dir, albums[j]->d_name, track);
				sprintf(mqt, "%s/%s/track%02d.mqt", dir, albums[j]->d_name, track);
				unlink(mqt);
				if (stat(pcm, &pcmStat) != 0)
					continue;
				found = 1;
				total += pcmStat.st_size;
				tracks++;
				secs = pcmStat.st_size / PCM_BYTES_PER_SEC;
				hour = secs / 3600;
				min = secs % 3600 / 60;
				sec = secs % 3600 % 60;
				sprintf(length, "%02d:%02d:%02d", hour, min, sec);
				strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", localtime(&pcmStat.st_mtime));
				sprintf(values, "'%s', %d, '%s%d', '%s%d', %d, '%s', 0, '%s', '%s', '%s', '', '', ''",
				    pcm, pcmStat.st_size, GetMusicText(MUSIC_TEXT_ALBUM), albumNo,
				    GetMusicText(MUSIC_TEXT_TRACK), track, track, discs[i]->d_name, date, length,
				    GetMusicText(MUSIC_TEXT_UNKNOWN));
				database_method(DB_TABLE, "INSERT", values,
				    "url, datasize, albumname, songname, trackno, discid, format, importdate, length, "
				    "artistname, albumname2, songname2, artistname2");
			}
			if (found == 1) {
				secs = total / PCM_BYTES_PER_SEC;
				hour = secs / 3600;
				min = secs % 3600 / 60;
				sec = secs % 3600 % 60;
				sprintf(length, "%02d:%02d:%02d", hour, min, sec);
				sprintf(values, "%d, '%s%d', '%s/%s', %d, '%s', %d, -1, '%s', '', ''", albumNo,
				    GetMusicText(MUSIC_TEXT_ALBUM), albumNo, dir, albums[j]->d_name, tracks, length,
				    total, GetMusicText(MUSIC_TEXT_UNKNOWN));
				albumNo++;
				database_method(DB_TABLE, "INSERT", values,
				    "album_no, albumname, url, trackno, length, datasize, format, artistname, "
				    "albumname2, artistname2");
			}
		}
	}
	return 0;
}

int dbSalvageDirectories(char *dir, struct dirent ***namelist)
{
	int n;

	n = scandir(dir, namelist, NULL, alphasort);
	if (n < 0)
		return 0;
	return n;
}

/* Deletes the album directories of CONTENTS_DIR that the database does not know. */
int dbDeleteContents(void)
{
	char dir[1025], pcm[1025], mqt[1025];
	struct stat pcmStat, mqtStat;
	char where[3073];
	char length[32];
	struct dirent **discs, **albums;
	int ndiscs, nalbums, i, j, track;

	ndiscs = scandir(CONTENTS_DIR, &discs, NULL, alphasort);
	if (ndiscs < 0)
		return 1;
	for (i = 2; i < ndiscs; i++) {
		sprintf(dir, "%s/%s", CONTENTS_DIR, discs[i]->d_name);
		nalbums = scandir(dir, &albums, NULL, alphasort);
		for (j = 2; j < nalbums; j++) {
			sprintf(pcm, "%s/%s", dir, albums[j]->d_name);
			sprintf(where, "url = '%s' and format = -1", pcm);
			if (database_method(DB_TABLE, "SELECT", "url", where) != 0)
				continue;
			for (track = 1; track < 100; track++) {
				sprintf(pcm, "%s/%s/track%02d.pcm", dir, albums[j]->d_name, track);
				sprintf(mqt, "%s/%s/track%02d.mqt", dir, albums[j]->d_name, track);
				unlink(pcm);
				unlink(mqt);
				sprintf(mqt, "%s/%s/dummy%02d.mqt", dir, albums[j]->d_name, track);
				unlink(mqt);
			}
			sprintf(pcm, "%s/%s", dir, albums[j]->d_name);
			rmdir(pcm);
		}
	}
	return 0;
}

/*
 * Opens the database, creating it (and filling it from CONTENTS_DIR) if it has no table yet, or bringing it up to
 * date. Returns 1 if the database was created, 0 if it existed, -1 if it cannot be opened.
 */
int database_init(void)
{
	char sql[64 + MUSIC_TEXT_SIZE];
	struct rtc_time tm;
	int version = 0;
	int fd;

	if (sDatabaseInitFlag)
		return 0;
	if (sConn != NULL)
		sqlite_close(sConn);
	sConn = sqlite_open(DB_FILE, 0666, &errmsg);
	DB_Music.valid = 0;
	DB_Music.count = 0;
	DB_Music.reserved = 0;
	if (sConn == NULL)
		return -1;
	if (sResult != 0)
		sResult = 0;
	bzero(sql, sizeof(sql));
	sprintf(sql, "SELECT version FROM %s", DB_TABLE);
	sResult = sqlite_exec(sConn, sql, call_back_getversion, &version, &errmsg);
	if (sResult != 0) {
		database_init_first();
		sDatabaseInitFlag = 1;
		dbSalvageContents();
		version = 1;
	} else {
		int found = version; /* the version of the existing tables; the function returns 0 */

		version = 0;
		if (found < 1)
			database_init_update(found);
		sDatabaseInitFlag = 1;
	}
	sResult = 0;
	bzero(&tm, sizeof(tm));
	fd = open("/dev/rtc", O_RDONLY);
	if (fd > 0)
		ioctl(fd, RTC_RD_TIME, &tm);
	close(fd);
	strcpy(sql, "format = -2");
	if (database_method(DB_TABLE, "SELECT", "oid", sql) <= 0) {
		LoadMusicTexts(0);
		sprintf(sql, "'0', '%s1', -2, '%04d-%02d-%02d %02d:%02d:%02d'", GetMusicText(MUSIC_TEXT_FAVORITE),
		    tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
		database_method(DB_TABLE, "INSERT", sql, "url, albumname, format, importdate");
	}
	sDatabaseInitFlag = 1;
	return version;
}

int database_close(void)
{
	if (sResult != 0)
		sResult = 0;
	if (sConn != NULL) {
		sqlite_close(sConn);
		free_db_memory();
	}
	sConn = NULL;
	sDatabaseInitFlag = 0;
	return 0;
}

/*
 * Runs the statement method ("select", "insert", "update", "delete", "vacuum", "begin", "commit" or "rollback", in any
 * case) on table, with data (the columns of a SELECT, the values of an INSERT, the assignments of an UPDATE) and where
 * (the condition, or the columns of an INSERT). Returns the number of rows of a SELECT, 0 for the others, -1 on error.
 */
int database_method(char *table, char *method, char *data, char *where)
{
	char op[128];
	char *sql = NULL;
	int len;
	int n;
	unsigned int i;

	if (sConn == NULL || sDatabaseInitFlag == 0)
		goto error;
	if (sResult != 0)
		sResult = 0;
	DB_Music.valid = 1;
	DB_Music.count = 0;
	len = 128;
	if (data != NULL)
		len = strlen(data) + 128;
	if (method != NULL) {
		n = strlen(method);
		if (n > 8)
			goto error;
		len += n;
	}
	if (where != NULL)
		len += strlen(where);
	sql = malloc(len);
	if (sql == NULL)
		goto error;
	bzero(sql, len);
	bzero(op, sizeof(op));
	for (i = 0; i < strlen(method); i++)
		op[i] = toupper(method[i]);
	if (strcmp("SELECT", op) == 0) {
		if (where != NULL)
			sprintf(sql, "SELECT %s FROM %s WHERE %s", data, table, where);
		else
			sprintf(sql, "SELECT %s FROM %s", data, table);
	} else if (strcmp("INSERT", op) == 0) {
		if (where != NULL)
			sprintf(sql, "INSERT INTO %s ( %s ) VALUES ( %s )", table, where, data);
		else
			sprintf(sql, "INSERT INTO %s VALUES ( %s )", table, data);
	} else if (strcmp("UPDATE", op) == 0) {
		if (where != NULL)
			sprintf(sql, "UPDATE %s SET %s WHERE %s", table, data, where);
		else
			sprintf(sql, "UPDATE %s SET %s", table, data);
	} else if (strcmp("DELETE", op) == 0) {
		if (where != NULL)
			sprintf(sql, "DELETE FROM %s WHERE %s", table, where);
		else
			sprintf(sql, "DELETE FROM %s", table);
	} else if (strcmp("VACUUM", op) == 0) {
		if (table != NULL)
			sprintf(sql, "VACUUM %s ", table);
		else
			strcpy(sql, "VACUUM");
	} else if (strcmp("BEGIN", op) == 0) {
		strcpy(sql, "BEGIN");
	} else if (strcmp("COMMIT", op) == 0) {
		strcpy(sql, "COMMIT");
	} else if (strcmp("ROLLBACK", op) == 0) {
		strcpy(sql, "ROLLBACK");
	} else {
		goto error;
	}
	sResult = sqlite_exec(sConn, sql, call_back_db, NULL, &errmsg);
	DB_Music.valid = 1;
	if (sResult != 0)
		goto error;
	free(sql);
	if (strcmp("SELECT", op) == 0)
		return DB_Music.count;
	return 0;

error:
	if (sql != NULL)
		free(sql);
	return -1;
}

/* Copies into buf (size bytes) the value of the column col of the row row of the last SELECT. */
int database_getvalue(char *buf, int size, int row, int col)
{
	char *value;

	if (sConn == NULL || sDatabaseInitFlag == 0 || sResult != 0 || row > DB_Music.count) {
error:
		return -1;
	}
	if (DB_Music.rows[row].ncols < col)
		goto error;
	value = DB_Music.rows[row].cols[col];
	if (value == NULL)
		goto error;
	strncpy(buf, value, size);
	return 0;
}

void free_db_memory(void)
{
	if (DB_Music.rows != NULL) {
		free(DB_Music.rows);
		DB_Music.rows = NULL;
	}
}
