/*
 * The names of ripped albums and tracks (GetMusicText, src/modules/player/musictext.cpp) read from the TEXT elements
 * of a music.xml.
 */

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "unity.h"
#include "modules/player/musictext.h"
#include "xml/xmlparse_ns.h"
#include "support/testutil.h"

#define XML "musictext_test.xml"

static void writeXml(const char *body)
{
	FILE *fp = fopen(XML, "wb");

	TEST_ASSERT_NOT_NULL(fp);
	fputs("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
	      "<RESOURCE screen_w=\"640\" screen_h=\"480\" version=\"1.1\" xmlns=\"http://www.scei.co.jp/bn/2002/\">\n",
	    fp);
	fputs(body, fp);
	fputs("</RESOURCE>\n", fp);
	fclose(fp);
}

void setUp(void)
{}

void tearDown(void)
{
	unlink(XML);
}

/* Runs first: the texts are kept from one test to the next. */
static void test_missing_file_keeps_english(void)
{
	LoadMusicTexts("musictext_test_missing.xml");
	TEST_ASSERT_EQUAL_STRING("Album", GetMusicText(MUSIC_TEXT_ALBUM));
	TEST_ASSERT_EQUAL_STRING("Track", GetMusicText(MUSIC_TEXT_TRACK));
	TEST_ASSERT_EQUAL_STRING("Unknown", GetMusicText(MUSIC_TEXT_UNKNOWN));
	TEST_ASSERT_EQUAL_STRING("Favorites", GetMusicText(MUSIC_TEXT_FAVORITE));
}

static void test_texts_of_the_page(void)
{
	writeXml("\t<TEXT id=\"msgmusic_optmenut_library_favorite\"\tvalue='お気に入り' />\n"
	         "\t<TEXT id=\"msgmusic_ainfo_album_default\"\tvalue='アルバム' />\n"
	         "\t<TEXT id=\"msgmusic_ainfo_artist_default\"\tvalue='不明' />\n"
	         "\t<TEXT id=\"msgmusic_tinfo_track_default\"\tvalue='トラック' />\n");
	LoadMusicTexts(XML);
	TEST_ASSERT_EQUAL_STRING("アルバム", GetMusicText(MUSIC_TEXT_ALBUM));
	TEST_ASSERT_EQUAL_STRING("トラック", GetMusicText(MUSIC_TEXT_TRACK));
	TEST_ASSERT_EQUAL_STRING("不明", GetMusicText(MUSIC_TEXT_UNKNOWN));
	TEST_ASSERT_EQUAL_STRING("お気に入り", GetMusicText(MUSIC_TEXT_FAVORITE));
}

/* A missing element and an empty one keep the text; the first element with an id counts. */
static void test_missing_empty_and_repeated_elements(void)
{
	writeXml("\t<TEXT id=\"msgmusic_ainfo_album_default\" value=\"\" />\n"
	         "\t<TEXT id=\"msgmusic_tinfo_track_default\" value=\"Traccia\" />\n"
	         "\t<TEXT id=\"msgmusic_tinfo_track_default\" value=\"Brano\" />\n");
	LoadMusicTexts(XML);
	TEST_ASSERT_EQUAL_STRING("アルバム", GetMusicText(MUSIC_TEXT_ALBUM));
	TEST_ASSERT_EQUAL_STRING("Traccia", GetMusicText(MUSIC_TEXT_TRACK));
	TEST_ASSERT_EQUAL_STRING("不明", GetMusicText(MUSIC_TEXT_UNKNOWN));
}

static void test_quotes_doubled(void)
{
	writeXml("\t<TEXT id=\"msgmusic_ainfo_album_default\" value=\"L'album d'Anna\" />\n");
	LoadMusicTexts(XML);
	TEST_ASSERT_EQUAL_STRING("L''album d''Anna", GetMusicText(MUSIC_TEXT_ALBUM));
}

/* At most 63 bytes, and a character cut by the 63rd byte is dropped whole; 63 quotes fill the room there is. */
static void test_long_texts_cut(void)
{
	char quotes[MUSIC_TEXT_SIZE];

	writeXml("\t<TEXT id=\"msgmusic_ainfo_album_default\" "
	         "value=\"0123456789012345678901234567890123456789012345678901234567890123456789\" />\n"
	         "\t<TEXT id=\"msgmusic_tinfo_track_default\" value=\"АБВГДЕЖЗИЙКЛМНОПАБВГДЕЖЗИЙКЛМНОП\" />\n"
	         "\t<TEXT id=\"msgmusic_ainfo_artist_default\" "
	         "value=\"''''''''''''''''''''''''''''''''''''''''''''''''''''''''''''''''''''''\" />\n");
	LoadMusicTexts(XML);
	TEST_ASSERT_EQUAL_STRING("012345678901234567890123456789012345678901234567890123456789012",
	    GetMusicText(MUSIC_TEXT_ALBUM));
	TEST_ASSERT_EQUAL_STRING("АБВГДЕЖЗИЙКЛМНОПАБВГДЕЖЗИЙКЛМНО", GetMusicText(MUSIC_TEXT_TRACK));
	memset(quotes, '\'', sizeof(quotes) - 1);
	quotes[sizeof(quotes) - 1] = 0;
	TEST_ASSERT_EQUAL_STRING(quotes, GetMusicText(MUSIC_TEXT_UNKNOWN));
}

extern "C" int __wrap_main(int, char **)
{
	startTests();
	XmlParse::Init();
	UNITY_BEGIN();
	RUN_TEST(test_missing_file_keeps_english);
	RUN_TEST(test_texts_of_the_page);
	RUN_TEST(test_missing_empty_and_repeated_elements);
	RUN_TEST(test_quotes_doubled);
	RUN_TEST(test_long_texts_cut);
	return UNITY_END();
}
