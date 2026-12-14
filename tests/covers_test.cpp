/*
 * Tests of the cover archive (src/image/coverarchive.cpp, src/image/tim2cover.c): the TIM2 file the encoder
 * writes and the check of its layout, the files written from a PNG and removed, the URLs mapped to the archive,
 * and the converter (src/image/coverconvert.cpp): stale files, the conversions, holds and stops.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include "unity.h"
#include "image/coverarchive.h"
#include "image/tim2cover.h"
#include "image/theimagedecoder.h"
#include "image/coverconvert.h"
#include "support/testutil.h"

static char g_dir[256];

static unsigned int le16(const unsigned char *p)
{
	return p[0] | p[1] << 8;
}

static unsigned int le32(const unsigned char *p)
{
	return p[0] | p[1] << 8 | p[2] << 16 | (unsigned int)p[3] << 24;
}

static void put32(string &s, unsigned int v)
{
	s += (char)(v >> 24);
	s += (char)(v >> 16);
	s += (char)(v >> 8);
	s += (char)v;
}

static unsigned int crc32(const string &s, unsigned int from)
{
	unsigned int c = 0xffffffff;
	unsigned int i;
	int k;

	for (i = from; i < s.size(); i++) {
		c ^= (unsigned char)s[i];
		for (k = 0; k < 8; k++)
			c = c & 1 ? 0xedb88320 ^ (c >> 1) : c >> 1;
	}
	return c ^ 0xffffffff;
}

static void chunk(string &png, const char *type, const string &data)
{
	unsigned int start;

	put32(png, data.size());
	start = png.size();
	png += type;
	png += data;
	put32(png, crc32(png, start));
}

/* Writes path, an RGBA PNG of w x h whose pixel (x, y) is pixel(x, y), with stored (uncompressed) deflate
   blocks. */
static void writePng(const char *path, int w, int h, unsigned int (*pixel)(int, int))
{
	string raw, z, ihdr, png;
	unsigned int a = 1, b = 0;
	unsigned int i;
	FILE *f;
	int x, y;

	for (y = 0; y < h; y++) {
		raw += (char)0;
		for (x = 0; x < w; x++) {
			unsigned int p = pixel(x, y);

			raw += (char)(p >> 24);
			raw += (char)(p >> 16);
			raw += (char)(p >> 8);
			raw += (char)p;
		}
	}
	z += (char)0x78;
	z += (char)0x01;
	for (i = 0; i < raw.size(); i += 65535) {
		unsigned int n = raw.size() - i < 65535 ? raw.size() - i : 65535;

		z += (char)(i + n == raw.size());
		z += (char)n;
		z += (char)(n >> 8);
		z += (char)~n;
		z += (char)(~n >> 8);
		z += raw.substr(i, n);
	}
	for (i = 0; i < raw.size(); i++) {
		a = (a + (unsigned char)raw[i]) % 65521;
		b = (b + a) % 65521;
	}
	put32(z, b << 16 | a);
	put32(ihdr, w);
	put32(ihdr, h);
	ihdr += (char)8;
	ihdr += (char)6;
	ihdr += string(3, (char)0);
	png = "\x89PNG\r\n\x1a\n";
	chunk(png, "IHDR", ihdr);
	chunk(png, "IDAT", z);
	chunk(png, "IEND", "");
	f = fopen(path, "wb");
	TEST_ASSERT_NOT_NULL(f);
	fwrite(png.data(), png.size(), 1, f);
	fclose(f);
}

static unsigned int redGreen(int x, int)
{
	return x < 32 ? 0xff0000ff : 0x00ff00ff;
}

static void path(char *buf, const char *name)
{
	sprintf(buf, "%s/%s", g_dir, name);
}

static int exists(const char *name)
{
	char buf[512];
	struct stat st;

	path(buf, name);
	return stat(buf, &st) == 0;
}

/* The temporary files in the archive (".<partition>.<pid>.tm2"). */
static int temps(void)
{
	struct dirent *e;
	DIR *d = opendir(g_dir);
	int count = 0;
	int n;

	TEST_ASSERT_NOT_NULL(d);
	while ((e = readdir(d)) != 0) {
		n = strlen(e->d_name);
		if (e->d_name[0] == '.' && n > 5 && strcmp(e->d_name + n - 4, ".tm2") == 0)
			count++;
	}
	closedir(d);
	return count;
}

void setUp(void)
{}

void tearDown(void)
{}

/* The header the loader of bn reads, the pixels and the palette of a small image with transparency. */
static void test_encode_header_and_colors(void)
{
	unsigned char rgba[3 * 2 * 4] = {
		255,
		0,
		0,
		128,
		0,
		255,
		0,
		128,
		0,
		0,
		255,
		128,
		255,
		0,
		0,
		128,
		0,
		0,
		0,
		0,
		0,
		0,
		255,
		128,
	};
	unsigned char *f;
	const unsigned char *clut;
	int size;

	TEST_ASSERT_EQUAL_INT(0, Tim2CoverEncode(rgba, 3, 2, 0, &f, &size));
	TEST_ASSERT_EQUAL_INT(64 + 6 + 1024, size);
	TEST_ASSERT_EQUAL_MEMORY("TIM2", f, 4);
	TEST_ASSERT_EQUAL_INT(4, f[4]);
	TEST_ASSERT_EQUAL_INT(1, le16(f + 6));
	TEST_ASSERT_EACH_EQUAL_HEX8(0, f + 8, 8);
	TEST_ASSERT_EQUAL_UINT(48 + 6 + 1024, le32(f + 16));
	TEST_ASSERT_EQUAL_UINT(1024, le32(f + 20));
	TEST_ASSERT_EQUAL_UINT(6, le32(f + 24));
	TEST_ASSERT_EQUAL_INT(48, le16(f + 28));
	TEST_ASSERT_EQUAL_INT(256, le16(f + 30));
	TEST_ASSERT_EQUAL_HEX8(0x83, f[34]);
	TEST_ASSERT_EQUAL_INT(5, f[35]);
	TEST_ASSERT_EQUAL_INT(3, le16(f + 36));
	TEST_ASSERT_EQUAL_INT(2, le16(f + 38));
	clut = f + 64 + 6;
	/* the two reds share an entry, the transparent pixel has alpha 0, the others 0x80 */
	TEST_ASSERT_EQUAL_INT(f[64], f[64 + 3]);
	TEST_ASSERT_EQUAL_HEX32(0x800000ff, le32(clut + 4 * f[64]));
	TEST_ASSERT_EQUAL_HEX32(0x8000ff00, le32(clut + 4 * f[64 + 1]));
	TEST_ASSERT_EQUAL_HEX32(0x80ff0000, le32(clut + 4 * f[64 + 2]));
	TEST_ASSERT_EQUAL_INT(0, clut[4 * f[64 + 4] + 3]);
	free(f);
}

/* 200 colors fit in the palette exactly; more colors than entries use all 256 of them. */
static void test_encode_palette_use(void)
{
	static unsigned char rgba[256 * 256 * 4];
	int used[256];
	unsigned char *f;
	int size, i, n;

	for (i = 0; i < 256 * 256; i++) {
		rgba[4 * i] = (i % 200) * 8 / 7 & 0xf8;
		rgba[4 * i + 1] = (i % 200) * 37 & 0xf8;
		rgba[4 * i + 2] = (i % 200) & 0xf8;
		rgba[4 * i + 3] = 0x80;
	}
	TEST_ASSERT_EQUAL_INT(0, Tim2CoverEncode(rgba, 256, 256, 0, &f, &size));
	for (i = 0; i < 256 * 256; i++) {
		const unsigned char *c = f + 64 + 65536 + 4 * f[64 + i];

		if (c[0] != rgba[4 * i] || c[1] != rgba[4 * i + 1] || c[2] != rgba[4 * i + 2])
			TEST_FAIL_MESSAGE("a color of 200 changed");
	}
	free(f);
	for (i = 0; i < 256 * 256; i++) {
		rgba[4 * i] = i;
		rgba[4 * i + 1] = i >> 8;
		rgba[4 * i + 2] = i * 7;
	}
	TEST_ASSERT_EQUAL_INT(0, Tim2CoverEncode(rgba, 256, 256, 0, &f, &size));
	memset(used, 0, sizeof(used));
	for (i = 0; i < 256 * 256; i++)
		used[f[64 + i]] = 1;
	for (i = n = 0; i < 256; i++)
		n += used[i];
	TEST_ASSERT_EQUAL_INT(256, n);
	free(f);
}

/* Alpha on the GS scale: below 4 transparent, from 124 opaque, in between one entry per level; the creation
   time given goes to bytes 8-15 as it is. */
static void test_encode_alpha_and_ctime(void)
{
	static const unsigned char ctime[8] = { 0, 0x15, 0x2a, 0x09, 0x0d, 0x0c, 0xea, 0x07 };
	unsigned char rgba[5 * 4] = { 10, 20, 30, 0, 10, 20, 30, 3, 200, 100, 50, 64, 40, 50, 60, 124, 40, 50, 60,
		0x80 };
	unsigned char *f;
	const unsigned char *clut;
	int size;

	TEST_ASSERT_EQUAL_INT(0, Tim2CoverEncode(rgba, 5, 1, ctime, &f, &size));
	TEST_ASSERT_EQUAL_MEMORY(ctime, f + 8, 8);
	clut = f + 64 + 5;
	TEST_ASSERT_EQUAL_INT(0, f[64]);
	TEST_ASSERT_EQUAL_INT(0, f[64 + 1]);
	TEST_ASSERT_EQUAL_INT(0, clut[3]);
	TEST_ASSERT_EQUAL_HEX32(0x403264c8, le32(clut + 4 * f[64 + 2]));
	TEST_ASSERT_EQUAL_INT(f[64 + 3], f[64 + 4]);
	TEST_ASSERT_EQUAL_HEX32(0x803c3228, le32(clut + 4 * f[64 + 3]));
	free(f);
}

static void test_encode_refuses_size(void)
{
	static unsigned char rgba[257 * 4];
	unsigned char *f;
	int size;

	TEST_ASSERT_EQUAL_INT(-1, Tim2CoverEncode(rgba, 257, 1, 0, &f, &size));
	TEST_ASSERT_EQUAL_INT(-1, Tim2CoverEncode(rgba, 0, 1, 0, &f, &size));
}

static const unsigned char g_writeCtime[8] = { 0, 7, 6, 5, 4, 3, 0xea, 0x07 };

/* CoverArchiveWrite of partition from png with g_writeCtime, cancelled from the start when cancel is set. */
static int write(const char *partition, const char *png, int cancel)
{
	_ImgDecStatus status;

	status.cancel = cancel;
	return CoverArchiveWrite(partition, png, g_writeCtime, &status);
}

/* A 64 x 32 PNG, red on the left and green on the right, gives a file of 256 x 128 with the same colors and the
   ctime given and no temporary file left; removing it removes the file. */
static void test_write_and_remove(void)
{
	char png[512];
	char tm2[512];
	string s;
	const unsigned char *d;
	const unsigned char *c;
	unsigned int w, h;

	path(png, "jacket.png");
	writePng(png, 64, 32, redGreen);
	TEST_ASSERT_EQUAL_INT(0, write("PP.TEST.01", png, 0));
	path(tm2, "PP.TEST.01.tm2");
	s = readFile(tm2);
	TEST_ASSERT_TRUE(s.size() > 64);
	d = (const unsigned char *)s.data();
	TEST_ASSERT_EQUAL_HEX8_ARRAY(g_writeCtime, d + 8, 8);
	w = le16(d + 36);
	h = le16(d + 38);
	TEST_ASSERT_EQUAL_UINT(256, w);
	TEST_ASSERT_EQUAL_UINT(128, h);
	TEST_ASSERT_EQUAL_UINT(64 + w * h + 1024, s.size());
	/* red on the left, green on the right, opaque on the scale of the GS; the scaling of the decoder may
	   change a channel by a few steps */
	c = d + 64 + w * h + 4 * d[64 + 64 * w + 10];
	TEST_ASSERT_TRUE(c[0] >= 0xf0 && c[1] <= 0x10 && c[2] <= 0x10);
	TEST_ASSERT_EQUAL_HEX8(0x80, c[3]);
	c = d + 64 + w * h + 4 * d[64 + 64 * w + 245];
	TEST_ASSERT_TRUE(c[0] <= 0x10 && c[1] >= 0xf0 && c[2] <= 0x10);
	TEST_ASSERT_EQUAL_HEX8(0x80, c[3]);
	TEST_ASSERT_EQUAL_INT(0, temps());
	TEST_ASSERT_EQUAL_INT(0, CoverArchiveRemove("PP.TEST.01"));
	TEST_ASSERT_FALSE(exists("PP.TEST.01.tm2"));
	unlink(png);
}

/* A missing or broken image, or a cancelled decoding, writes nothing. */
static void test_write_fails_cleanly(void)
{
	char png[512];
	FILE *f;

	path(png, "jacket.png");
	writePng(png, 64, 32, redGreen);
	TEST_ASSERT_EQUAL_INT(-1, write("PP.CANCEL", png, 1));
	TEST_ASSERT_FALSE(exists("PP.CANCEL.tm2"));
	unlink(png);
	path(png, "missing.png");
	TEST_ASSERT_EQUAL_INT(-1, write("PP.MISSING", png, 0));
	TEST_ASSERT_FALSE(exists("PP.MISSING.tm2"));
	path(png, "broken.png");
	f = fopen(png, "wb");
	TEST_ASSERT_NOT_NULL(f);
	fwrite("\x89PNG\r\n\x1a\nbroken", 14, 1, f);
	fclose(f);
	TEST_ASSERT_EQUAL_INT(-1, write("PP.BROKEN", png, 0));
	TEST_ASSERT_FALSE(exists("PP.BROKEN.tm2"));
	TEST_ASSERT_EQUAL_INT(0, temps());
	unlink(png);
}

/* Only the jacket of a partition is mapped, with one slash or more after the scheme. */
static void test_map_url(void)
{
	char want[512];
	string url;

	path(want, "PP.SLES-51496.01.BREATH_OF_FIRE.tm2");
	url = "pfs:/PP.SLES-51496.01.BREATH_OF_FIRE/res/jkt_001.png";
	TEST_ASSERT_TRUE(CoverArchiveMapUrl(url));
	TEST_ASSERT_EQUAL_STRING(want, url.c_str());
	url = "pfs://PP.SLES-51496.01.BREATH_OF_FIRE/res/jkt_001.png";
	TEST_ASSERT_TRUE(CoverArchiveMapUrl(url));
	TEST_ASSERT_EQUAL_STRING(want, url.c_str());
	const char *kept[] = {
		"pfs:/PP.X/res/jkt_cp.png",
		"pfs:/PP.X/res/jkt_001.png.bak",
		"pfs:/PP.X/jkt_001.png",
		"pfs://res/jkt_001.png",
		"/opt0/bn/image/default.tm2",
		"http://example/res/jkt_001.png",
	};
	unsigned int i;

	for (i = 0; i < sizeof(kept) / sizeof(kept[0]); i++) {
		url = kept[i];
		TEST_ASSERT_FALSE_MESSAGE(CoverArchiveMapUrl(url), kept[i]);
		TEST_ASSERT_EQUAL_STRING(kept[i], url.c_str());
	}
}

/* The partition of a jacket URL is the one whose archive file the URL maps to. */
static void test_jacket_partition(void)
{
	string part;

	TEST_ASSERT_TRUE(CoverArchivePartition("pfs://PP.SLES-51496.01.BREATH_OF_FIRE/res/jkt_001.png", part));
	TEST_ASSERT_EQUAL_STRING("PP.SLES-51496.01.BREATH_OF_FIRE", part.c_str());
	part = "kept";
	TEST_ASSERT_FALSE(CoverArchivePartition("pfs:/PP.X/res/jkt_cp.png", part));
	TEST_ASSERT_EQUAL_STRING("kept", part.c_str());
}

/* The check of the layout takes what the encoder writes, whatever the ctime, and nothing cut, extended or
   with another header. */
static void test_cover_check(void)
{
	unsigned char rgba[16 * 8 * 4];
	unsigned char *f;
	int size;

	memset(rgba, 0x80, sizeof(rgba));
	TEST_ASSERT_EQUAL_INT(0, Tim2CoverEncode(rgba, 16, 8, g_writeCtime, &f, &size));
	TEST_ASSERT_TRUE(Tim2CoverCheck(f, size));
	TEST_ASSERT_FALSE(Tim2CoverCheck(f, 40));       /* cut inside the picture header */
	TEST_ASSERT_FALSE(Tim2CoverCheck(f, size - 1)); /* the palette cut short */
	TEST_ASSERT_FALSE(Tim2CoverCheck(f, size + 1)); /* a byte past the palette */
	f[16 + 0x13] = 0;                               /* image type 0 */
	TEST_ASSERT_FALSE(Tim2CoverCheck(f, size));
	f[16 + 0x13] = 5;
	f[16 + 0x14] = 0; /* width 0 */
	TEST_ASSERT_FALSE(Tim2CoverCheck(f, size));
	f[16 + 0x14] = 16;
	f[0] = 'B'; /* a BTM2 */
	TEST_ASSERT_FALSE(Tim2CoverCheck(f, size));
	free(f);
}

static void touch(const char *name)
{
	char buf[512];
	FILE *f;

	path(buf, name);
	f = fopen(buf, "wb");
	TEST_ASSERT_NOT_NULL(f);
	fputs("x", f);
	fclose(f);
}

/* The temporary files a cut write leaves are removed, the archive files are not. */
static void test_clean_temps(void)
{
	touch(".PP.CUT.tm2");
	touch("PP.KEPT.tm2");
	TEST_ASSERT_EQUAL_INT(0, CoverArchiveCleanTemps());
	TEST_ASSERT_EQUAL_INT(0, temps());
	TEST_ASSERT_TRUE(exists("PP.KEPT.tm2"));
	TEST_ASSERT_EQUAL_INT(0, CoverArchiveRemove("PP.KEPT"));
}

static const unsigned char g_ctime[8] = { 0, 0x15, 0x2a, 0x09, 0x0e, 0x0c, 0xea, 0x07 };

/* Lets frames pass as bn idle (or busy) until the converter is done, or for at most ms milliseconds. */
static void frames(int input, int ms)
{
	for (; ms > 0 && (input || CoverConvertBusy()); ms -= 10) {
		CoverConvertFrame(input, 0);
		usleep(10000);
	}
}

/* Gives the converter the games named in names (a list ended by 0), all with ctime. */
static void giveGames(const char *const *names, const unsigned char *ctime)
{
	CoverGame *games;
	int n = 0;

	while (names[n] != 0)
		n++;
	games = (CoverGame *)malloc(n * sizeof(CoverGame) + 1);
	TEST_ASSERT_NOT_NULL(games);
	for (n = 0; names[n] != 0; n++) {
		strcpy(games[n].partition, names[n]);
		memcpy(games[n].ctime, ctime, 8);
		games[n].state = 0xff;
	}
	CoverConvertGames(games, n);
}

static string cover(const char *partition)
{
	return readFile((string(g_dir) + "/" + partition + ".tm2").c_str());
}

static void writeFile(const char *name, const char *text)
{
	char buf[512];
	FILE *f;

	path(buf, name);
	f = fopen(buf, "wb");
	TEST_ASSERT_NOT_NULL(f);
	fputs(text, f);
	fclose(f);
}

static char g_jacket[300];

/* The games without a file get one from their jacket once bn is idle, with the ctime of their partition; a
   game with a file keeps it, one without a jacket gets none. */
static void test_convert_games(void)
{
	static const char *const names[] = { "PP.B", "PP.KEPT", "PP.A", "PP.NOJKT", 0 };
	char png[512];
	string s;

	bnCoverIdleDelay = 300;
	bnCoverSwapWait = 0; /* bn swaps beside the test */
	path(png, "PP.A.png");
	writePng(png, 64, 32, redGreen);
	path(png, "PP.B.png");
	writePng(png, 32, 32, redGreen);
	writeFile("PP.KEPT.tm2", "kept");
	giveGames(names, g_ctime);
	TEST_ASSERT_TRUE(CoverConvertBusy());
	frames(1, 600); /* a key held: nothing happens */
	TEST_ASSERT_FALSE(exists("PP.A.tm2"));
	frames(0, 20000);
	TEST_ASSERT_FALSE(CoverConvertBusy());
	s = cover("PP.A");
	TEST_ASSERT_EQUAL_UINT(64 + 256 * 128 + 1024, s.size());
	TEST_ASSERT_EQUAL_MEMORY(g_ctime, s.data() + 8, 8);
	s = cover("PP.B");
	TEST_ASSERT_EQUAL_UINT(64 + 256 * 256 + 1024, s.size());
	TEST_ASSERT_EQUAL_MEMORY(g_ctime, s.data() + 8, 8);
	TEST_ASSERT_EQUAL_STRING("kept", cover("PP.KEPT").c_str());
	TEST_ASSERT_FALSE(exists("PP.NOJKT.tm2"));
	TEST_ASSERT_EQUAL_INT(0, temps());
	CoverConvertStop();
	CoverArchiveRemove("PP.A");
	CoverArchiveRemove("PP.B");
	CoverArchiveRemove("PP.KEPT");
	unlink((string(g_dir) + "/PP.A.png").c_str());
	unlink((string(g_dir) + "/PP.B.png").c_str());
}

/* The same games given again are not converted twice in a session, unless a game is asked again or its
   partition was made again: then even over its file. */
static void test_convert_once_per_session(void)
{
	static const char *const names[] = { "PP.A", "PP.B", 0 };
	static const unsigned char other[8] = { 0, 1, 2, 3, 4, 5, 0xea, 0x07 };
	char png[512];

	bnCoverIdleDelay = 300;
	bnCoverSwapWait = 0;
	path(png, "PP.A.png");
	writePng(png, 64, 32, redGreen);
	path(png, "PP.B.png");
	writePng(png, 32, 32, redGreen);
	giveGames(names, g_ctime);
	frames(0, 20000);
	TEST_ASSERT_TRUE(exists("PP.A.tm2") && exists("PP.B.tm2"));
	CoverArchiveRemove("PP.A");
	giveGames(names, g_ctime);
	frames(0, 20000);
	TEST_ASSERT_FALSE(exists("PP.A.tm2"));

	CoverConvertQueue("PP.A");
	TEST_ASSERT_TRUE(CoverConvertBusy());
	frames(0, 20000);
	TEST_ASSERT_TRUE(exists("PP.A.tm2"));

	CoverArchiveRemove("PP.B");
	giveGames(names, other); /* both partitions made again */
	frames(0, 20000);
	TEST_ASSERT_EQUAL_MEMORY(other, cover("PP.B").data() + 8, 8);
	TEST_ASSERT_EQUAL_MEMORY(other, cover("PP.A").data() + 8, 8); /* converted over its file */
	CoverConvertStop();
	CoverArchiveRemove("PP.A");
	CoverArchiveRemove("PP.B");
	unlink((string(g_dir) + "/PP.A.png").c_str());
	unlink((string(g_dir) + "/PP.B.png").c_str());
}

/* A stop during the conversions cancels the one under way, forgets the games and writes nothing more. */
static void test_convert_stop(void)
{
	static const char *const names[] = { "PP.S1", "PP.S2", "PP.S3", "PP.S4", "PP.S5", "PP.S6", 0 };
	char png[512];
	int i;
	int n = 0;

	bnCoverIdleDelay = 300;
	bnCoverSwapWait = 0;
	for (i = 0; names[i] != 0; i++) {
		path(png, (string(names[i]) + ".png").c_str());
		writePng(png, 64, 64, redGreen);
	}
	giveGames(names, g_ctime);
	for (i = 0; i < 2000 && !exists("PP.S1.tm2"); i++) { /* the first file is written: the thread runs */
		CoverConvertFrame(0, 0);
		usleep(10000);
	}
	TEST_ASSERT_TRUE(exists("PP.S1.tm2"));
	CoverConvertStop();
	TEST_ASSERT_FALSE(CoverConvertBusy());
	for (i = 0; names[i] != 0; i++)
		n += exists((string(names[i]) + ".tm2").c_str());
	for (i = 0; i < 100; i++) { /* idle frames: no thread starts again */
		CoverConvertFrame(0, 0);
		usleep(10000);
	}
	for (i = 0; names[i] != 0; i++) {
		n -= exists((string(names[i]) + ".tm2").c_str());
		CoverArchiveRemove(names[i]);
		unlink((string(g_dir) + "/" + names[i] + ".png").c_str());
	}
	TEST_ASSERT_EQUAL_INT(0, n);                 /* nothing written after the stop */
	TEST_ASSERT_EQUAL_INT(0, temps());
}

static int converted(const char *const *names)
{
	int n = 0;
	int i;

	for (i = 0; names[i] != 0; i++)
		n += exists((string(names[i]) + ".tm2").c_str());
	return n;
}

/* A hold cancels the conversion under way and returns once it has ended; no other starts until the release. */
static void test_convert_hold(void)
{
	static const char *const names[] = { "PP.H1", "PP.H2", "PP.H3", "PP.H4", "PP.H5", "PP.H6", 0 };
	char png[512];
	int writing;
	int i;
	int n;

	bnCoverIdleDelay = 300;
	bnCoverSwapWait = 0;
	for (i = 0; names[i] != 0; i++) {
		path(png, (string(names[i]) + ".png").c_str());
		writePng(png, 256, 256, redGreen);
	}
	giveGames(names, g_ctime);
	for (i = 0; i < 2000 && !exists("PP.H1.tm2"); i++) { /* the first file is written: the thread runs */
		CoverConvertFrame(0, 0);
		usleep(10000);
	}
	TEST_ASSERT_TRUE(exists("PP.H1.tm2"));
	CoverConvertHold(1);
	writing = temps(); /* no write under way */
	n = converted(names);
	for (i = 0; i < 100; i++) { /* idle frames under the hold */
		CoverConvertFrame(0, 0);
		usleep(10000);
	}
	n -= converted(names);
	CoverConvertHold(0);
	TEST_ASSERT_EQUAL_INT(0, writing);
	TEST_ASSERT_EQUAL_INT(0, n);
	frames(0, 60000);
	TEST_ASSERT_EQUAL_INT(6, converted(names));
	CoverConvertStop();
	for (i = 0; names[i] != 0; i++) {
		CoverArchiveRemove(names[i]);
		unlink((string(g_dir) + "/" + names[i] + ".png").c_str());
	}
}

/* A file whose ctime is not the one the last import gave for its game is stale; the first byte, which the
   import does not compare, does not count; a game the import did not give, or no games, keeps its file. */
static void test_stale_cover(void)
{
	static const char *const names[] = { "PP.SAME", 0 };
	static const char jacket[] = "pfs:/PP.SAME/res/jkt_001.png";
	unsigned char rgba[4 * 4 * 4];
	unsigned char *f;
	int size;

	giveGames(names, g_ctime);
	memset(rgba, 0x40, sizeof(rgba));
	TEST_ASSERT_EQUAL_INT(0, Tim2CoverEncode(rgba, 4, 4, g_ctime, &f, &size));
	TEST_ASSERT_FALSE(CoverConvertStale(jacket, f));
	f[8] = 0x55;
	TEST_ASSERT_FALSE(CoverConvertStale(jacket, f));
	f[9]++;
	TEST_ASSERT_TRUE(CoverConvertStale(jacket, f));
	TEST_ASSERT_FALSE(CoverConvertStale("pfs:/PP.OTHER/res/jkt_001.png", f));
	TEST_ASSERT_FALSE(CoverConvertStale("pfs:/PP.SAME/res/other.png", f));
	f[9]--;
	f[15]++;
	TEST_ASSERT_TRUE(CoverConvertStale(jacket, f));
	CoverConvertStop(); /* no games */
	TEST_ASSERT_FALSE(CoverConvertStale(jacket, f));
	free(f);
}

/* Without the archive folder, the converter makes it with the first file. */
static void test_convert_no_folder(void)
{
	static const char *const names[] = { "PP.NF", 0 };
	char png[512];
	char dir[512];

	bnCoverIdleDelay = 300;
	path(png, "PP.NF.png");
	writePng(png, 64, 64, redGreen);
	path(dir, "new");
	bnCoverDir = dir;
	giveGames(names, g_ctime);
	frames(0, 20000);
	CoverConvertStop();
	bnCoverDir = g_dir;
	TEST_ASSERT_TRUE(exists("new/PP.NF.tm2"));
	unlink((string(g_dir) + "/new/PP.NF.tm2").c_str());
	rmdir(dir);
	unlink(png);
}

/* crt1 calls main, which is bn's: the link wraps it (ld --wrap main). */
extern "C" int __wrap_main(int, char **)
{
	startTests();
	TEST_ASSERT_NOT_NULL(getcwd(g_dir, sizeof(g_dir) - 16));
	strcat(g_dir, "/covers");
	mkdir(g_dir, 0755);
	bnCoverDir = g_dir;
	snprintf(g_jacket, sizeof(g_jacket), "%s/%%s.png", g_dir);
	bnCoverJacket = g_jacket;
	UNITY_BEGIN();
	RUN_TEST(test_encode_header_and_colors);
	RUN_TEST(test_encode_palette_use);
	RUN_TEST(test_encode_alpha_and_ctime);
	RUN_TEST(test_encode_refuses_size);
	RUN_TEST(test_write_and_remove);
	RUN_TEST(test_write_fails_cleanly);
	RUN_TEST(test_map_url);
	RUN_TEST(test_jacket_partition);
	RUN_TEST(test_cover_check);
	RUN_TEST(test_clean_temps);
	RUN_TEST(test_convert_no_folder); /* first: the converter has not looked for temporary files yet */
	RUN_TEST(test_convert_games);
	RUN_TEST(test_convert_once_per_session);
	RUN_TEST(test_convert_stop);
	RUN_TEST(test_convert_hold);
	RUN_TEST(test_stale_cover);
	return UNITY_END();
}
