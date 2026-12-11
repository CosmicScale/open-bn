/*
 * The cover archive of the Game Collection: one TIM2 file per game partition in /opt0/covers, read in place
 * of the jacket image (res/jkt_001.png) of the partition.
 */

#ifndef COVERARCHIVE_H
#define COVERARCHIVE_H

#include <string>

extern const char *bnCoverDir;

int CoverArchiveWrite(const char *partition, const char *image);
int CoverArchiveRemove(const char *partition);
bool CoverArchiveMapUrl(string &url);

#endif
