/*
 * The paths of the security files the ICV manager keeps: each file has a main copy and a backup in the system
 * directory and a third copy in the hidden core directory.
 */
#include <stdio.h>
#include <sys/types.h>

#include "tc_icvman.h"

#define ICV_MAIN_EXT ".dat"
#define ICV_BACKUP_EXT ".da0"

void make_paths_smd(u_char id, char paths[ICV_PATH_COUNT][ICV_PATH_MAX])
{
	sprintf(paths[0], "%s%s/%02x%02x%s", ICV_SYSTEM_DIR, "misc", id, 0, ICV_MAIN_EXT);
	sprintf(paths[1], "%s%s/%02x%02x%s", ICV_SYSTEM_DIR, "misc", id, 0, ICV_BACKUP_EXT);
	sprintf(paths[2], "%s%s/%02x%02x%s", ICV_CORE_DIR, "misc", id, 0, ICV_MAIN_EXT);
}

void make_paths_icv(u_char id, char paths[ICV_PATH_COUNT][ICV_PATH_MAX])
{
	sprintf(paths[0], "%s%s/%02x%02x%s", ICV_SYSTEM_DIR, "misc", id, 1, ICV_MAIN_EXT);
	sprintf(paths[1], "%s%s/%02x%02x%s", ICV_SYSTEM_DIR, "misc", id, 1, ICV_BACKUP_EXT);
	sprintf(paths[2], "%s%s/%02x%02x%s", ICV_CORE_DIR, "misc", id, 1, ICV_MAIN_EXT);
}

void make_paths_colist(u_char id, char paths[ICV_PATH_COUNT][ICV_PATH_MAX])
{
	sprintf(paths[0], "%s%s/%02x%s", ICV_SYSTEM_DIR, "colist", id, ICV_MAIN_EXT);
	sprintf(paths[1], "%s%s/%02x%s", ICV_SYSTEM_DIR, "colist", id, ICV_BACKUP_EXT);
	sprintf(paths[2], "%s%s/%02x%s", ICV_CORE_DIR, "colist", id, ICV_MAIN_EXT);
}

void make_paths_ustat(u_char *id, char paths[ICV_PATH_COUNT][ICV_PATH_MAX])
{
	sprintf(paths[0], "%s%s/%02x%02x%02x%s", ICV_SYSTEM_DIR, "status", id[0], id[1], id[2], ICV_MAIN_EXT);
	sprintf(paths[1], "%s%s/%02x%02x%02x%s", ICV_SYSTEM_DIR, "status", id[0], id[1], id[2], ICV_BACKUP_EXT);
	sprintf(paths[2], "%s%s/%02x%02x%02x%s", ICV_CORE_DIR, "status", id[0], id[1], id[2], ICV_MAIN_EXT);
}

void make_paths_dnk(u_char *id, char paths[ICV_PATH_COUNT][ICV_PATH_MAX])
{
	sprintf(paths[0], "%s%s/%02x%02x%02x%s", ICV_SYSTEM_DIR, "dnk", id[0], id[1], id[2], ICV_MAIN_EXT);
	sprintf(paths[1], "%s%s/%02x%02x%02x%s", ICV_SYSTEM_DIR, "dnk", id[0], id[1], id[2], ICV_BACKUP_EXT);
	sprintf(paths[2], "%s%s/%02x%02x%02x%s", ICV_CORE_DIR, "dnk", id[0], id[1], id[2], ICV_MAIN_EXT);
}

void make_paths_cert_node(u_char *id, char paths[ICV_PATH_COUNT][ICV_PATH_MAX])
{
	sprintf(paths[0], "%s%s/%02x%02x%02x%02x%s", ICV_SYSTEM_DIR, "cert", id[0], id[1], id[2], 1, ICV_MAIN_EXT);
	sprintf(paths[1], "%s%s/%02x%02x%02x%02x%s", ICV_SYSTEM_DIR, "cert", id[0], id[1], id[2], 1, ICV_BACKUP_EXT);
	sprintf(paths[2], "%s%s/%02x%02x%02x%02x%s", ICV_CORE_DIR, "cert", id[0], id[1], id[2], 1, ICV_MAIN_EXT);
}

void make_paths_cert_sp(u_char *id, char paths[ICV_PATH_COUNT][ICV_PATH_MAX])
{
	sprintf(paths[0], "%s%s/%02x%02x%02x%02x%s", ICV_SYSTEM_DIR, "cert", id[0], id[1], id[2], 2, ICV_MAIN_EXT);
	sprintf(paths[1], "%s%s/%02x%02x%02x%02x%s", ICV_SYSTEM_DIR, "cert", id[0], id[1], id[2], 2, ICV_BACKUP_EXT);
	sprintf(paths[2], "%s%s/%02x%02x%02x%02x%s", ICV_CORE_DIR, "cert", id[0], id[1], id[2], 2, ICV_MAIN_EXT);
}

void make_paths_ekb(u_char *id, char paths[ICV_PATH_COUNT][ICV_PATH_MAX])
{
	sprintf(paths[0], "%s%s/%02x%02x%02x%s", ICV_SYSTEM_DIR, "ekb", id[0], id[1], id[2], ICV_MAIN_EXT);
	sprintf(paths[1], "%s%s/%02x%02x%02x%s", ICV_SYSTEM_DIR, "ekb", id[0], id[1], id[2], ICV_BACKUP_EXT);
	sprintf(paths[2], "%s%s/%02x%02x%02x%s", ICV_CORE_DIR, "ekb", id[0], id[1], id[2], ICV_MAIN_EXT);
}
