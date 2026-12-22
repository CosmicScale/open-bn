/*
 * The groups of a MiniDisc: the disc title of a NetMD disc holds the disc name and the groups of tracks as
 * "0;disc name//1-3;group name//4;group name//...".
 */

#ifndef MDGROUP_H
#define MDGROUP_H

/* the size of the disc title buffers */
#define MD_DISCNAME_MAX 1785

/* One part of the disc title: the disc name (tracks 0-0) or a group of tracks. */
typedef struct GROUPINFO {
	char *Name;  /* from the disc title as read */
	char *Name2; /* from the title with half-width digits (MDGroup_LoadName2) */
	int FirstTrNo; /* -1: a group without tracks */
	int LastTrNo;
	struct GROUPINFO *pNext;
} GROUPINFO;

int MDGroup_Init(char *DiscName, int TrackNum);
int MDGroup_Free(void);
int MDGroup_LoadName2(char *DiscName2);
int MDGroup_IsGroupPartition(char *p);
unsigned char MDGroup_GetPartCount(char *DiscName);
unsigned char MDGroup_GetGroupCount(void);
int MDGroup_GetTrackCount(int Index);
int MDGroup_AnalyzeGroupInfo(GROUPINFO *grpptr, int Index, int bName);
int MDGroup_GetTrackNo(int Index, int Track);
int MDGroup_PutTrackNo(int Index, int Track);
int MDGroup_GetGroupNo(int Track);
int MDGroup_GetPostGroupNo(int Track);
int MDGroup_SortGroup(int Index);
int MDGroup_AddTrack(int Index, int Track, char Mode);
int MDGroup_RemoveTrack(int Index, char Mode);
void MDGroup_GetDiscName(char *DiscName, int bName);
void MDGroup_GetGroupName(char *GroupName, int Index, int bName);
int MDGroup_PutDiscName(char *DiscName, int bName);
void MDGroup_PutGroupName(char *GroupName, int Index, int bName);
int MDGroup_CreateGroup(void);
int MDGroup_DeleteGroup(int Index);
int MDGroup_ForwardGroup(int Index, int EndIndex, int Num);
int MDGroup_BackwardGroup(int Index, int EndIndex, int Num);
char *MDGroup_GetGroupDiscName(void);
char *MDGroup_GetGroupDiscName2(void);

#endif
