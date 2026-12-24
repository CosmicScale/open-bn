/*
 * The names the player gives to a ripped album and to its tracks, from the TEXT elements of the music page, so that they
 * are in the language of the installed language pack. They are the texts the scripts of the page use for the same
 * names.
 */

#include <stdlib.h>
#include "app/textelement.h"
#include "modules/player/musictext.h"

#define MUSIC_XML "/opt0/bn/script/music/music.xml"
#define TEXT_MAX 63 /* bytes of a text before its quotes are doubled */

static const char *const s_id[MUSIC_TEXT_COUNT] = { "msgmusic_ainfo_album_default", "msgmusic_tinfo_track_default",
	"msgmusic_ainfo_artist_default", "msgmusic_optmenut_library_favorite" };
static char s_text[MUSIC_TEXT_COUNT][MUSIC_TEXT_SIZE] = { "Album", "Track", "Unknown", "Favorites" };
static bool s_loaded; /* the page of the language pack is read at the first GetMusicText */

/* Copies value to text with each quote doubled. */
static void set_text(char *text, const char *value)
{
	for (; *value != 0; value++) {
		if (*value == '\'')
			*text++ = '\'';
		*text++ = *value;
	}
	*text = 0;
}

void LoadMusicTexts(const char *path)
{
	char *text[MUSIC_TEXT_COUNT];
	int n;

	s_loaded = true;
	ReadTextElements(path, s_id, text, MUSIC_TEXT_COUNT, TEXT_MAX);
	for (n = 0; n < MUSIC_TEXT_COUNT; n++) {
		if (text[n] != 0 && text[n][0] != 0)
			set_text(s_text[n], text[n]);
		free(text[n]);
	}
}

const char *GetMusicText(int n)
{
	if (!s_loaded)
		LoadMusicTexts(MUSIC_XML);
	return s_text[n];
}
