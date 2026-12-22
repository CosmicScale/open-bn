/*
 * The TEXT elements of the pages of the scripts, for the texts that bn and its modules show themselves, so that a
 * language pack translates them too.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xml/xmlparse_ns.h"
#include "xml/xml_nodelist.h"
#include "xml/xml_nnmap.h"
#include "app/textelement.h"

/* A copy of value cut to max bytes, never in the middle of a UTF-8 character; 0 when out of memory. */
static char *copy_text(const char *value, size_t max)
{
	size_t len = strlen(value);
	char *p;

	if (len > max) {
		len = max;
		while (len > 0 && ((unsigned char)value[len] & 0xc0) == 0x80)
			len--;
	}
	p = (char *)malloc(len + 1);
	if (p != 0) {
		memcpy(p, value, len);
		p[len] = 0;
	}
	return p;
}

/* The whole file with a NUL at the end, or 0. */
static char *read_file(const char *path)
{
	FILE *fp = fopen(path, "rb");
	char *p = 0;
	long size;

	if (fp == 0)
		return 0;
	if (fseek(fp, 0, SEEK_END) == 0 && (size = ftell(fp)) >= 0) {
		rewind(fp);
		p = (char *)malloc(size + 1);
		if (p != 0 && fread(p, 1, size, fp) != (size_t)size) {
			free(p);
			p = 0;
		}
		if (p != 0)
			p[size] = 0;
	}
	fclose(fp);
	return p;
}

/* Puts in value the attribute name of node; false when node has none. */
static bool attribute(Node node, const char *name, XMLString &value)
{
	Node a = node.get_attributes().getNamedItem(XMLString(name, false));

	if (a == 0 || a.get_nodeType() == 0)
		return false;
	value = a.get_nodeValue();
	return true;
}

void ReadTextElements(const char *path, const char *const *id, char **text, int count, size_t max)
{
	char *xml;
	unsigned long i;
	int n;

	for (n = 0; n < count; n++)
		text[n] = 0;
	xml = read_file(path);
	if (xml == 0)
		return;
	Document doc = XmlParse::ParseString(xml);
	free(xml);
	if (doc == 0)
		return;

	NodeList list = doc.getElementsByTagName(XMLString("TEXT", false));

	for (i = 0; i < list.get_length(); i++) {
		XMLString elementId, value;

		if (!attribute(list.item(i), "id", elementId) || !attribute(list.item(i), "value", value))
			continue;
		for (n = 0; n < count; n++) {
			/* The first element with the id, as the scripts take it. */
			if (text[n] == 0 && strcmp((const char *)elementId.GetBufferPointer(), id[n]) == 0)
				text[n] = copy_text((const char *)value.GetBufferPointer(), max);
		}
	}
}
