/*
 * The names the player gives to a ripped album and to its tracks (musictext.cpp).
 */

#ifndef MUSICTEXT_H
#define MUSICTEXT_H

#ifdef __cplusplus
extern "C" {
#endif

enum {
	MUSIC_TEXT_ALBUM,    /* "Album": the name of an album is this and a number */
	MUSIC_TEXT_TRACK,    /* "Track": the same for a track */
	MUSIC_TEXT_UNKNOWN,  /* "Unknown": the artist */
	MUSIC_TEXT_FAVORITE, /* "Favorites": the name of a list of favorites is this and a number */
	MUSIC_TEXT_COUNT
};

/* Room for a text with its NUL: 63 bytes, twice as many if all are quotes. */
#define MUSIC_TEXT_SIZE 127

/* Text n (MUSIC_TEXT_*) in UTF-8, ready to go between quotes in an SQL statement: each quote in it is doubled. */
const char *GetMusicText(int n);

/*
 * Reads the texts from the TEXT elements of the page at path; the first GetMusicText does it for the music page of the
 * language pack. Each text is cut to 63 bytes on a UTF-8 character boundary. A text whose element is missing or empty
 * keeps the one it had, at first the English one.
 */
void LoadMusicTexts(const char *path);

#ifdef __cplusplus
}
#endif

#endif
