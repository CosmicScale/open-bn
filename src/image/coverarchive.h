/*
 * The cover archive of the Game Collection: one TIM2 file per game partition in /opt0/covers, read in place
 * of the jacket image (res/jkt_001.png) of the partition.
 */

#ifndef COVERARCHIVE_H
#define COVERARCHIVE_H

#include <string>

extern const char *bnCoverDir;

/* Why the archive file of a game was not shown and its jacket image was decoded instead. A missing, unusable or
   stale file is converted again; a lack of memory or texture space is not the file's fault. */
enum CoverFallback {
	COVER_MISSING = 1,  /* the file cannot be opened */
	COVER_INVALID,      /* empty, short, not a TIM2 or with a header bn cannot load */
	COVER_STALE,        /* made for an older partition of the same name: its ctime is another */
	COVER_NO_MEMORY     /* no buffer for the file or no texture */
};

int CoverArchiveWrite(const char *partition, const char *image, const unsigned char *ctime, const unsigned int *gen);
int CoverArchiveStore(const char *partition, const unsigned char *file, int size, const unsigned int *gen);
int CoverArchiveRemove(const char *partition);
unsigned int CoverArchiveGeneration(void);
int CoverArchiveCleanTemps(void);
bool CoverArchiveMapUrl(string &url);
bool CoverArchivePartition(const string &url, string &partition);
bool CoverArchiveStale(const string &jacket, const unsigned char *file, unsigned int size);

/* The session map, built from the listing of hdd0: made by each import. */
struct CoverMap;
CoverMap *CoverMapNew(int max);
void CoverMapAdd(CoverMap *m, const char *partition, const unsigned char *ctime);
void CoverMapPublish(CoverMap *m);
bool CoverMapFind(const char *partition, unsigned char *ctime);

#endif
