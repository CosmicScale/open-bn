/*
 * The cover converter: writes the archive file of a game from the jacket image bn decoded in its place, read
 * back from the decoder's cache, on a thread of its own and only while bn is idle.
 */

#ifndef COVERCONVERT_H
#define COVERCONVERT_H

#include <string>

/* Milliseconds without a key, a load or a hold before bn counts as idle, and of the wait after a conversion
   that made the console swap. */
extern int bnCoverIdleDelay;
extern int bnCoverSwapWait;

void CoverConvertQueue(const char *partition, const string &cacheName);
void CoverConvertFrame(int input, int loading);
void CoverConvertHold(int on);
void CoverConvertStop(void);
int CoverConvertBusy(void);

#endif
