/*
 * The groups of a MiniDisc: the disc title of a NetMD disc holds the disc name and the groups of tracks as
 * "0;disc name//1-3;group name//4;group name//...".
 */

#ifndef MDGROUP_H
#define MDGROUP_H

/* the size of the disc title buffers */
#define MD_DISCNAME_MAX 1785

/* The first and the last track of a group, for MDGroup_GetTrackNo, MDGroup_AddTrack and MDGroup_RemoveTrack. */
#define MD_FIRST_TRACK (-1)
#define MD_LAST_TRACK (-2)

#define MD_NO_TRACK (-1) /* the track numbers of a group without tracks */

/* One part of the disc title: the disc name (tracks 0-0) or a group of tracks. */
typedef struct GROUPINFO {
	char *Name;  /* from the disc title as read */
	char *Name2; /* from the title with half-width digits (MDGroup_LoadName2) */
	int FirstTrNo; /* or MD_NO_TRACK */
	int LastTrNo;
	struct GROUPINFO *pNext;
} GROUPINFO;

int MDGroup_Init(char *DiscName, int TrackNum);
int MDGroup_Free(void);
int MDGroup_LoadName2(char *DiscName2);
int MDGroup_IsGroupPartition(char *p);
unsigned char MDGroup_GetPartCount(char *DiscName);
unsigned char MDGroup_GetGroupCount(void);
int MDGroup_AnalyzeGroupInfo(GROUPINFO *grpptr, int Index, int bName);
int MDGroup_GetTrackNo(int Index, int Track);
int MDGroup_SortGroup(int Index);
int MDGroup_AddTrack(int Index, int Track, char Mode);
int MDGroup_RemoveTrack(int Index, char Mode);
char *MDGroup_GetGroupDiscName(void);
char *MDGroup_GetGroupDiscName2(void);

#endif
