/*
 * The network settings as a netcnf file holds them (Sony's format of the network configuration files): a [device]
 * section for the adaptor and a [network] section for the interface, read and written by netconf_file.cpp.
 */

#ifndef NETCONF_FILE_H
#define NETCONF_FILE_H

#include <stdio.h>
#include <string>

/* The values of "type", indexes of the type names "eth", "ppp", "nic". */
enum {
	NETCNF_TYPE_ETH,
	NETCNF_TYPE_PPP,
	NETCNF_TYPE_NIC, /* the network adaptor */
};

/*
 * One configuration. The addresses are IPv4 addresses with the first byte of the dotted form in the lowest byte
 * (as in memory, network order).
 */
typedef struct {
	/* [device] */
	/* 0x00 */ int dev_type; /* "type", NETCNF_TYPE_* */
	/* 0x04 */ string vendor;
	/* 0x08 */ string product;
	/* [network] */
	/* 0x0C */ int ifc_type; /* "type", NETCNF_TYPE_* */
	/* 0x10 */ int pppoe;    /* "pppoe": a PPPoE connection, with auth_name and auth_key */
	/* 0x14 */ int dhcp;     /* "dhcp": the address is assigned by DHCP */
	/* 0x18 */ int dns_nego; /* "want.dnsN_nego": the DNS servers are assigned automatically */
	/* 0x1C */ unsigned int address;
	/* 0x20 */ unsigned int netmask;
	/* 0x24 */ unsigned int gateway; /* the default route */
	/* 0x28 */ unsigned int nameserver[2]; /* the DNS servers, 0 for none */
	/* 0x30 */ string auth_name; /* the PPPoE user id */
	/* 0x34 */ string auth_key;  /* the PPPoE password */
} NET_CONFIG; /* size = 0x38 */

unsigned int _getIP2I(char *str);

void netconf_init(NET_CONFIG *config);
int netconf_check(const char *path);
int netconf_read(NET_CONFIG *config, FILE *fp);
int netconf_write(NET_CONFIG *config, FILE *fp);

#endif
