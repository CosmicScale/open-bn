/*
 * The cover converter: writes the archive file of each game that has none from its jacket image, read from the
 * partition of the game, on a thread of its own and only while bn is idle.
 */

#ifndef COVERCONVERT_H
#define COVERCONVERT_H

#include <string>

/* Milliseconds without a key, a load or a hold before bn counts as idle, and of the wait after a conversion
   that made the console swap. */
extern int bnCoverIdleDelay;
extern int bnCoverSwapWait;
/* The jacket image of a partition: a format with one %s, for the name of the partition. */
extern const char *bnCoverJacket;

/* A game of the disk: its partition and the ctime of the partition; state belongs to the converter. */
struct CoverGame {
	char partition[33];
	unsigned char ctime[8];
	unsigned char state;
};

void CoverConvertGames(CoverGame *games, int count);
void CoverConvertQueue(const char *partition);
bool CoverConvertStale(const string &jacket, const unsigned char *file);
void CoverConvertFrame(int input, int loading);
void CoverConvertHold(int on);
void CoverConvertHoldOnce(int *held, int on);
void CoverConvertStop(void);
int CoverConvertBusy(void);

#endif
