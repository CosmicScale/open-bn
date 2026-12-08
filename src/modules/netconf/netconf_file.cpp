/*
 * Reader and writer of the network settings files in the netcnf format: a header line, then a [device] and a
 * [network] section of "key value" lines.
 */

#include <stdio.h>
#include <ctype.h>
#include <string.h>
#include <string>
#include "netconf_file.h"

/* The sections of the file, the indexes of _str_SectionName. */
enum {
	SECTION_DEVICE,
	SECTION_NETWORK,
};

/* The keys of [device], the indexes of _str_DevNameTbl. */
enum {
	DEV_TYPE,
	DEV_VENDOR,
	DEV_PRODUCT,
};

/* The keys of [network], the indexes of _str_IfcNameTbl. */
enum {
	IFC_TYPE,
	IFC_DHCP,
	IFC_ADDRESS,
	IFC_NETMASK,
	IFC_ROUTE,
	IFC_NAMESERVER,
	IFC_DNS_NEGO,
	IFC_AUTH_NAME,
	IFC_AUTH_KEY,
	IFC_PPPOE,
};

/* The characters that separate the words of a line. */
#define WHITESPACE " \t\r\n"

#define NUMBER_OF(array) (sizeof(array) / sizeof((array)[0]))

static const char *_str_HeaderName = "# <Sony Computer Entertainment Inc.>";
static const char *_str_SectionName[] = { "[device]", "[network]" };
static const char *_str_DevNameTbl[] = { "type", "vendor", "product" };
static const char *_str_IfcNameTbl[] = {
	"type",
	"dhcp",
	"address",
	"netmask",
	"route",
	"nameserver",
	"want.dns1_nego",
	"auth_name",
	"auth_key",
	"pppoe",
};
static const char *_str_TypeNameTbl[] = { "eth", "ppp", "nic" };

/* Returns the index of name in the count names of table, or -1. */
static int _findName(const string &name, const char **table, int count)
{
	for (int i = 0; i < count; i++) {
		if (name.compare(table[i]) == 0)
			return i;
	}
	return -1;
}

/*
 * Returns the first double-quoted string of line at or after pos, without the quotes, and moves pos past its
 * closing quote; an empty string if there is none.
 */
static string _getString(const string &line, int &pos)
{
	string str;

	pos = line.find('"', pos);
	if (pos != string::npos) {
		pos++;
		int end = line.find('"', pos);
		if (end != string::npos) {
			str = line.substr(pos, end - pos);
			pos = end + 1;
		}
	}
	return str;
}

/* Returns the word of line that follows the word key, or an empty string. */
static string _getNext(const string &key, const string &line)
{
	string word;
	int found = 0;
	int pos, end;

	for (pos = 0; pos != string::npos; pos = line.find_first_not_of(WHITESPACE, end)) {
		end = line.find_first_of(WHITESPACE, pos);
		if (found) {
			if (end != string::npos)
				word = line.substr(pos, end - pos);
			else
				word = string(line.c_str() + pos);
			break;
		}
		if (end != string::npos) {
			/* NOTE: bug: compares only the length of the word, so a word that is a prefix of key counts as key */
			if (strncmp(key.c_str(), line.c_str() + pos, end - pos) == 0)
				found = 1;
		} else {
			if (strcmp(key.c_str(), line.c_str() + pos) == 0)
				found = 1;
		}
	}
	return word;
}

/* Returns the address written in dotted form in str, or 0 if str is not one. */
unsigned int _getIP2I(char *str)
{
	unsigned int ip = 0;

	for (int i = 0; i < 4; i++) {
		unsigned int octet = 0;
		while (isdigit(*str))
			octet = octet * 10 + (*str++ - '0');
		if (i < 3 && *str != '.')
			return 0;
		if (i == 3 && *str != '\0')
			return 0;
		if (octet > 255)
			return 0;
		ip = (ip >> 8) | (octet << 24);
		str++;
	}
	return ip;
}

/* Returns the dotted form of the address ip, in a buffer that the next call overwrites. */
static char *_getI2IP(unsigned int ip)
{
	static char num[32];
	char *p = num;

	for (int i = 0; i < 4; i++) {
		sprintf(p, "%d", ip & 0xff);
		ip >>= 8;
		if (i < 3) {
			strcat(p, ".");
			p += strlen(p);
		}
	}
	return num;
}

/* Reads the characters of str from fp; returns 0 if they are all there, -1 at the first one that differs. */
static int fstrcmp(FILE *fp, const char *str)
{
	while (*str) {
		if (fgetc(fp) != *str++)
			return -1;
	}
	return 0;
}

/* Sets the item of [device] named key from value; returns 0, or 1 for an unknown key. */
static int _netconf_read_dev(NET_CONFIG *config, const string &key, const string &value)
{
	int pos = 0;

	switch (_findName(key, _str_DevNameTbl, NUMBER_OF(_str_DevNameTbl))) {
	case DEV_TYPE:
		config->dev_type = _findName(value, _str_TypeNameTbl, NUMBER_OF(_str_TypeNameTbl));
		return 0;
	case DEV_VENDOR:
		config->vendor = _getString(value, pos);
		return 0;
	case DEV_PRODUCT:
		config->product = _getString(value, pos);
		return 0;
	}
	return 1;
}

/* Sets the item of [network] named key from value; returns 0, or 1 for an unknown key. */
static int _netconf_read_ifc(NET_CONFIG *config, const string &key, const string &value)
{
	int pos = 0;

	switch (_findName(key, _str_IfcNameTbl, NUMBER_OF(_str_IfcNameTbl))) {
	case IFC_TYPE:
		config->ifc_type = _findName(value, _str_TypeNameTbl, NUMBER_OF(_str_TypeNameTbl));
		return 0;
	case IFC_DHCP: /* "-dhcp" is not a key: it leaves dhcp as it was */
		config->dhcp = 1;
		return 0;
	case IFC_ADDRESS:
		config->address = _getIP2I((char *)value.c_str());
		return 0;
	case IFC_NETMASK:
		config->netmask = _getIP2I((char *)value.c_str());
		return 0;
	case IFC_ROUTE: /* "add -net 0.0.0.0 gw <address> netmask 0.0.0.0" */
		config->gateway = _getIP2I((char *)_getNext("gw", value).c_str());
		return 0;
	case IFC_NAMESERVER: /* "add <address>": into the first of the two that is still 0 */
		for (int i = 0; i < 2; i++) {
			if (config->nameserver[i] == 0) {
				config->nameserver[i] = _getIP2I((char *)_getNext("add", value).c_str());
				break;
			}
		}
		return 0;
	case IFC_DNS_NEGO:
		config->dns_nego = 1;
		return 0;
	case IFC_AUTH_NAME:
		config->auth_name = _getString(value, pos);
		return 0;
	case IFC_AUTH_KEY:
		config->auth_key = _getString(value, pos);
		return 0;
	case IFC_PPPOE:
		config->pppoe = 1;
		return 0;
	}
	return 1;
}

void netconf_init(NET_CONFIG *config)
{
	config->pppoe = 0;
	config->dhcp = 0;
	config->dns_nego = 0;
	config->dev_type = NETCNF_TYPE_NIC;
	config->ifc_type = NETCNF_TYPE_NIC;
	config->address = 0;
	config->netmask = 0xffffff; /* 255.255.255.0 */
	config->gateway = 0;
	for (int i = 0; i < 2; i++)
		config->nameserver[i] = 0;
	config->vendor.erase();
	config->product.erase();
	config->auth_name.erase();
	config->auth_key.erase();
}

/* Returns 0 if the file at path starts with the header of a settings file, -1 otherwise. */
int netconf_check(const char *path)
{
	int ret = -1;
	FILE *fp = fopen(path, "r");

	if (fp != NULL) {
		if (fstrcmp(fp, _str_HeaderName) == 0)
			ret = 0;
		fclose(fp);
	}
	return ret;
}

/* Reads the settings file fp into config over the items it already has; returns 0, or -1 if fp is not one. */
int netconf_read(NET_CONFIG *config, FILE *fp)
{
	char buf[512];

	if (fstrcmp(fp, _str_HeaderName) != 0)
		return -1;
	int section = -1;
	while (fgets(buf, sizeof(buf), fp)) {
		string line(buf);
		int pos;

		pos = line.find_last_not_of(WHITESPACE);
		if (pos != string::npos)
			line.erase(pos + 1);
		else
			line.erase();
		if (line.length() == 0)
			continue;

		/* the key, then the rest of the line as its value */
		string key;
		pos = line.find_first_of(WHITESPACE);
		if (pos != string::npos) {
			key = line.substr(0, pos);
			line.erase(0, pos + 1);
		} else {
			key = line;
			line.erase();
		}
		pos = line.find_first_not_of(WHITESPACE);
		if (pos != string::npos)
			line.erase(0, pos);

		int new_section = _findName(key, _str_SectionName, NUMBER_OF(_str_SectionName));
		if (new_section >= 0) {
			section = new_section;
			continue;
		}
		switch (section) {
		case SECTION_DEVICE:
			_netconf_read_dev(config, key, line);
			break;
		case SECTION_NETWORK:
			_netconf_read_ifc(config, key, line);
			break;
		}
	}
	return 0;
}

/* Writes config to fp as a settings file, with the lines of its interface type; returns 0. */
int netconf_write(NET_CONFIG *config, FILE *fp)
{
	fprintf(fp, "%s\n\n", _str_HeaderName);

	fprintf(fp, "%s\n", _str_SectionName[SECTION_DEVICE]);
	/* NOTE: bug: an unknown type name in the file was read as -1, which indexes before the table */
	fprintf(fp, "%s %s\n", _str_DevNameTbl[DEV_TYPE], _str_TypeNameTbl[config->dev_type]);
	fprintf(fp, "%s \"%s\"\n", _str_DevNameTbl[DEV_VENDOR], config->vendor.c_str());
	fprintf(fp, "%s \"%s\"\n", _str_DevNameTbl[DEV_PRODUCT], config->product.c_str());

	fprintf(fp, "\n%s\n", _str_SectionName[SECTION_NETWORK]);
	fprintf(fp, "%s %s\n", _str_IfcNameTbl[IFC_TYPE], _str_TypeNameTbl[config->ifc_type]);
	/* "-dhcp" turns it off; a PPPoE connection never uses it */
	fprintf(fp, "%s%s\n", (config->dhcp && !config->pppoe) ? "" : "-", _str_IfcNameTbl[IFC_DHCP]);
	switch (config->ifc_type) {
	case NETCNF_TYPE_ETH:
	case NETCNF_TYPE_NIC:
		if (!config->dhcp) {
			fprintf(fp, "%s %s\n", _str_IfcNameTbl[IFC_ADDRESS], _getI2IP(config->address));
			fprintf(fp, "%s %s\n", _str_IfcNameTbl[IFC_NETMASK], _getI2IP(config->netmask));
			fprintf(fp, "%s add -net 0.0.0.0 gw %s netmask 0.0.0.0\n", _str_IfcNameTbl[IFC_ROUTE],
			    _getI2IP(config->gateway));
		}
		break;
	case NETCNF_TYPE_PPP:
		fprintf(fp, "%s \"%s\"\n", _str_IfcNameTbl[IFC_AUTH_NAME], config->auth_name.c_str());
		fprintf(fp, "%s \"%s\"\n", _str_IfcNameTbl[IFC_AUTH_KEY], config->auth_key.c_str());
		fprintf(fp, "%s add -net 0.0.0.0 netmask 0.0.0.0\n", _str_IfcNameTbl[IFC_ROUTE]);
		if (config->pppoe)
			fprintf(fp, "%s\n", _str_IfcNameTbl[IFC_PPPOE]);
		break;
	}
	for (int i = 0; i < 2; i++) {
		if (config->dns_nego) /* "want.dns1_nego" and "want.dns2_nego"; the reader knows only the first */
			fprintf(fp, "want.dns%d_nego\n", i + 1);
		else if (config->nameserver[i] != 0)
			fprintf(fp, "%s add %s\n", _str_IfcNameTbl[IFC_NAMESERVER], _getI2IP(config->nameserver[i]));
	}
	return 0;
}
