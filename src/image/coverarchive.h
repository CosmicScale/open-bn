/*
 * The cover archive of the Game Collection: one TIM2 file per game partition in /opt0/covers, read in place
 * of the jacket image (res/jkt_001.png) of the partition.
 */

#ifndef COVERARCHIVE_H
#define COVERARCHIVE_H

#include <string>

extern const char *bnCoverDir;

struct _ImgDecStatus;

int CoverArchiveWrite(const char *partition, const char *image, const unsigned char *ctime, _ImgDecStatus *status);
int CoverArchiveRemove(const char *partition);
int CoverArchiveCleanTemps(void);
bool CoverArchiveMapUrl(string &url);
bool CoverArchivePartition(const string &url, string &partition);

#endif
