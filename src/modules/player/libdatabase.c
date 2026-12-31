/*
 * The music database of the jukebox: the SQLite database /opt1/database/sqlite/music.db with the table scei_jukebox
 * of the tracks and albums of /opt2/MusicCh/contents. database_method builds and runs one statement; the rows of a
 * SELECT are collected in DB_Music, where database_getvalue reads them.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

#define DB_FILE "/opt1/database/sqlite/music.db"
#define DB_TABLE "scei_jukebox"

#define DB_ROWS_STEP 64 /* the array of the rows grows by this many */

/* One row of a SELECT, allocated with its texts after the array of the columns. */
typedef struct {
	int ncols;
	char *cols[1];
} DB_ROW;

/* The rows of the last SELECT. */
typedef struct {
	int count;
	DB_ROW **rows;
} DB_MUSIC;

static sqlite *sConn = NULL;
static int sDatabaseInitFlag = 0;
static DB_MUSIC DB_Music;

static int ReadVersion(void *arg, int argc, char **argv, char **colnames)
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

static void FreeRows(void)
{
	int i;

	for (i = 0; i < DB_Music.count; i++)
		free(DB_Music.rows[i]);
	free(DB_Music.rows);
	DB_Music.rows = NULL;
	DB_Music.count = 0;
}

/* Appends a row of a SELECT to DB_Music. */
static int AddRow(void *arg, int argc, char **argv, char **colnames)
{
	DB_ROW *row;
	char *text;
	int size;
	int i;

	if (argv[0] == NULL)
		return -1;
	if (DB_Music.count % DB_ROWS_STEP == 0) {
		DB_ROW **rows = realloc(DB_Music.rows, sizeof(DB_ROW *) * (DB_Music.count + DB_ROWS_STEP));

		if (rows == NULL)
			return -1;
		DB_Music.rows = rows;
	}
	size = sizeof(DB_ROW) + sizeof(char *) * argc;
	for (i = 0; i < argc; i++)
		size += (argv[i] ? strlen(argv[i]) : 0) + 1;
	row = malloc(size);
	if (row == NULL)
		return -1;
	row->ncols = argc;
	text = (char *)&row->cols[argc];
	for (i = 0; i < argc; i++) {
		row->cols[i] = text;
		strcpy(text, argv[i] ? argv[i] : "");
		text += strlen(text) + 1;
	}
	DB_Music.rows[DB_Music.count++] = row;
	return 0;
}

static int ExecSql(char *sql)
{
	int ret;

	ret = sqlite_exec(sConn, sql, NULL, NULL, NULL);
	return ret == 0 ? 0 : -1;
}

/* Creates the tables of a new database. */
static void CreateTables(void)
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

	ExecSql(jukebox);
	ExecSql(pd);
	ExecSql(favorite);
}

/* Brings a database of an older version up to version 2. */
static void UpdateTables(int version)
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

		ExecSql("BEGIN");
		for (i = 0; update1[i] != NULL; i++)
			ExecSql(update1[i]);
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

		ExecSql("BEGIN");
		for (i = 0; update2[i] != NULL; i++)
			ExecSql(update2[i]);
		ExecSql("COMMIT");
	}
}

/* Puts in text the playing time of size bytes of PCM, as HH:MM:SS. */
void FormatLength(char *text, unsigned int size)
{
	unsigned int secs = size / PCM_BYTES_PER_SEC;

	sprintf(text, "%02d:%02d:%02d", secs / 3600, secs % 3600 / 60, secs % 60);
}

/* Reads the clock of the console; all zero when it cannot. */
void ReadRtc(struct rtc_time *tm)
{
	int fd = open("/dev/rtc", O_RDONLY);

	bzero(tm, sizeof(*tm));
	if (fd >= 0) {
		ioctl(fd, RTC_RD_TIME, tm);
		close(fd);
	}
}

/* Deletes the files of the track number track of the album folder dir. */
void DeleteTrackFiles(const char *dir, int track)
{
	char path[1100];

	sprintf(path, "%s/track%02d.pcm", dir, track);
	unlink(path);
	sprintf(path, "%s/track%02d.mqt", dir, track);
	unlink(path);
	sprintf(path, "%s/dummy%02d.mqt", dir, track);
	unlink(path);
}

/* Deletes the album folder dir with its files, and the folder of the disc it is in when that has no other album. */
void DeleteAlbumFolder(const char *dir)
{
	char path[1100];
	char *p;
	int track;

	for (track = 1; track <= DB_TRACKS_MAX; track++)
		DeleteTrackFiles(dir, track);
	sprintf(path, "%s/bitrate", dir);
	unlink(path);
	sprintf(path, "%s/cover.tm2", dir);
	unlink(path);
	rmdir(dir);
	strcpy(path, dir);
	p = rindex(path, '/');
	if (p != NULL) {
		*p = 0;
		rmdir(path);
	}
}

static void FreeNames(struct dirent **names, int count)
{
	int i;

	if (count < 0)
		return;
	for (i = 0; i < count; i++)
		free(names[i]);
	free(names);
}

/* Adds to the database the tracks found in the album directories of CONTENTS_DIR, and an entry for each album. */
int dbSalvageContents(void)
{
	char dir[1025], pcm[1025], mqt[1025];
	struct stat pcmStat;
	char values[3073];
	char length[32], date[32];
	struct dirent **discs, **albums;
	int ndiscs, nalbums, i, j, track;
	int albumNo = 1;
	int tracks;
	unsigned int total;

	ndiscs = scandir(CONTENTS_DIR, &discs, NULL, alphasort);
	if (ndiscs < 0)
		return 1;
	database_method(DB_TABLE, "BEGIN", NULL, NULL);
	for (i = 2; i < ndiscs; i++) {
		sprintf(dir, "%s/%s", CONTENTS_DIR, discs[i]->d_name);
		nalbums = scandir(dir, &albums, NULL, alphasort);
		for (j = 2; j < nalbums; j++) {
			total = 0;
			tracks = 0;
			for (track = 1; track <= DB_TRACKS_MAX; track++) {
				sprintf(pcm, "%s/%s/track%02d.pcm", dir, albums[j]->d_name, track);
				sprintf(mqt, "%s/%s/track%02d.mqt", dir, albums[j]->d_name, track);
				unlink(mqt);
				if (stat(pcm, &pcmStat) != 0)
					continue;
				total += pcmStat.st_size;
				tracks++;
				FormatLength(length, pcmStat.st_size);
				strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", localtime(&pcmStat.st_mtime));
				sprintf(values, "'%s', %d, '%s%d', '%s%d', %d, '%s', 0, '%s', '%s', '%s', '', '', ''",
				    pcm, pcmStat.st_size, GetMusicText(MUSIC_TEXT_ALBUM), albumNo,
				    GetMusicText(MUSIC_TEXT_TRACK), track, track, discs[i]->d_name, date, length,
				    GetMusicText(MUSIC_TEXT_UNKNOWN));
				database_method(DB_TABLE, "INSERT", values,
				    "url, datasize, albumname, songname, trackno, discid, format, importdate, length, "
				    "artistname, albumname2, songname2, artistname2");
			}
			if (tracks != 0) {
				FormatLength(length, total);
				sprintf(values, "%d, '%s%d', '%s/%s', %d, '%s', %d, -1, '%s', '', ''", albumNo,
				    GetMusicText(MUSIC_TEXT_ALBUM), albumNo, dir, albums[j]->d_name, tracks, length,
				    total, GetMusicText(MUSIC_TEXT_UNKNOWN));
				albumNo++;
				database_method(DB_TABLE, "INSERT", values,
				    "album_no, albumname, url, trackno, length, datasize, format, artistname, "
				    "albumname2, artistname2");
			}
		}
		FreeNames(albums, nalbums);
	}
	FreeNames(discs, ndiscs);
	database_method(DB_TABLE, "COMMIT", NULL, NULL);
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
	char dir[1025], album[1025];
	char where[1100];
	struct dirent **discs, **albums;
	int ndiscs, nalbums, i, j;

	ndiscs = scandir(CONTENTS_DIR, &discs, NULL, alphasort);
	if (ndiscs < 0)
		return 1;
	for (i = 2; i < ndiscs; i++) {
		sprintf(dir, "%s/%s", CONTENTS_DIR, discs[i]->d_name);
		nalbums = scandir(dir, &albums, NULL, alphasort);
		for (j = 2; j < nalbums; j++) {
			sprintf(album, "%s/%s", dir, albums[j]->d_name);
			sprintf(where, "url = '%s' and format = -1", album);
			if (database_method(DB_TABLE, "SELECT", "url", where) == 0)
				DeleteAlbumFolder(album);
		}
		FreeNames(albums, nalbums);
	}
	FreeNames(discs, ndiscs);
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
	int created;

	if (sDatabaseInitFlag)
		return 0;
	if (sConn != NULL)
		sqlite_close(sConn);
	sConn = sqlite_open(DB_FILE, 0666, NULL);
	if (sConn == NULL)
		return -1;
	bzero(sql, sizeof(sql));
	sprintf(sql, "SELECT version FROM %s", DB_TABLE);
	created = sqlite_exec(sConn, sql, ReadVersion, &version, NULL) != 0;
	if (created)
		CreateTables();
	else if (version < 1)
		UpdateTables(version);
	sDatabaseInitFlag = 1;
	if (created)
		dbSalvageContents();
	ReadRtc(&tm);
	strcpy(sql, "format = -2");
	if (database_method(DB_TABLE, "SELECT", "oid", sql) <= 0) {
		sprintf(sql, "'0', '%s1', -2, '%04d-%02d-%02d %02d:%02d:%02d'", GetMusicText(MUSIC_TEXT_FAVORITE),
		    tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
		database_method(DB_TABLE, "INSERT", sql, "url, albumname, format, importdate");
	}
	return created;
}

int database_close(void)
{
	if (sConn != NULL) {
		sqlite_close(sConn);
		FreeRows();
	}
	sConn = NULL;
	sDatabaseInitFlag = 0;
	return 0;
}

/* Room for the words database_method puts around its arguments. */
#define SQL_WORDS_SIZE 64

/*
 * Runs the statement method ("select", "insert", "update", "delete", "begin", "commit" or "rollback", in any case) on
 * table, with data (the columns of a SELECT, the values of an INSERT, the assignments of an UPDATE) and where (the
 * condition, or the columns of an INSERT). Returns the number of rows of a SELECT, 0 for the others, -1 on error. The
 * rows of a SELECT stay until the next one.
 */
int database_method(char *table, char *method, char *data, char *where)
{
	char *sql;
	int select = strcasecmp(method, "select") == 0;
	int ret;

	if (sConn == NULL || sDatabaseInitFlag == 0)
		return -1;
	sql = malloc(
	    strlen(table) + (data != NULL ? strlen(data) : 0) + (where != NULL ? strlen(where) : 0) + SQL_WORDS_SIZE);
	if (sql == NULL)
		return -1;
	if (select) {
		FreeRows();
		if (where != NULL)
			sprintf(sql, "SELECT %s FROM %s WHERE %s", data, table, where);
		else
			sprintf(sql, "SELECT %s FROM %s", data, table);
	} else if (strcasecmp(method, "insert") == 0) {
		if (where != NULL)
			sprintf(sql, "INSERT INTO %s ( %s ) VALUES ( %s )", table, where, data);
		else
			sprintf(sql, "INSERT INTO %s VALUES ( %s )", table, data);
	} else if (strcasecmp(method, "update") == 0) {
		if (where != NULL)
			sprintf(sql, "UPDATE %s SET %s WHERE %s", table, data, where);
		else
			sprintf(sql, "UPDATE %s SET %s", table, data);
	} else if (strcasecmp(method, "delete") == 0) {
		if (where != NULL)
			sprintf(sql, "DELETE FROM %s WHERE %s", table, where);
		else
			sprintf(sql, "DELETE FROM %s", table);
	} else if (strcasecmp(method, "begin") == 0 || strcasecmp(method, "commit") == 0
	    || strcasecmp(method, "rollback") == 0) {
		strcpy(sql, method);
	} else {
		free(sql);
		return -1;
	}
	ret = sqlite_exec(sConn, sql, select ? AddRow : NULL, NULL, NULL);
	free(sql);
	if (ret != 0)
		return -1;
	return select ? DB_Music.count : 0;
}

/*
 * Copies into buf (size bytes, always terminated) the value of the column col of the row row of the last SELECT. Returns
 * -1 and an empty text when there is no such value.
 */
int database_getvalue(char *buf, int size, int row, int col)
{
	buf[0] = 0;
	if (sConn == NULL || sDatabaseInitFlag == 0 || row < 0 || row >= DB_Music.count
	    || col >= DB_Music.rows[row]->ncols)
		return -1;
	strncpy(buf, DB_Music.rows[row]->cols[col], size - 1);
	buf[size - 1] = 0;
	return 0;
}
