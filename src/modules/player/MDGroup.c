/*
 * The group information of a NetMD disc: parses the disc title into the disc name and the groups of tracks,
 * edits the groups and writes the title back.
 */

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "MDGroup.h"

char m_DiscName[MD_DISCNAME_MAX];
char m_DiscName2[MD_DISCNAME_MAX];
GROUPINFO *m_pGroup;
unsigned char m_PartNum;
int m_TrackNum;
int m_Semicoron; /* a ';' has been seen since the last group end */

/* Copies src to dst with the digits, '-', ';' and '/' turned into their Shift-JIS full-width forms. */
static void Half2FullNum(char *dst, char *src)
{
	unsigned short code;

	while (*src != '\0') {
		if (*src >= '0' && *src <= '9') {
			code = *src + 0x821f;
			*dst++ = code >> 8;
			*dst++ = code;
			src++;
		} else if (*src == '-') {
			*dst++ = 0x81;
			*dst++ = 0x7c;
			src++;
		} else if (*src == ';') {
			*dst++ = 0x81;
			*dst++ = 0x47;
			src++;
		} else if (*src == '/') {
			*dst++ = 0x81;
			*dst++ = 0x5e;
			src++;
		} else {
			if (*src & 0x80 && src[1] != '\0') {
				*dst++ = *src++;
				*dst++ = *src++;
			} else {
				*dst++ = *src++;
			}
		}
	}
	*dst = *src;
}

/* Copies src to dst with the Shift-JIS full-width digits, '-', ';' and '/' turned into ASCII. */
static void Full2HalfNum(char *dst, char *src)
{
	unsigned short code;

	while (src[0] != '\0' && src[1] != '\0') {
		code = (src[0] << 8) + src[1];
		if (code >= 0x824f && code <= 0x8258) {
			*dst++ = code - 0x824f + '0';
			src += 2;
		} else if (code == 0x817c) {
			*dst++ = '-';
			src += 2;
		} else if (code == 0x8147) {
			*dst++ = ';';
			src += 2;
		} else if (code == 0x815e) {
			*dst++ = '/';
			src += 2;
		} else {
			*dst++ = *src++;
			*dst++ = *src++;
		}
	}
	dst[0] = src[0];
	dst[1] = src[1];
}

/* Returns 1 if the disc title has no disc name part. */
inline int MDGroup_NoDiscName(void)
{
	int ret = 0;

	if (m_pGroup == NULL || m_pGroup->FirstTrNo != 0)
		ret = 1;
	return ret;
}

/* Returns 1 if p is at the "//" that ends a part. */
inline int MDGroup_IsGroupEnd(char *p)
{
	int ret = 0;

	if (p[0] == '/' && p[1] == '/' && ((p[2] >= '1' && p[2] <= '9') || p[2] == ';' || p[2] == '\0'))
		ret = 1;
	return ret;
}

inline int MDGroup_IsNumber(char *p)
{
	return *p >= '0' && *p <= '9';
}

int MDGroup_Init(char *DiscName, int TrackNum)
{
	GROUPINFO *grpptr;
	int i, j;
	int ret = 1;

	m_pGroup = NULL;
	m_Semicoron = 0;
	strcpy(m_DiscName, DiscName);
	m_PartNum = MDGroup_GetPartCount(m_DiscName);
	m_TrackNum = TrackNum;
	if (m_PartNum != 0) {
		m_pGroup = malloc(sizeof(GROUPINFO));
		if (m_pGroup == NULL)
			return 0;
		m_pGroup->Name = NULL;
		m_pGroup->Name2 = NULL;
		m_pGroup->pNext = NULL;
		grpptr = m_pGroup;
		for (i = 0; i < m_PartNum; i++) {
			if (!MDGroup_AnalyzeGroupInfo(grpptr, i, 1))
				ret = 0;
			if (i == m_PartNum - 1) {
				grpptr->pNext = NULL;
			} else {
				grpptr->pNext = malloc(sizeof(GROUPINFO));
				if (grpptr->pNext == NULL) {
					grpptr = m_pGroup;
					for (j = 0; j < i; j++) {
						free(grpptr->pNext);
						grpptr = grpptr->pNext;
					}
					return 0;
				}
				grpptr = grpptr->pNext;
				grpptr->Name = NULL;
				grpptr->Name2 = NULL;
				grpptr->pNext = NULL;
			}
		}
	}
	return ret;
}

int MDGroup_Free(void)
{
	GROUPINFO *grpptr;

	for (grpptr = m_pGroup; grpptr != NULL; grpptr = grpptr->pNext) {
		if (grpptr->Name != NULL)
			free(grpptr->Name);
		if (grpptr->Name2 != NULL)
			free(grpptr->Name2);
	}
	if (m_pGroup != NULL)
		free(m_pGroup);
	return 1;
}

/* Parses the second form of the disc title and stores its names as the Name2 of the groups. */
int MDGroup_LoadName2(char *DiscName2)
{
	int ret = 1;
	GROUPINFO *top = NULL;
	GROUPINFO *grpptr, *dstptr, *newptr;
	int num, i;
	char *buf;

	Full2HalfNum(m_DiscName2, DiscName2);
	num = MDGroup_GetPartCount(m_DiscName2);
	if (num != 0) {
		top = malloc(sizeof(GROUPINFO));
		grpptr = top;
		top->Name = NULL;
		top->Name2 = NULL;
		top->pNext = NULL;
		for (i = 0; i < num; i++) {
			if (!MDGroup_AnalyzeGroupInfo(grpptr, i, 0)) {
				ret = 0;
				break;
			}
			if (i != num - 1) {
				grpptr->pNext = malloc(sizeof(GROUPINFO));
				grpptr = grpptr->pNext;
				grpptr->Name = NULL;
				grpptr->Name2 = NULL;
			}
			grpptr->pNext = NULL;
		}
	}

	dstptr = m_pGroup;
	grpptr = top;
	if (top != NULL && top->FirstTrNo == 0) {
		if (dstptr == NULL || dstptr->FirstTrNo != 0) {
			newptr = malloc(sizeof(GROUPINFO));
			newptr->pNext = dstptr;
			m_pGroup = newptr;
			newptr->LastTrNo = 0;
			newptr->FirstTrNo = 0;
			newptr->Name = NULL;
			newptr->Name2 = NULL;
			m_PartNum++;
			dstptr = newptr;
		}
	} else if (dstptr != NULL && dstptr->FirstTrNo == 0) {
		dstptr = dstptr->pNext;
	}
	for (; dstptr != NULL; dstptr = dstptr->pNext) {
		if (grpptr != NULL) {
			if (grpptr->Name2 != NULL) {
				buf = malloc(strlen(grpptr->Name2) * 2 + 1);
				Half2FullNum(buf, grpptr->Name2);
				dstptr->Name2 = malloc(strlen(buf) + 1);
				strcpy(dstptr->Name2, buf);
			}
			if (grpptr->pNext == NULL)
				break;
			grpptr = grpptr->pNext;
			if (dstptr->pNext == NULL) {
				printf("UTOC4 Group Information Error(More than UTOC1)\n");
				ret = 0;
			}
		} else {
			ret = 0;
			printf("UTOC4 Group Information Error(Less than UTOC1)\n");
			break;
		}
	}

	for (grpptr = top; grpptr != NULL; grpptr = grpptr->pNext) {
		if (grpptr->Name != NULL)
			free(grpptr->Name);
		if (grpptr->Name2 != NULL)
			free(grpptr->Name2);
	}
	if (top != NULL)
		free(top);
	return ret;
}

int MDGroup_IsGroupPartition(char *p)
{
	if (*p == ';')
		m_Semicoron = 1;
	if (m_Semicoron && MDGroup_IsGroupEnd(p)) {
		m_Semicoron = 0;
		return 1;
	}
	return 0;
}

/* Returns the number of parts of the disc title DiscName: a title without group information is one part. */
unsigned char MDGroup_GetPartCount(char *DiscName)
{
	unsigned char num = 0;
	int exist = *DiscName != '\0';

	while (*DiscName != '\0') {
		if (MDGroup_IsGroupPartition(DiscName))
			num++;
		DiscName++;
	}
	if (num == 0)
		return exist;
	return num;
}

unsigned char MDGroup_GetGroupCount(void)
{
	if (MDGroup_NoDiscName())
		return m_PartNum;
	if (m_PartNum < 2)
		return 0;
	return m_PartNum - 1;
}

int MDGroup_GetTrackCount(int Index)
{
	GROUPINFO *grpptr = m_pGroup;
	int i;

	for (i = MDGroup_NoDiscName(); i < Index && grpptr != NULL; i++)
		grpptr = grpptr->pNext;
	if (grpptr->FirstTrNo == -1)
		return 0;
	return grpptr->LastTrNo - grpptr->FirstTrNo + 1;
}

/* Parses part Index of the disc title (m_DiscName if bName, else m_DiscName2) into grpptr. */
int MDGroup_AnalyzeGroupInfo(GROUPINFO *grpptr, int Index, int bName)
{
	char *p;
	char *start;
	int count = 0;
	int len = 0;
	int bRange = 0;
	int prevLast = 0;
	int ret = 1;
	int found = 0;

	p = bName ? m_DiscName : m_DiscName2;
	if (Index > 0)
		prevLast = MDGroup_GetTrackNo(Index - 1, -2);
	grpptr->FirstTrNo = 0;
	grpptr->LastTrNo = 0;
	while (*p != '\0') {
		if (MDGroup_IsGroupPartition(p))
			count++;
		if (count == Index) {
			if (Index > 0)
				p += 2; /* skip the "//" */
			break;
		}
		p++;
	}

	if (*p == ';') {
		p++;
		grpptr->FirstTrNo = grpptr->LastTrNo = -1;
	} else {
		if ((MDGroup_IsNumber(p) && p[1] == ';') || (MDGroup_IsNumber(p) && p[1] == '-')
		    || (MDGroup_IsNumber(p) && MDGroup_IsNumber(p + 1) && p[2] == ';')
		    || (MDGroup_IsNumber(p) && MDGroup_IsNumber(p + 1) && p[2] == '-')
		    || (MDGroup_IsNumber(p) && MDGroup_IsNumber(p + 1) && MDGroup_IsNumber(p + 2) && p[3] == ';')
		    || (MDGroup_IsNumber(p) && MDGroup_IsNumber(p + 1) && MDGroup_IsNumber(p + 2) && p[3] == '-'))
			bRange = 1;
		while (bRange && MDGroup_IsNumber(p)) {
			grpptr->FirstTrNo = grpptr->FirstTrNo * 10 + *p - '0';
			p++;
		}
		if (bRange && *p == ';')
			grpptr->LastTrNo = grpptr->FirstTrNo;
		if (bRange && *p == '-')
			p++;
		while (bRange && MDGroup_IsNumber(p)) {
			grpptr->LastTrNo = grpptr->LastTrNo * 10 + *p - '0';
			p++;
		}
		if (bRange && *p == ';')
			p++;
	}

	start = p;
	while (*p != '\0') {
		if (MDGroup_IsGroupEnd(p)) {
			found = 1;
			break;
		}
		p++;
		len++;
	}

	if (found) {
		if (grpptr->FirstTrNo != -1) {
			if (grpptr->FirstTrNo < prevLast) {
				printf("Group Information Error(FirstTrackNo[prev])\n");
				grpptr->FirstTrNo = prevLast + 1;
				ret = 0;
			}
			if (grpptr->FirstTrNo > 0 && grpptr->FirstTrNo > m_TrackNum) {
				printf("Group Information Error(FirstTrackNo[over])\n");
				grpptr->FirstTrNo = -1;
				ret = 0;
			}
		}
		if (grpptr->LastTrNo != -1) {
			if (grpptr->LastTrNo < grpptr->FirstTrNo) {
				printf("Group Information Error(LastTrackNo[less])\n");
				grpptr->LastTrNo = grpptr->FirstTrNo;
				ret = 0;
			}
			if (grpptr->FirstTrNo == 0 && grpptr->LastTrNo != 0) {
				printf("Group Information Error(DiscName)\n");
				grpptr->LastTrNo = 0;
				ret = 0;
			}
			if (grpptr->LastTrNo > 0 && grpptr->LastTrNo > m_TrackNum) {
				printf("Group Information Error(LastTrackNo[over])\n");
				if (grpptr->FirstTrNo == -1)
					grpptr->LastTrNo = -1;
				else
					grpptr->LastTrNo = m_TrackNum;
				ret = 0;
			}
		}
	}

	if (bName) {
		if (found) {
			if (len > 0) {
				grpptr->Name = malloc(len + 1);
				memcpy(grpptr->Name, start, len);
				grpptr->Name[len] = '\0';
			}
		} else if (Index == 0) {
			grpptr->Name = malloc(strlen(m_DiscName) + 1);
			strcpy(grpptr->Name, m_DiscName);
			grpptr->LastTrNo = 0;
			grpptr->FirstTrNo = 0;
		} else {
			grpptr->LastTrNo = -1;
			grpptr->FirstTrNo = -1;
		}
	} else {
		if (found) {
			if (len > 0) {
				grpptr->Name2 = malloc(len + 1);
				memcpy(grpptr->Name2, start, len);
				grpptr->Name2[len] = '\0';
			}
		} else if (Index == 0) {
			grpptr->Name2 = malloc(strlen(m_DiscName2) + 1);
			strcpy(grpptr->Name2, m_DiscName2);
			grpptr->LastTrNo = 0;
			grpptr->FirstTrNo = 0;
		} else {
			grpptr->LastTrNo = -1;
			grpptr->FirstTrNo = -1;
		}
	}
	return ret;
}

/* Returns the number of the track Track of group Index (-1: its first track, -2: its last track). */
int MDGroup_GetTrackNo(int Index, int Track)
{
	GROUPINFO *grpptr = m_pGroup;
	int i;

	if (Index == 0 || MDGroup_GetGroupCount() == 0)
		return 0;
	for (i = MDGroup_NoDiscName(); i < Index && grpptr != NULL; i++)
		grpptr = grpptr->pNext;
	if (Track == -1)
		return grpptr->FirstTrNo;
	if (Track == -2)
		return grpptr->LastTrNo;
	return grpptr->FirstTrNo + Track - 1;
}

/* Moves group Index to start at track Track. */
int MDGroup_PutTrackNo(int Index, int Track)
{
	GROUPINFO *grpptr = m_pGroup;
	int i, n;

	assert(Index > 0);
	if (MDGroup_GetGroupCount() == 0)
		return 0;
	for (i = MDGroup_NoDiscName(); i < Index && grpptr != NULL; i++)
		grpptr = grpptr->pNext;
	n = grpptr->LastTrNo - grpptr->FirstTrNo;
	assert(Track > 0);
	grpptr->FirstTrNo = Track;
	grpptr->LastTrNo = Track + n;
	MDGroup_SortGroup(Index);
	return 1;
}

/* Returns the group that holds track Track, 0 if none. */
int MDGroup_GetGroupNo(int Track)
{
	GROUPINFO *grpptr = m_pGroup;
	unsigned char i = 0;

	if (MDGroup_GetGroupCount() == 0)
		return 0;
	if (MDGroup_NoDiscName())
		i++;
	for (; grpptr != NULL; grpptr = grpptr->pNext, i++) {
		if (Track >= grpptr->FirstTrNo && Track <= grpptr->LastTrNo)
			return i;
	}
	return 0;
}

/* Returns the first group that starts after track Track, 100 if none. */
int MDGroup_GetPostGroupNo(int Track)
{
	GROUPINFO *grpptr = m_pGroup;
	GROUPINFO *prvptr;
	unsigned char i = 0;

	if (MDGroup_GetGroupCount() == 0)
		return 0;
	if (MDGroup_NoDiscName())
		i++;
	for (prvptr = grpptr; grpptr != NULL; i++) {
		if (prvptr == grpptr) {
			if (Track < grpptr->FirstTrNo)
				return i;
			grpptr = grpptr->pNext;
		} else {
			if (Track < grpptr->FirstTrNo)
				return i;
			grpptr = grpptr->pNext;
			prvptr = prvptr->pNext;
		}
	}
	return 100;
}

/* Moves group Index to its place in the order of the first tracks; groups without tracks go last. */
int MDGroup_SortGroup(int Index)
{
	GROUPINFO *grpptr = m_pGroup;
	GROUPINFO *prvptr, *target;
	int i;

	if (MDGroup_GetGroupCount() < 2)
		return 1;
	i = 0;
	if (MDGroup_NoDiscName())
		i++;
	if (Index == 1) {
		if (MDGroup_NoDiscName()) {
			target = grpptr;
			m_pGroup = target->pNext;
		} else {
			target = m_pGroup->pNext;
			m_pGroup->pNext = target->pNext;
		}
	} else {
		for (; i < Index - 1 && grpptr != NULL; i++)
			grpptr = grpptr->pNext;
		target = grpptr->pNext;
		grpptr->pNext = target->pNext;
	}

	prvptr = grpptr = m_pGroup;
	if (target->FirstTrNo == -1) {
		while (grpptr->pNext != NULL)
			grpptr = grpptr->pNext;
		grpptr->pNext = target;
	} else {
		for (; grpptr != NULL;) {
			if (target->FirstTrNo < grpptr->FirstTrNo || grpptr->FirstTrNo == -1) {
				target->pNext = grpptr;
				if (prvptr == grpptr)
					m_pGroup = target;
				else
					prvptr->pNext = target;
				return 1;
			}
			if (prvptr == grpptr) {
				grpptr = grpptr->pNext;
			} else {
				grpptr = grpptr->pNext;
				prvptr = prvptr->pNext;
			}
		}
		prvptr->pNext = target;
	}
	target->pNext = NULL;
	return 1;
}

/* Adds track Track to group Index: Mode -1 extends the group by one track before it, -2 by one after it. */
int MDGroup_AddTrack(int Index, int Track, char Mode)
{
	GROUPINFO *grpptr = m_pGroup;
	int i;

	if (Index == 0)
		return 1;
	assert(Index > 0);
	for (i = MDGroup_NoDiscName(); i < Index && grpptr != NULL; i++)
		grpptr = grpptr->pNext;
	if (grpptr->FirstTrNo == -1 || grpptr->LastTrNo == -1) {
		grpptr->FirstTrNo = Track;
		grpptr->LastTrNo = Track;
		MDGroup_SortGroup(Index);
		return 1;
	}
	if (Mode == -1) {
		if (grpptr->FirstTrNo > 1)
			grpptr->FirstTrNo--;
	} else if (Mode == -2) {
		grpptr->LastTrNo++;
	}
	return 1;
}

/* Removes a track from group Index: Mode -1 its first track, otherwise its last. */
int MDGroup_RemoveTrack(int Index, char Mode)
{
	GROUPINFO *grpptr = m_pGroup;
	int i;

	if (Index == 0)
		return 1;
	assert(Index > 0);
	i = MDGroup_NoDiscName();
	if (MDGroup_GetGroupCount() < Index)
		return 0;
	for (; i < Index && grpptr != NULL; i++)
		grpptr = grpptr->pNext;
	if (grpptr->FirstTrNo == grpptr->LastTrNo) {
		grpptr->FirstTrNo = grpptr->LastTrNo = -1;
		MDGroup_SortGroup(Index);
		return 1;
	}
	if (grpptr->FirstTrNo < grpptr->LastTrNo) {
		if (Mode == -1)
			grpptr->FirstTrNo++;
		else
			grpptr->LastTrNo--;
	}
	return 1;
}

void MDGroup_GetDiscName(char *DiscName, int bName)
{
	if (MDGroup_NoDiscName())
		strcpy(DiscName, "");
	else
		MDGroup_GetGroupName(DiscName, 0, bName);
}

void MDGroup_GetGroupName(char *GroupName, int Index, int bName)
{
	GROUPINFO *grpptr = m_pGroup;
	int i, len;

	if (Index > 0 && MDGroup_GetGroupCount() == 0) {
		strcpy(GroupName, "");
		return;
	}
	for (i = MDGroup_NoDiscName(); i < Index && grpptr != NULL; i++)
		grpptr = grpptr->pNext;
	if (bName) {
		if (grpptr->Name != NULL) {
			len = strlen(grpptr->Name);
			strncpy(GroupName, grpptr->Name, len);
			GroupName[len] = '\0';
		} else
			strcpy(GroupName, "");
	} else {
		if (grpptr->Name2 != NULL) {
			len = strlen(grpptr->Name2);
			strncpy(GroupName, grpptr->Name2, len);
			GroupName[len] = '\0';
		} else
			strcpy(GroupName, "");
	}
}

int MDGroup_PutDiscName(char *DiscName, int bName)
{
	GROUPINFO *grpptr;
	int len;

	len = strlen(DiscName);
	if (len >= MD_DISCNAME_MAX)
		return 0;
	if (MDGroup_NoDiscName()) {
		if (len > 0) {
			grpptr = malloc(sizeof(GROUPINFO));
			grpptr->LastTrNo = 0;
			grpptr->FirstTrNo = 0;
			grpptr->Name = NULL;
			grpptr->Name2 = NULL;
			grpptr->pNext = NULL;
			if (bName) {
				grpptr->Name = malloc(len + 1);
				if (grpptr->Name == NULL)
					return 0;
				strncpy(grpptr->Name, DiscName, len);
				grpptr->Name[len] = '\0';
			} else {
				grpptr->Name2 = malloc(len + 1);
				if (grpptr->Name2 == NULL)
					return 0;
				strncpy(grpptr->Name2, DiscName, len);
				grpptr->Name2[len] = '\0';
			}
			if (m_pGroup != NULL)
				grpptr->pNext = m_pGroup;
			m_pGroup = grpptr;
			m_PartNum++;
		}
	} else {
		MDGroup_PutGroupName(DiscName, 0, bName);
	}
	return 1;
}

void MDGroup_PutGroupName(char *GroupName, int Index, int bName)
{
	GROUPINFO *grpptr = m_pGroup;
	int i, len;

	if (Index > 0 && MDGroup_GetGroupCount() == 0)
		return;
	for (i = MDGroup_NoDiscName(); i < Index && grpptr != NULL; i++)
		grpptr = grpptr->pNext;
	if (bName) {
		if (grpptr->Name != NULL) {
			free(grpptr->Name);
			grpptr->Name = NULL;
		}
		len = strlen(GroupName);
		if (len > 0) {
			grpptr->Name = malloc(len + 1);
			strncpy(grpptr->Name, GroupName, len);
			grpptr->Name[len] = '\0';
		}
	} else {
		if (grpptr->Name2 != NULL) {
			free(grpptr->Name2);
			grpptr->Name2 = NULL;
		}
		len = strlen(GroupName);
		if (len > 0) {
			grpptr->Name2 = malloc(len + 1);
			strncpy(grpptr->Name2, GroupName, len);
			grpptr->Name2[len] = '\0';
		}
	}
}

/* Appends an empty group. */
int MDGroup_CreateGroup(void)
{
	GROUPINFO *grpptr = m_pGroup;

	if (MDGroup_GetGroupCount() >= 99)
		return 0;
	if (m_pGroup == NULL) {
		m_pGroup = malloc(sizeof(GROUPINFO));
		grpptr = m_pGroup;
	} else {
		while (grpptr->pNext != NULL)
			grpptr = grpptr->pNext;
		grpptr->pNext = malloc(sizeof(GROUPINFO));
		grpptr = grpptr->pNext;
	}
	grpptr->FirstTrNo = -1;
	grpptr->LastTrNo = -1;
	grpptr->Name = NULL;
	grpptr->Name2 = NULL;
	grpptr->pNext = NULL;
	m_PartNum++;
	return 1;
}

int MDGroup_DeleteGroup(int Index)
{
	GROUPINFO *grpptr = m_pGroup;
	GROUPINFO *target;
	int i;

	assert(Index > 0);
	if (MDGroup_GetGroupCount() == 0)
		return 0;
	i = 0;
	if (MDGroup_NoDiscName())
		i++;
	if (Index == 1) {
		if (MDGroup_NoDiscName()) {
			target = grpptr;
			m_pGroup = target->pNext;
		} else {
			target = m_pGroup->pNext;
			m_pGroup->pNext = target->pNext;
		}
	} else {
		for (; i < Index - 1 && grpptr != NULL; i++)
			grpptr = grpptr->pNext;
		target = grpptr->pNext;
		grpptr->pNext = target->pNext;
	}
	if (target->Name != NULL)
		free(target->Name);
	if (target->Name2 != NULL)
		free(target->Name2);
	if (target != NULL)
		free(target);
	if (m_PartNum != 0)
		m_PartNum--;
	return 1;
}

/* Moves the tracks of groups Index to EndIndex - 1 Num tracks towards the start of the disc. */
int MDGroup_ForwardGroup(int Index, int EndIndex, int Num)
{
	GROUPINFO *grpptr = m_pGroup;
	int i;

	if (MDGroup_GetGroupCount() == 0)
		return 1;
	for (i = MDGroup_NoDiscName(); i < Index && grpptr != NULL; i++)
		grpptr = grpptr->pNext;
	for (; i < EndIndex && grpptr != NULL; i++) {
		if (grpptr->FirstTrNo == -1)
			return 1;
		grpptr->FirstTrNo -= Num;
		grpptr->LastTrNo -= Num;
		assert(grpptr->FirstTrNo > 0);
		assert(grpptr->LastTrNo > 0);
		grpptr = grpptr->pNext;
	}
	return 1;
}

/* Moves the tracks of groups Index to EndIndex - 1 Num tracks towards the end of the disc. */
int MDGroup_BackwardGroup(int Index, int EndIndex, int Num)
{
	GROUPINFO *grpptr = m_pGroup;
	int i;

	if (MDGroup_GetGroupCount() == 0)
		return 1;
	for (i = MDGroup_NoDiscName(); i < Index && grpptr != NULL; i++)
		grpptr = grpptr->pNext;
	for (; i < EndIndex && grpptr != NULL; i++) {
		if (grpptr->FirstTrNo == -1)
			return 1;
		grpptr->FirstTrNo += Num;
		grpptr->LastTrNo += Num;
		assert(grpptr->FirstTrNo < m_TrackNum + 1);
		assert(grpptr->LastTrNo < m_TrackNum + 1);
		grpptr = grpptr->pNext;
	}
	return 1;
}

/* Builds the disc title from the groups into m_DiscName and returns it. */
char *MDGroup_GetGroupDiscName(void)
{
	GROUPINFO *grpptr = m_pGroup;
	char buf[MD_DISCNAME_MAX];
	int len = 0;
	int n;

	if (MDGroup_GetGroupCount() == 0) {
		if (m_pGroup != NULL && m_pGroup->Name != NULL) {
			n = strlen(m_pGroup->Name);
			if (n >= MD_DISCNAME_MAX)
				n = MD_DISCNAME_MAX;
			strncpy(m_DiscName, m_pGroup->Name, n + 1);
			return m_DiscName;
		}
		return "";
	}
	do {
		if (grpptr->FirstTrNo == -1) {
			if (grpptr->Name != NULL)
				sprintf(buf, ";%s//", grpptr->Name);
			else
				sprintf(buf, ";//");
		} else if (grpptr->FirstTrNo == grpptr->LastTrNo) {
			if (grpptr->Name != NULL)
				sprintf(buf, "%d;%s//", grpptr->LastTrNo, grpptr->Name);
			else if (grpptr->LastTrNo > 0)
				sprintf(buf, "%d;//", grpptr->LastTrNo);
			else
				buf[0] = '\0';
		} else {
			if (grpptr->Name != NULL)
				sprintf(buf, "%d-%d;%s//", grpptr->FirstTrNo, grpptr->LastTrNo, grpptr->Name);
			else
				sprintf(buf, "%d-%d;//", grpptr->FirstTrNo, grpptr->LastTrNo);
		}
		strncpy(&m_DiscName[len], buf, strlen(buf));
		len += strlen(buf);
		if (len >= MD_DISCNAME_MAX)
			break;
		n = strlen(buf);
		if (grpptr->pNext == NULL)
			break;
		grpptr = grpptr->pNext;
	} while (grpptr != NULL);
	*(m_DiscName + len) = '\0';
	return m_DiscName;
}

/* Builds the second form of the disc title from the Name2 of the groups into m_DiscName2 and returns it. */
char *MDGroup_GetGroupDiscName2(void)
{
	GROUPINFO *grpptr = m_pGroup;
	char work[MD_DISCNAME_MAX];
	char full[MD_DISCNAME_MAX * 2];
	char buf[MD_DISCNAME_MAX];
	int len = 0;
	int n;

	if (MDGroup_GetGroupCount() == 0) {
		if (m_pGroup != NULL && m_pGroup->Name2 != NULL) {
			Half2FullNum(full, m_pGroup->Name2);
			n = strlen(full);
			if (n < MD_DISCNAME_MAX)
				strcpy(m_DiscName2, full);
			return m_DiscName2;
		}
		return "";
	}
	do {
		if (grpptr->FirstTrNo == -1) {
			if (grpptr->Name2 != NULL)
				sprintf(buf, ";%s//", grpptr->Name2);
			else
				sprintf(buf, ";//");
		} else if (grpptr->FirstTrNo == grpptr->LastTrNo) {
			if (grpptr->Name2 != NULL)
				sprintf(buf, "%d;%s//", grpptr->LastTrNo, grpptr->Name2);
			else if (grpptr->LastTrNo > 0)
				sprintf(buf, "%d;//", grpptr->LastTrNo);
			else
				buf[0] = '\0';
		} else {
			if (grpptr->Name2 != NULL)
				sprintf(buf, "%d-%d;%s//", grpptr->FirstTrNo, grpptr->LastTrNo, grpptr->Name2);
			else
				sprintf(buf, "%d-%d;//", grpptr->FirstTrNo, grpptr->LastTrNo);
		}
		strncpy(&work[len], buf, strlen(buf));
		len += strlen(buf);
		n = strlen(buf);
		if (grpptr->pNext == NULL)
			break;
		grpptr = grpptr->pNext;
	} while (grpptr != NULL);
	work[len] = '\0';
	Half2FullNum(full, work);
	if (strlen(full) < MD_DISCNAME_MAX)
		strcpy(m_DiscName2, full);
	return m_DiscName2;
}
