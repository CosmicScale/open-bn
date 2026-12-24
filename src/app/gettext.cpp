/*
 * Pad-help labels shown while a text field is being edited (TextIM), from the
 * TEXT elements of the system script fg.xml, so that a language pack
 * translates them without a different bn. Enter and Back show in every text
 * input; Delete and Convert only with the software keyboard on screen.
 */

#include <stdlib.h>
#include "gettext.h"
#include "textelement.h"

#define FG_XML "/opt0/bn/script/system/fg.xml"
#define TEXT_COUNT 4

/* "Delete", "Back", "Enter", "Convert": the id of each TEXT element and the
   label used when fg.xml has no such element. Back and Enter are the labels
   fg.xml already has for the buttons of the message boxes. */
static const char *const s_id[TEXT_COUNT] = { "skb_btn_delete", "msgtop_btn_back", "msgtop_btn_enter",
	"skb_btn_convert" };
static const char *s_text[TEXT_COUNT] = { "Delete", "Back", "Enter", "Convert" };
static char *s_read[TEXT_COUNT]; /* the labels read from a file, to free */
static int s_loaded;

/* Longest label in bytes: the system script fg keeps each label in 8 cells
   (32 bytes with the NUL) and copies it there without a bound; a longer one
   runs into the next label, and fg then makes both again over and over. */
#define TEXT_MAX 31

void LoadTexts(const char *path)
{
	char *text[TEXT_COUNT];
	int n;

	s_loaded = 1;
	ReadTextElements(path, s_id, text, TEXT_COUNT, TEXT_MAX);
	for (n = 0; n < TEXT_COUNT; n++) {
		if (text[n] != 0) {
			free(s_read[n]);
			s_read[n] = text[n];
			s_text[n] = text[n];
		}
	}
}

const char *GetText(int n)
{
	if (!s_loaded)
		LoadTexts(FG_XML);
	if ((unsigned)n >= TEXT_COUNT)
		return "?????";
	return s_text[n];
}
