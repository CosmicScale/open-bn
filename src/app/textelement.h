/*
 * The TEXT elements of the pages of the scripts, the texts a language pack translates (textelement.cpp).
 */

#ifndef TEXTELEMENT_H
#define TEXTELEMENT_H

#include <stddef.h>

/*
 * Looks in the XML file at path for the count TEXT elements with the ids of id, and puts in text[n] the value of the
 * first one with id[n]: a copy to free, cut to max bytes on a UTF-8 character boundary. text[n] is 0 when there is
 * none, or when the file cannot be read.
 */
void ReadTextElements(const char *path, const char *const *id, char **text, int count, size_t max);

#endif
