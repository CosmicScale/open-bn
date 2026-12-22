/*
 * The AV/C commands of the Net MD recorders: the descriptors and info blocks of the disc subunit (titles, track
 * attributes, capacity, status), the transport and edit commands, and the secure session of a check-out, which
 * NetMDSendRecv dispatches. The titles are Shift-JIS on both sides, but the recorder keeps its own codes for the
 * special characters and the half-width ones.
 */
#include <stdlib.h>
#include <string.h>

#include "AVCtypes.h"
#include "NetMDAPI.h"

/* The subunit of the commands: the disc subunit (type 3, ID 0). */
#define AVC_SUBUNIT_DISC 0x18

/* The opcodes of the disc subunit. */
#define AVC_READ_INFO_BLOCK 0x06
#define AVC_WRITE_INFO_BLOCK 0x07
#define AVC_OPEN_DESCRIPTOR 0x08

/* The opcodes of the transport and edit commands of the disc subunit, and of the unit. */
#define AVC_ERASE 0x40
#define AVC_COMBINE 0x41
#define AVC_DIVIDE 0x42
#define AVC_MOVE 0x43
#define AVC_SEARCH 0x50
#define AVC_LOAD_MEDIUM 0xC1
#define AVC_RECORD 0xC2
#define AVC_PLAY 0xC3
#define AVC_STOP 0xC5
#define AVC_REHEARSAL 0xC7
#define AVC_CONFIGURE 0xD1
#define AVC_ASSOCIATE 0xD3
#define AVC_RESERVE 0x01 /* of the unit */
#define AVC_CONNECT 0x24 /* of the unit */
#define AVC_POWER 0xB2   /* of the unit */

/* The unit itself, as the subunit of a command. */
#define AVC_SUBUNIT_UNIT 0xFF

/* The power states of POWER. */
#define AVC_POWER_ON 0x70
#define AVC_POWER_OFF 0x60
#define AVC_POWER_STATUS 0x7F

/* The operation of LOAD MEDIUM that ejects the disc. */
#define AVC_EJECT 0x60

/* The subfunctions of OPEN DESCRIPTOR. */
#define AVC_DESC_CLOSE 0x00
#define AVC_DESC_READ_OPEN 0x01
#define AVC_DESC_WRITE_OPEN 0x03

/*
 * The descriptor specifiers: the first byte of the descriptor a command names, and of each element of the path to
 * an info block, which the number of its elements precedes. The IDs, positions and types that follow them are
 * big-endian 16-bit values.
 */
#define AVC_DS_LIST_BY_ID 0x10 /* a list (the NETMD_DESC_ descriptors), by its ID */
#define AVC_DS_ENTRY_BY_POSITION 0x20 /* an entry of a list (a track), by the ID of the list and its position */
#define AVC_DS_INFO_BLOCK_BY_TYPE 0x30 /* an info block, by its type and its instance */
#define AVC_DS_DISC_SUBUNIT_STATUS 0x80 /* the status descriptor of the disc subunit */

/* The types of the info blocks that are read. */
#define AVC_INFO_SIZE_INDICATOR 0x0001 /* the length of a track */
#define AVC_INFO_POSITION_INDICATOR 0x0002
#define AVC_INFO_CHARACTER_CODE 0x0008
#define AVC_INFO_RAW_TEXT 0x000A /* a title */
#define AVC_INFO_TOTAL_NUMBER_OF_ITEMS 0x0010
#define AVC_INFO_CAPACITY 0x8003 /* the capacity specific to a type of AV object */
#define AVC_INFO_AUDIO_RECORDING_PARAMETER 0x8007
#define AVC_INFO_MEDIA_AND_EDIT_STATUS 0x8804
#define AVC_INFO_OPERATING_MODE 0x8806
#define AVC_INFO_PLUG_CONFIGURATION 0x8807

/*
 * An info block starts with its length, its type and the length of its primary fields, at
 * AVC_INFO_PRIMARY_FIELDS_LENGTH; the data of a response is indexed from the start of the block.
 */
#define AVC_INFO_BLOCK_HEADER_SIZE 6
#define AVC_INFO_PRIMARY_FIELDS_LENGTH 4

/* The read_result_status of a command that reads; the response fills it in. */
#define AVC_READ_RESULT_NONE 0xFF

/*
 * The subfunction of WRITE INFO BLOCK that replaces part of the data, and the response of the recorder when it took
 * only part of what was sent.
 */
#define AVC_PARTIAL_REPLACE 0x50
#define AVC_PARTIAL_REPLACE_INCOMPLETE 0x51

/* A range of special characters: its codes on the PC and on the recorder. */
typedef struct {
	WORD pcFirst;
	WORD pcLast;
	WORD mdFirst;
	WORD mdLast;
} GAIJI_RANGE;

/* The kinds of special characters, the index of tableGaiji. */
#define GAIJI_NEC_NUMBER 0 /* circled numbers */
#define GAIJI_NEC_ROMAN 1
#define GAIJI_NEC_OTHER 2
#define GAIJI_ASCII 3
#define GAIJI_KANA 4 /* half-width katakana */
#define GAIJI_KINDS 5

static GAIJI_RANGE tableGaiji[GAIJI_KINDS] = {
	{ 0x8754, 0x875D, 0xF6BF, 0xF6C8 },
	{ 0x8740, 0x8753, 0xF6C9, 0xF6DC },
	{ 0x8785, 0x8789, 0xF6E5, 0xF6E9 },
	{ 0x0020, 0x007E, 0xF840, 0xF89F },
	{ 0x00A6, 0x00DF, 0xF997, 0xF9EA },
};

/* The ASCII characters of the recorder codes 0xF840-0xF89F. */
static BYTE Msjis2AsciiTable[] = {
	" !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^ _`abcdefghijklmnopqrs"
	"tuvwxyz{|}~"
};

/* The half-width katakana of the recorder codes 0xF997-0xF9EA; the voiced ones add a mark of their own. */
static BYTE Msjis2AsciiKanaTable[] = {
	"\xA7\xB1\xA8\xB2\xA9\xB3\xAA\xB4\xAB\xB5\xB6\xB6\xB7\xB7\xB8\xB8\xB9\xB9\xBA\xBA"
	"\xBB\xBB\xBC\xBC\xBD\xBD\xBE\xBE\xBF\xBF\xC0\xC0\xC1\xC1\xAF\xC2\xC2\xC3\xC3\xC4"
	"\xC4\xC5\xC6\xC7\xC8\xC9\xCA\xCA\xCA\xCB\xCB\xCB\xCC\xCC\xCC\xCD\xCD\xCD\xCE\xCE"
	"\xCE\xCF\xD0\xD1\xD2\xD3\xAC\xD4\xAD\xD5\xAE\xD6\xD7\xD8\xD9\xDA\xDB\xDC\xDC\x20"
	"\x20\xA6\xDD\xB3"
};

/* The recorder codes of the half-width katakana 0xA6-0xDF. */
static WORD AsciiKana2MsjisTable[] = { 0xF9E8, 0xF997, 0xF999, 0xF99B, 0xF99D, 0xF99F, 0xF9D9, 0xF9DB, 0xF9DD, 0xF9B9,
	0xF840, 0xF998, 0xF99A, 0xF99C, 0xF99E, 0xF9A0, 0xF9A1, 0xF9A3, 0xF9A5, 0xF9A7, 0xF9A9, 0xF9AB, 0xF9AD, 0xF9AF,
	0xF9B1, 0xF9B3, 0xF9B5, 0xF9B7, 0xF9BA, 0xF9BC, 0xF9BE, 0xF9C0, 0xF9C1, 0xF9C2, 0xF9C3, 0xF9C4, 0xF9C5, 0xF9C8,
	0xF9CB, 0xF9CE, 0xF9D1, 0xF9D4, 0xF9D5, 0xF9D6, 0xF9D7, 0xF9D8, 0xF9DA, 0xF9DC, 0xF9DE, 0xF9DF, 0xF9E0, 0xF9E1,
	0xF9E2, 0xF9E3, 0xF9E5, 0xF9E9 };

/* The full-width Shift-JIS characters of the ASCII symbols 0x20-0x2F, 0x3A-0x40, 0x5B-0x60 and 0x7B-0x7E. */
const int Half2Full0[] = { 0x8140, 0x8149, 0x8168, 0x8194, 0x8190, 0x8193, 0x8195, 0x8166, 0x8169, 0x816A, 0x8196,
	0x817B, 0x8143, 0x817C, 0x8144, 0x815E };
const int Half2Full1[] = { 0x8146, 0x8147, 0x8171, 0x8181, 0x8172, 0x8148, 0x8197 };
const int Half2Full2[] = { 0x816D, 0x818F, 0x816E, 0x814F, 0x8151, 0x8165 };
const int Half2Full3[] = { 0x816F, 0x8162, 0x8170, 0x8150 };

/* The full-width Shift-JIS characters of the half-width punctuation 0xA1-0xA5. */
const int Half2Full4[] = { 0x8142, 0x8175, 0x8176, 0x8141 };

/* The full-width katakana of the half-width 0xB6-0xCE followed by the voiced mark (0x8140 where there is none). */
const int Half2FullDaku[] = { 0x834B, 0x834D, 0x834F, 0x8351, 0x8353, 0x8355, 0x8357, 0x8359, 0x835B, 0x835D, 0x835F,
	0x8361, 0x8364, 0x8366, 0x8368, 0x8140, 0x8140, 0x8140, 0x8140, 0x8140, 0x836F, 0x8372, 0x8375, 0x8378,
	0x837B };

/* The full-width katakana of the half-width 0xCA-0xCE followed by the semi-voiced mark. */
const int Half2FullHanDaku[] = { 0x8370, 0x8373, 0x8376, 0x8379, 0x837C };

/* The full-width katakana of the half-width 0xA6-0xDF. */
const int Half2FullKana[] = { 0x8392, 0x8340, 0x8342, 0x8344, 0x8346, 0x8348, 0x8383, 0x8385, 0x8387, 0x8362, 0x815B,
	0x8341, 0x8343, 0x8345, 0x8347, 0x8349, 0x834A, 0x834C, 0x834E, 0x8350, 0x8352, 0x8354, 0x8356, 0x8358, 0x835A,
	0x835C, 0x835E, 0x8360, 0x8363, 0x8365, 0x8367, 0x8369, 0x836A, 0x836B, 0x836C, 0x836D, 0x836E, 0x8371, 0x8374,
	0x8377, 0x837A, 0x837D, 0x837E, 0x8380, 0x8381, 0x8382, 0x8384, 0x8386, 0x8388, 0x8389, 0x838A, 0x838B, 0x838C,
	0x838D, 0x838F, 0x8393, 0x814A, 0x814B };

/* The half-width katakana marks: voiced and semi-voiced. */
#define KANA_DAKUTEN 0xDE
#define KANA_HANDAKUTEN 0xDF

/* Converts the recorder code of a special character of the given kind; returns the bytes written to out. */
int Msjis2pc(int kind, WORD code, char *out)
{
	switch (kind) {
	case GAIJI_NEC_NUMBER:
	case GAIJI_NEC_ROMAN:
	case GAIJI_NEC_OTHER:
		out[0] = (tableGaiji[kind].pcFirst + (code - tableGaiji[kind].mdFirst)) >> 8;
		out[1] = tableGaiji[kind].pcFirst + (code - tableGaiji[kind].mdFirst);
		return 2;
	case GAIJI_ASCII:
		out[0] = Msjis2AsciiTable[code - tableGaiji[kind].mdFirst];
		return 1;
	case GAIJI_KANA:
		switch (code) {
		case 0xF9A2:
		case 0xF9A4:
		case 0xF9A6:
		case 0xF9A8:
		case 0xF9AA:
		case 0xF9AC:
		case 0xF9AE:
		case 0xF9B0:
		case 0xF9B2:
		case 0xF9B4:
		case 0xF9B6:
		case 0xF9B8:
		case 0xF9BB:
		case 0xF9BD:
		case 0xF9BF:
		case 0xF9C6:
		case 0xF9C9:
		case 0xF9CC:
		case 0xF9CF:
		case 0xF9D2:
		case 0xF9EA:
			out[0] = Msjis2AsciiKanaTable[code - tableGaiji[kind].mdFirst];
			out[1] = KANA_DAKUTEN;
			return 2;
		case 0xF9C7:
		case 0xF9CA:
		case 0xF9CD:
		case 0xF9D0:
		case 0xF9D3:
			out[0] = Msjis2AsciiKanaTable[code - tableGaiji[kind].mdFirst];
			out[1] = KANA_HANDAKUTEN;
			return 2;
		case 0xF9E4:
		case 0xF9E6:
		case 0xF9E7:
			out[0] = code >> 8;
			out[1] = code;
			return 2;
		default:
			out[0] = Msjis2AsciiKanaTable[code - tableGaiji[kind].mdFirst];
			return 1;
		}
	default:
		out[0] = code >> 8;
		out[1] = code;
		return 2;
	}
}

/* Whether code is a Shift-JIS character the recorder can show. */
BOOL isMusicSjis(WORD code)
{
	int low = code & 0xFF;
	int high;

	if (low < 0x40 || low == 0x7F || low > 0xFC) {
		return FALSE;
	}
	high = code >> 8;
	if (!((high >= 0x81 && high <= 0x9F) || (high >= 0xE0 && high <= 0xEF) || (high >= 0xF6 && high <= 0xF9))) {
		return FALSE;
	}
	if ((code >= 0x8140 && code <= 0x81AC) || (code >= 0x824F && code <= 0x8258)
	    || (code >= 0x8260 && code <= 0x8279) || (code >= 0x8281 && code <= 0x829A)
	    || (code >= 0x829F && code <= 0x82F1) || (code >= 0x8340 && code <= 0x8396)
	    || (code >= 0x889F && code <= 0x9872) || (code >= 0x989F && code <= 0xEAA4)
	    || (code >= 0x81B8 && code <= 0x81BF) || (code >= 0x81C8 && code <= 0x81CE)
	    || (code >= 0x81DA && code <= 0x81E8) || (code >= 0x81F0 && code <= 0x81F7) || code == 0x81FC
	    || (code >= 0x839F && code <= 0x83B6) || (code >= 0x83BF && code <= 0x83D6)
	    || (code >= 0x8440 && code <= 0x8460) || (code >= 0x8470 && code <= 0x8491)
	    || (code >= 0x849F && code <= 0x84BE) || (code >= 0xF640 && code <= 0xF6B9)
	    || (code >= 0xF6BF && code <= 0xF6FB) || (code >= 0xF740 && code <= 0xF765)
	    || (code >= 0xF79F && code <= 0xF7EB) || (code >= 0xF840 && code <= 0xF9EC)) {
		return TRUE;
	}
	return FALSE;
}

/*
 * Copies a title of the recorder to the PC, converting its special characters; size is the room in dst. Returns
 * whether the title starts with the "LP:" mark of a long-play track, which is dropped.
 */
BOOL strncpy_md2pc(char *dst, char *src, DWORD size)
{
	DWORD count = 0;
	BOOL lp = FALSE;
	WORD code;
	int kind;

	if (strncmp(src, "LP:", 3) == 0) {
		src += 3;
		count = 3;
		lp = TRUE;
	}
	for (; count < size && count < 1784; count++) {
		code = *src & 0xFF;
		if ((code >= 0x20 && code <= 0x7E) || (code >= 0xA6 && code <= 0xDF)) {
			*dst++ = *src++;
		} else {
			code = (*src << 8) | (BYTE)src[1];
			for (kind = 0; kind < GAIJI_KINDS; kind++) {
				if (code >= tableGaiji[kind].mdFirst && code <= tableGaiji[kind].mdLast) {
					break;
				}
			}
			if (kind < GAIJI_KINDS) {
				dst += Msjis2pc(kind, code, dst);
				src += 2;
				count++;
			} else {
				*dst++ = *src++;
				count++;
				*dst++ = *src++;
			}
		}
	}
	*dst = '\0';
	return lp;
}

/*
 * Copies a title of the PC to the recorder; size is the room in dst. A half-width title keeps the characters the
 * recorder can show, with the "LP:" mark of a long-play track in front; a full-width one has every character made
 * full-width, and the NEC special characters moved to the codes of the recorder.
 */
void strncpy_pc2md(char *dst, char *src, short descriptor, int format, BYTE charset, int size)
{
	int count = 0;

	if (descriptor == NETMD_DESC_TITLE_HALF) {
		if (format == NETMD_RECORD_ATRAC3_132 || format == NETMD_RECORD_ATRAC3_105
		    || format == NETMD_RECORD_ATRAC3_66) {
			*dst++ = 'L';
			*dst++ = 'P';
			*dst++ = ':';
			count = 3;
		}
		/* NOTE: bug: count is not advanced here, so size does not limit a half-width title. */
		while (*src != '\0' && count < size - 1) {
			if ((BYTE)*src < 0x20 || (*src >= '[' && *src <= ']')
			    || ((BYTE)*src >= 0x7B && (BYTE)*src < 0xA6) || (BYTE)*src >= 0xE0) {
				*dst = ' ';
			} else if ((BYTE)*src == 0xB0) {
				*dst = '-';
			} else if ((BYTE)*src == '^' && charset == 1) {
				*dst = ' ';
			} else {
				*dst = *src;
			}
			dst++;
			src++;
		}
	} else {
		while (*src != '\0' && count < size - 1) {
			if (*src >= 0x20 && *src <= 0x2F) {
				*dst++ = Half2Full0[*src - 0x20] >> 8;
				*dst++ = Half2Full0[*src - 0x20];
				src++;
			} else if (*src >= '0' && *src <= '9') {
				WORD code = *src - '0' + 0x824F;
				*dst++ = code >> 8;
				*dst++ = code;
				src++;
			} else if (*src >= 0x3A && *src <= 0x40) {
				*dst++ = Half2Full1[*src - 0x3A] >> 8;
				*dst++ = Half2Full1[*src - 0x3A];
				src++;
			} else if (*src >= 'A' && *src <= 'Z') {
				WORD code = *src - 'A' + 0x8260;
				*dst++ = code >> 8;
				*dst++ = code;
				src++;
			} else if (*src >= 0x5B && *src <= 0x60) {
				*dst++ = Half2Full2[*src - 0x5B] >> 8;
				*dst++ = Half2Full2[*src - 0x5B];
				src++;
			} else if (*src >= 'a' && *src <= 'z') {
				WORD code = *src - 'a' + 0x8281;
				*dst++ = code >> 8;
				*dst++ = code;
				src++;
			} else if (*src >= 0x7B && *src <= 0x7E) {
				*dst++ = Half2Full3[*src - 0x7B] >> 8;
				*dst++ = Half2Full3[*src - 0x7B];
				src++;
			} else if (*src >= '\xA1' && *src <= '\xA5') {
				*dst++ = Half2Full4[*src - '\xA1'] >> 8;
				*dst++ = Half2Full4[*src - '\xA1'];
				src++;
			} else if (*src == '\xB3' && src[1] == '\xDE') {
				*dst++ = 0x83;
				*dst++ = 0x94;
				src += 2;
			} else if (*src >= '\xB6' && *src <= '\xCE' && src[1] == '\xDE') {
				*dst++ = Half2FullDaku[*src - '\xB6'] >> 8;
				*dst++ = Half2FullDaku[*src - '\xB6'];
				src += 2;
			} else if (*src >= '\xCA' && *src <= '\xCE' && src[1] == '\xDF') {
				*dst++ = Half2FullHanDaku[*src - '\xCA'] >> 8;
				*dst++ = Half2FullHanDaku[*src - '\xCA'];
				src += 2;
			} else if (*src >= '\xA6' && *src <= '\xDF') {
				*dst++ = Half2FullKana[*src - '\xA6'] >> 8;
				*dst++ = Half2FullKana[*src - '\xA6'];
				src++;
			} else if ((*src & 0x80) == 0) {
				*dst++ = 0x81;
				*dst++ = 0x40;
				src++;
			} else if ((BYTE)src[0] == 0x87 && (BYTE)src[1] >= 0x40 && (BYTE)src[1] <= 0x53) {
				WORD code = (((*src & 0xFF) << 8) | (src[1] & 0xFF)) - 0x8740;
				*dst++ = (0xF6C9 + code) >> 8;
				*dst++ = 0xF6C9 + code;
				src += 2;
			} else if ((BYTE)src[0] == 0x87 && (BYTE)src[1] >= 0x54 && (BYTE)src[1] <= 0x5D) {
				WORD code = (((*src & 0xFF) << 8) | (src[1] & 0xFF)) - 0x8754;
				*dst++ = (0xF6BF + code) >> 8;
				*dst++ = 0xF6BF + code;
				src += 2;
			} else if ((BYTE)src[0] == 0x87 && (BYTE)src[1] >= 0x85 && (BYTE)src[1] <= 0x89) {
				WORD code = (((*src & 0xFF) << 8) | (src[1] & 0xFF)) - 0x8785;
				*dst++ = (0xF6E5 + code) >> 8;
				*dst++ = 0xF6E5 + code;
				src += 2;
			} else if (isMusicSjis(((*src & 0xFF) << 8) | (src[1] & 0xFF))) {
				*dst++ = *src++;
				*dst++ = *src++;
			} else {
				*dst++ = 0x81;
				*dst++ = 0x40;
				src += 2;
			}
			count += 2;
		}
	}
	*dst = '\0';
}

/* Splits a time in ms into BCD hours, minutes, seconds and frames; a negative time sets bit 7 of the hours. */
void Time2HMSF(int ms, BYTE *h, BYTE *m, BYTE *s, BYTE *f)
{
	BOOL negative = FALSE;
	int rest;

	if (ms < 0) {
		ms = -ms;
		negative = TRUE;
	}
	*h = ms / 3600000;
	rest = ms % 3600000;
	*m = rest / 60000;
	rest %= 60000;
	*s = rest / 1000;
	rest %= 1000;
	*f = rest / 12;
	*h = (negative ? 0x80 : 0) | ((*h / 10) << 4) | (*h % 10);
	*m = ((*m / 10) << 4) | (*m % 10);
	*s = ((*s / 10) << 4) | (*s % 10);
	*f = ((*f / 10) << 4) | (*f % 10);
}

/* Opens or closes a descriptor of the disc subunit. */
BOOL AVCDescriptor(int fd, char subfunction, short descriptor)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_OPEN_DESCRIPTOR, 5, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_OPEN_DESCRIPTOR, 5, 0)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	AVCCom_SetOperand(&cmd, 0, AVC_DS_LIST_BY_ID);
	AVCCom_SetOperand(&cmd, 1, descriptor >> 8);
	AVCCom_SetOperand(&cmd, 2, descriptor);
	AVCCom_SetOperand(&cmd, 3, subfunction);
	AVCCom_SetOperand(&cmd, 4, 0);
	if (!AVCCom_Send(&cmd, fd)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

BOOL OpenDescriptorToRead(int fd, short descriptor)
{
	return AVCDescriptor(fd, AVC_DESC_READ_OPEN, descriptor);
}

BOOL OpenDescriptorToWrite(int fd, short descriptor)
{
	return AVCDescriptor(fd, AVC_DESC_WRITE_OPEN, descriptor);
}

BOOL CloseDescriptor(int fd, short descriptor)
{
	return AVCDescriptor(fd, AVC_DESC_CLOSE, descriptor);
}

/* Opens or closes the status descriptor of the disc subunit. */
BOOL DiscSubunitStatusDescriptor(int fd, char subfunction)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_OPEN_DESCRIPTOR, 4, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_OPEN_DESCRIPTOR, 4, 0)) {
		goto error;
	}
	AVCCom_SetOperand(&cmd, 0, AVC_DS_DISC_SUBUNIT_STATUS);
	AVCCom_SetOperand(&cmd, 1, 0);
	AVCCom_SetOperand(&cmd, 2, subfunction);
	AVCCom_SetOperand(&cmd, 3, 0);
	if (!AVCCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		goto error;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;

error:
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return FALSE;
}

BOOL OpenDiscSubunitStatusDescriptorToRead(int fd)
{
	return DiscSubunitStatusDescriptor(fd, AVC_DESC_READ_OPEN);
}

BOOL CloseDiscSubunitStatusDescriptor(int fd)
{
	return DiscSubunitStatusDescriptor(fd, AVC_DESC_CLOSE);
}

/* The digits of a BCD byte, and its value. */
#define BCD_HIGH(b) (((b) >> 4) & 0x0F)
#define BCD_LOW(b) ((b) & 0x0F)
#define BCD(b) (BCD_HIGH(b) * 10 + BCD_LOW(b))

/* The sound groups of a second of audio: 44100 samples, 512 to a group. */
#define SOUND_GROUPS_PER_SECOND (44100.0f / 512)

/*
 * The time at byte i of a response, as BCD hours (two bytes), minutes, seconds and frames (a frame being a sound
 * group), in sound groups. The hours are made a whole number first.
 */
#define HMSF_TO_GROUPS(rsp, i) \
	((DWORD)(BCD_HIGH(AVCCom_GetData(rsp, i)) * 1000.0f + BCD_LOW(AVCCom_GetData(rsp, i)) * 100.0f \
		 + BCD_HIGH(AVCCom_GetData(rsp, (i) + 1)) * 10.0f + BCD_LOW(AVCCom_GetData(rsp, (i) + 1))) \
		 * SOUND_GROUPS_PER_SECOND * 60 * 60 \
	 + (BCD_HIGH(AVCCom_GetData(rsp, (i) + 2)) * 10.0f + BCD_LOW(AVCCom_GetData(rsp, (i) + 2))) \
		 * SOUND_GROUPS_PER_SECOND * 60 \
	 + (BCD_HIGH(AVCCom_GetData(rsp, (i) + 3)) * 10.0f + BCD_LOW(AVCCom_GetData(rsp, (i) + 3))) \
		 * SOUND_GROUPS_PER_SECOND \
	 + (BCD_HIGH(AVCCom_GetData(rsp, (i) + 4)) * 10.0f + BCD_LOW(AVCCom_GetData(rsp, (i) + 4))))

/* Reads the free and total capacity of the disc, in sound groups. */
BOOL ReadAVObjectTypeSpecificCapacityInfoBlock(int fd, NETMD_CAPACITY *capacity)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_INFO_BLOCK, 14, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_INFO_BLOCK, 14, 29)) {
		goto error;
	}
	AVCCom_SetOperand(&cmd, 0, 0x02);
	AVCCom_SetOperand(&cmd, 1, AVC_DS_LIST_BY_ID);
	AVCCom_SetOperand(&cmd, 2, NETMD_DESC_DISC >> 8);
	AVCCom_SetOperand(&cmd, 3, NETMD_DESC_DISC & 0xFF);
	AVCCom_SetOperand(&cmd, 4, AVC_DS_INFO_BLOCK_BY_TYPE);
	AVCCom_SetOperand(&cmd, 5, AVC_INFO_CAPACITY >> 8);
	AVCCom_SetOperand(&cmd, 6, AVC_INFO_CAPACITY & 0xFF);
	AVCCom_SetOperand(&cmd, 7, 0x00);
	AVCCom_SetOperand(&cmd, 8, AVC_READ_RESULT_NONE);
	AVCCom_SetOperand(&cmd, 9, 0x00);
	AVCCom_SetOperand(&cmd, 10, 0x00);
	AVCCom_SetOperand(&cmd, 11, 0x00);
	AVCCom_SetOperand(&cmd, 12, 0x00);
	AVCCom_SetOperand(&cmd, 13, 0x00);
	if (!AVCCom_Send(&cmd, fd) || !AVCCom_Recv(&rsp, fd)) {
error:
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	capacity->remain = HMSF_TO_GROUPS(&rsp, 24);
	capacity->total = HMSF_TO_GROUPS(&rsp, 17);
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/* Reads the disc title in full-width (kind != 0) or half-width characters, a block at a time. */
BOOL ReadInfoBlockForDiscTitle(int fd, char *name, int kind)
{
	char buf[1785];
	AVCCom cmd;
	AVCCom rsp;
	char *p = buf;
	WORD size;
	WORD total;
	WORD offset;
	DWORD read;

	memset(buf, 0, sizeof(buf));
	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_INFO_BLOCK, 16, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_INFO_BLOCK, 16, sizeof(buf))) {
		goto error;
	}
	AVCCom_SetOperand(&cmd, 0, 0x02);
	AVCCom_SetOperand(&cmd, 1, AVC_DS_ENTRY_BY_POSITION);
	AVCCom_SetOperand(&cmd, 2, NETMD_DESC_DISC_TITLE >> 8);
	AVCCom_SetOperand(&cmd, 3, NETMD_DESC_DISC_TITLE & 0xFF);
	AVCCom_SetOperand(&cmd, 4, 0x00);
	if (kind) {
		AVCCom_SetOperand(&cmd, 5, 0x00);
	} else {
		AVCCom_SetOperand(&cmd, 5, 0x01);
	}
	AVCCom_SetOperand(&cmd, 6, AVC_DS_INFO_BLOCK_BY_TYPE);
	AVCCom_SetOperand(&cmd, 7, AVC_INFO_RAW_TEXT >> 8);
	AVCCom_SetOperand(&cmd, 8, AVC_INFO_RAW_TEXT & 0xFF);
	AVCCom_SetOperand(&cmd, 9, 0x00);
	AVCCom_SetOperand(&cmd, 10, AVC_READ_RESULT_NONE);
	AVCCom_SetOperand(&cmd, 11, 0x00);
	AVCCom_SetOperand(&cmd, 12, 0x00);
	AVCCom_SetOperand(&cmd, 13, 0x00);
	AVCCom_SetOperand(&cmd, 14, 0x00);
	AVCCom_SetOperand(&cmd, 15, 0x00);
	if (!AVCCom_Send(&cmd, fd) || !AVCCom_Recv(&rsp, fd)) {
error:
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	size = (AVCCom_GetOperand(&rsp, 12) << 8) + AVCCom_GetOperand(&rsp, 13) - AVC_INFO_BLOCK_HEADER_SIZE;
	total = (AVCCom_GetData(&rsp, AVC_INFO_PRIMARY_FIELDS_LENGTH) << 8)
	    + AVCCom_GetData(&rsp, AVC_INFO_PRIMARY_FIELDS_LENGTH + 1);
	if (total > sizeof(buf)) {
		total = sizeof(buf);
	}
	memcpy(p, AVCCom_GetDataAdd(&rsp, AVC_INFO_BLOCK_HEADER_SIZE), size);
	p += size;
	read = size;
	offset = read + AVC_INFO_BLOCK_HEADER_SIZE;
	total -= read;
	while (total != 0) {
		AVCCom_SetOperand(&cmd, 12, total >> 8);
		AVCCom_SetOperand(&cmd, 13, total & 0xFF);
		AVCCom_SetOperand(&cmd, 14, offset >> 8);
		AVCCom_SetOperand(&cmd, 15, offset & 0xFF);
		if (!AVCCom_Send(&cmd, fd)) {
			goto error;
		}
		if (!AVCCom_SetDtNum(&rsp, total)) {
			goto error;
		}
		if (!AVCCom_Recv(&rsp, fd)) {
			goto error;
		}
		size = (AVCCom_GetOperand(&rsp, 12) << 8) + AVCCom_GetOperand(&rsp, 13);
		memcpy(p, AVCCom_GetDataAdd(&rsp, 0), size);
		p += size;
		read += size;
		offset += size;
		if (size >= total) {
			break;
		}
		total -= size;
	}
	strncpy_md2pc(name, buf, read);
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/* Reads the character set of the titles: 0xFF when the recorder does not say. */
BOOL ReadInfoBlockForCharacterCode(int fd, BYTE *code, int kind)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_INFO_BLOCK, 16, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_INFO_BLOCK, 16, 8)) {
		goto error;
	}
	AVCCom_SetOperand(&cmd, 0, 0x02);
	AVCCom_SetOperand(&cmd, 1, AVC_DS_ENTRY_BY_POSITION);
	AVCCom_SetOperand(&cmd, 2, NETMD_DESC_DISC_TITLE >> 8);
	AVCCom_SetOperand(&cmd, 3, NETMD_DESC_DISC_TITLE & 0xFF);
	AVCCom_SetOperand(&cmd, 4, 0x00);
	if (kind) {
		AVCCom_SetOperand(&cmd, 5, 0x00);
	} else {
		AVCCom_SetOperand(&cmd, 5, 0x01);
	}
	AVCCom_SetOperand(&cmd, 6, AVC_DS_INFO_BLOCK_BY_TYPE);
	AVCCom_SetOperand(&cmd, 7, AVC_INFO_CHARACTER_CODE >> 8);
	AVCCom_SetOperand(&cmd, 8, AVC_INFO_CHARACTER_CODE & 0xFF);
	AVCCom_SetOperand(&cmd, 9, 0x00);
	AVCCom_SetOperand(&cmd, 10, AVC_READ_RESULT_NONE);
	AVCCom_SetOperand(&cmd, 11, 0x00);
	AVCCom_SetOperand(&cmd, 12, 0x00);
	AVCCom_SetOperand(&cmd, 13, 0x00);
	AVCCom_SetOperand(&cmd, 14, 0x00);
	AVCCom_SetOperand(&cmd, 15, 0x00);
	if (!AVCCom_Send(&cmd, fd) || !AVCCom_Recv(&rsp, fd)) {
error:
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	if (AVCCom_GetData(&rsp, 6) == 0x80) {
		*code = AVCCom_GetData(&rsp, 7);
	} else {
		*code = 0xFF;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/* Reads whether the disc is write-protected. */
BOOL ReadDiscRecordableInformation(int fd, int *protect)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_INFO_BLOCK, 10, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_INFO_BLOCK, 11, 0)) {
		goto error;
	}
	/* The disc, read for 1 byte at 0x0B. */
	AVCCom_SetOperand(&cmd, 0, 0x01);
	AVCCom_SetOperand(&cmd, 1, AVC_DS_LIST_BY_ID);
	AVCCom_SetOperand(&cmd, 2, NETMD_DESC_DISC >> 8);
	AVCCom_SetOperand(&cmd, 3, NETMD_DESC_DISC & 0xFF);
	AVCCom_SetOperand(&cmd, 4, AVC_READ_RESULT_NONE);
	AVCCom_SetOperand(&cmd, 5, 0x00);
	AVCCom_SetOperand(&cmd, 6, 0x00);
	AVCCom_SetOperand(&cmd, 7, 0x01);
	AVCCom_SetOperand(&cmd, 8, 0x00);
	AVCCom_SetOperand(&cmd, 9, 0x0B);
	if (!AVCCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		goto error;
	}
	*protect = (AVCCom_GetOperand(&rsp, 10) >> 6) & 1;
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;

error:
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return FALSE;
}

/*
 * Writes a new disc title over the old one, of length bytes, in chunks of 256 bytes; the recorder may take less of
 * a chunk than was sent, and asks for the rest.
 */
BOOL WriteInfoBlockForDiscTitle(int fd, char *name, WORD length, short descriptor, BYTE charset)
{
	char buf[1785];
	AVCCom cmd;
	AVCCom rsp;
	WORD next = 0;
	WORD len;
	WORD offset;
	WORD chunk;
	WORD remove;

	strncpy_pc2md(buf, name, descriptor, 0, charset, sizeof(buf));
	len = strlen(buf);
	if (len == 0 && length == 0) {
		return TRUE;
	}
	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_WRITE_INFO_BLOCK, 18, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_WRITE_INFO_BLOCK, 18, 0)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	remove = length > next ? length - next : 0;
	do {
		offset = next;
		if (len > 256) {
			chunk = 256;
			len -= 256;
			next = offset + 256;
		} else {
			chunk = len;
			len = 0;
			next = offset + len;
		}
		AVCCom_SetOperand(&rsp, 10, AVC_PARTIAL_REPLACE_INCOMPLETE);
		while (AVCCom_GetOperand(&rsp, 10) == AVC_PARTIAL_REPLACE_INCOMPLETE) {
			if (!AVCCom_SetDtNum(&cmd, chunk)) {
				AVCCom_Free(&cmd);
				AVCCom_Free(&rsp);
				return FALSE;
			}
			AVCCom_SetOperand(&cmd, 0, 0x02);
			AVCCom_SetOperand(&cmd, 1, AVC_DS_ENTRY_BY_POSITION);
			AVCCom_SetOperand(&cmd, 2, NETMD_DESC_DISC_TITLE >> 8);
			AVCCom_SetOperand(&cmd, 3, NETMD_DESC_DISC_TITLE & 0xFF);
			AVCCom_SetOperand(&cmd, 4, 0x00);
			if (descriptor == NETMD_DESC_TITLE_HALF) {
				AVCCom_SetOperand(&cmd, 5, 0x00);
			} else {
				AVCCom_SetOperand(&cmd, 5, 0x01);
			}
			AVCCom_SetOperand(&cmd, 6, AVC_DS_INFO_BLOCK_BY_TYPE);
			AVCCom_SetOperand(&cmd, 7, AVC_INFO_RAW_TEXT >> 8);
			AVCCom_SetOperand(&cmd, 8, AVC_INFO_RAW_TEXT & 0xFF);
			AVCCom_SetOperand(&cmd, 9, 0x00);
			AVCCom_SetOperand(&cmd, 10, AVC_PARTIAL_REPLACE);
			AVCCom_SetOperand(&cmd, 11, 0x00);
			AVCCom_SetOperand(&cmd, 12, chunk >> 8);
			AVCCom_SetOperand(&cmd, 13, chunk & 0xFF);
			AVCCom_SetOperand(&cmd, 14, offset >> 8);
			AVCCom_SetOperand(&cmd, 15, offset & 0xFF);
			AVCCom_SetOperand(&cmd, 16, remove >> 8);
			AVCCom_SetOperand(&cmd, 17, remove & 0xFF);
			memcpy(AVCCom_GetDataAdd(&cmd, 0), buf + offset, chunk);
			if (!AVCCom_Send(&cmd, fd)) {
				AVCCom_Free(&cmd);
				AVCCom_Free(&rsp);
				return FALSE;
			}
			if (!AVCCom_Recv(&rsp, fd)) {
				AVCCom_Free(&cmd);
				AVCCom_Free(&rsp);
				return FALSE;
			}
			chunk -= (AVCCom_GetOperand(&rsp, 12) << 8) + AVCCom_GetOperand(&rsp, 13);
			offset += (AVCCom_GetOperand(&rsp, 12) << 8) + AVCCom_GetOperand(&rsp, 13);
			remove -= (AVCCom_GetOperand(&rsp, 16) << 8) + AVCCom_GetOperand(&rsp, 17);
		}
	} while (len != 0);
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/* Writes the character set of the titles. */
BOOL WriteInfoBlockForCharacterCode(int fd, BYTE code, short descriptor)
{
	AVCCom cmd;
	AVCCom rsp;
	BYTE data[2];

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_WRITE_INFO_BLOCK, 18, 2)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_WRITE_INFO_BLOCK, 18, 0)) {
		goto error;
	}
	data[0] = 0x80;
	data[1] = code;
	AVCCom_SetOperand(&cmd, 0, 0x02);
	AVCCom_SetOperand(&cmd, 1, AVC_DS_ENTRY_BY_POSITION);
	AVCCom_SetOperand(&cmd, 2, NETMD_DESC_DISC_TITLE >> 8);
	AVCCom_SetOperand(&cmd, 3, NETMD_DESC_DISC_TITLE & 0xFF);
	AVCCom_SetOperand(&cmd, 4, 0x00);
	if (descriptor == NETMD_DESC_TITLE_HALF) {
		AVCCom_SetOperand(&cmd, 5, 0x00);
	} else {
		AVCCom_SetOperand(&cmd, 5, 0x01);
	}
	AVCCom_SetOperand(&cmd, 6, AVC_DS_INFO_BLOCK_BY_TYPE);
	AVCCom_SetOperand(&cmd, 7, AVC_INFO_CHARACTER_CODE >> 8);
	AVCCom_SetOperand(&cmd, 8, AVC_INFO_CHARACTER_CODE & 0xFF);
	AVCCom_SetOperand(&cmd, 9, 0x00);
	AVCCom_SetOperand(&cmd, 10, AVC_PARTIAL_REPLACE);
	AVCCom_SetOperand(&cmd, 11, 0x00);
	AVCCom_SetOperand(&cmd, 12, 0x00);
	AVCCom_SetOperand(&cmd, 13, 0x02);
	AVCCom_SetOperand(&cmd, 14, 0x00);
	AVCCom_SetOperand(&cmd, 15, 0x00);
	AVCCom_SetOperand(&cmd, 16, 0x00);
	AVCCom_SetOperand(&cmd, 17, 0x02);
	memcpy(AVCCom_GetDataAdd(&cmd, 0), data, 2);
	if (!AVCCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		goto error;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;

error:
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return FALSE;
}

/* Reads the number of tracks on the disc. */
BOOL ReadCurrentTotalNumberOfItemsInfoBlock(int fd, int *count)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_INFO_BLOCK, 14, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_INFO_BLOCK, 14, 8)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	AVCCom_SetOperand(&cmd, 0, 0x02);
	AVCCom_SetOperand(&cmd, 1, AVC_DS_LIST_BY_ID);
	AVCCom_SetOperand(&cmd, 2, NETMD_DESC_TRACKS >> 8);
	AVCCom_SetOperand(&cmd, 3, NETMD_DESC_TRACKS & 0xFF);
	AVCCom_SetOperand(&cmd, 4, AVC_DS_INFO_BLOCK_BY_TYPE);
	AVCCom_SetOperand(&cmd, 5, AVC_INFO_TOTAL_NUMBER_OF_ITEMS >> 8);
	AVCCom_SetOperand(&cmd, 6, AVC_INFO_TOTAL_NUMBER_OF_ITEMS & 0xFF);
	AVCCom_SetOperand(&cmd, 7, 0x00);
	AVCCom_SetOperand(&cmd, 8, AVC_READ_RESULT_NONE);
	AVCCom_SetOperand(&cmd, 9, 0x00);
	AVCCom_SetOperand(&cmd, 10, 0x00);
	AVCCom_SetOperand(&cmd, 11, 0x00);
	AVCCom_SetOperand(&cmd, 12, 0x00);
	AVCCom_SetOperand(&cmd, 13, 0x00);
	if (!AVCCom_Send(&cmd, fd)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	*count = (AVCCom_GetData(&rsp, 6) << 8) | AVCCom_GetData(&rsp, 7);
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/* Reads the title of a track (from 1), a block at a time; lp, when not NULL, says whether it is an LP track. */
BOOL ReadInfoBlockForAudioTrackTitle(int fd, short descriptor, DWORD track, char *title, BOOL *lp)
{
	char buf[1785];
	AVCCom cmd;
	AVCCom rsp;
	char *p = buf;
	WORD size;
	WORD total;
	WORD offset;
	int read;

	memset(buf, 0, sizeof(buf));
	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_INFO_BLOCK, 16, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_INFO_BLOCK, 16, sizeof(buf))) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	track--;
	AVCCom_SetOperand(&cmd, 0, 0x02);
	AVCCom_SetOperand(&cmd, 1, AVC_DS_ENTRY_BY_POSITION);
	AVCCom_SetOperand(&cmd, 2, descriptor >> 8);
	AVCCom_SetOperand(&cmd, 3, descriptor & 0xFF);
	AVCCom_SetOperand(&cmd, 4, track >> 8);
	AVCCom_SetOperand(&cmd, 5, track & 0xFF);
	AVCCom_SetOperand(&cmd, 6, AVC_DS_INFO_BLOCK_BY_TYPE);
	AVCCom_SetOperand(&cmd, 7, AVC_INFO_RAW_TEXT >> 8);
	AVCCom_SetOperand(&cmd, 8, AVC_INFO_RAW_TEXT & 0xFF);
	AVCCom_SetOperand(&cmd, 9, 0x00);
	AVCCom_SetOperand(&cmd, 10, AVC_READ_RESULT_NONE);
	AVCCom_SetOperand(&cmd, 11, 0x00);
	AVCCom_SetOperand(&cmd, 12, 0x00);
	AVCCom_SetOperand(&cmd, 13, 0x00);
	AVCCom_SetOperand(&cmd, 14, 0x00);
	AVCCom_SetOperand(&cmd, 15, 0x00);
	if (!AVCCom_Send(&cmd, fd)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	size = (AVCCom_GetOperand(&rsp, 12) << 8) + AVCCom_GetOperand(&rsp, 13) - AVC_INFO_BLOCK_HEADER_SIZE;
	total = (AVCCom_GetData(&rsp, AVC_INFO_PRIMARY_FIELDS_LENGTH) << 8)
	    + AVCCom_GetData(&rsp, AVC_INFO_PRIMARY_FIELDS_LENGTH + 1);
	if (total > sizeof(buf)) {
		total = sizeof(buf);
	}
	memcpy(p, AVCCom_GetDataAdd(&rsp, AVC_INFO_BLOCK_HEADER_SIZE), size);
	p += size;
	read = size;
	offset = read + AVC_INFO_BLOCK_HEADER_SIZE;
	total -= read;
	while (total != 0) {
		AVCCom_SetOperand(&cmd, 12, total >> 8);
		AVCCom_SetOperand(&cmd, 13, total & 0xFF);
		AVCCom_SetOperand(&cmd, 14, offset >> 8);
		AVCCom_SetOperand(&cmd, 15, offset & 0xFF);
		if (!AVCCom_Send(&cmd, fd)) {
			AVCCom_Free(&cmd);
			AVCCom_Free(&rsp);
			return FALSE;
		}
		if (!AVCCom_SetDtNum(&rsp, total)) {
			AVCCom_Free(&cmd);
			AVCCom_Free(&rsp);
			return FALSE;
		}
		if (!AVCCom_Recv(&rsp, fd)) {
			AVCCom_Free(&cmd);
			AVCCom_Free(&rsp);
			return FALSE;
		}
		size = (AVCCom_GetOperand(&rsp, 12) << 8) + AVCCom_GetOperand(&rsp, 13);
		memcpy(p, AVCCom_GetDataAdd(&rsp, 0), size);
		p += size;
		read += size;
		offset += size;
		if (size >= total) {
			break;
		}
		total -= size;
	}
	if (read <= (int)sizeof(buf)) {
		if (lp != NULL) {
			*lp = strncpy_md2pc(title, buf, read);
		} else {
			strncpy_md2pc(title, buf, read);
		}
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/* Reads the recording format of a track: the codec, and the bitrate and channels it takes. */
BOOL ReadInfoBlockForAudioRecordingParameter(int fd, short descriptor, DWORD track, NETMD_ATTR *attr)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_INFO_BLOCK, 16, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_INFO_BLOCK, 16, 10)) {
		goto error;
	}
	track--;
	AVCCom_SetOperand(&cmd, 0, 0x02);
	AVCCom_SetOperand(&cmd, 1, AVC_DS_ENTRY_BY_POSITION);
	AVCCom_SetOperand(&cmd, 2, descriptor >> 8);
	AVCCom_SetOperand(&cmd, 3, descriptor & 0xFF);
	AVCCom_SetOperand(&cmd, 4, track >> 8);
	AVCCom_SetOperand(&cmd, 5, track & 0xFF);
	AVCCom_SetOperand(&cmd, 6, AVC_DS_INFO_BLOCK_BY_TYPE);
	AVCCom_SetOperand(&cmd, 7, AVC_INFO_AUDIO_RECORDING_PARAMETER >> 8);
	AVCCom_SetOperand(&cmd, 8, AVC_INFO_AUDIO_RECORDING_PARAMETER & 0xFF);
	AVCCom_SetOperand(&cmd, 9, 0x00);
	AVCCom_SetOperand(&cmd, 10, AVC_READ_RESULT_NONE);
	AVCCom_SetOperand(&cmd, 11, 0x00);
	AVCCom_SetOperand(&cmd, 12, 0x00);
	AVCCom_SetOperand(&cmd, 13, 0x00);
	AVCCom_SetOperand(&cmd, 14, 0x00);
	AVCCom_SetOperand(&cmd, 15, 0x00);
	if (!AVCCom_Send(&cmd, fd) || !AVCCom_Recv(&rsp, fd)) {
error:
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	if (AVCCom_GetData(&rsp, 8) == NETMD_FORMAT_SP) {
		strncpy(attr->codec, "AT1", 4);
		if (AVCCom_GetData(&rsp, 9) == 0) {
			attr->bitrate = 292;
			attr->channels = 0;
		} else {
			attr->bitrate = 146;
			attr->channels = 1;
		}
	} else {
		strncpy(attr->codec, "AT3", 4);
		if (AVCCom_GetData(&rsp, 8) == NETMD_FORMAT_LP2) {
			attr->bitrate = 132;
			attr->channels = 0;
		} else {
			attr->bitrate = 66;
			attr->channels = 1;
		}
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/*
 * Reads the length of a track, as hours (two bytes), minutes, seconds and frames: in milliseconds, and in sound
 * groups of 11.6 ms scaled by the codec.
 */
BOOL ReadInfoBlockForSizeIndicator(int fd, short descriptor, DWORD track, NETMD_ATTR *attr)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_INFO_BLOCK, 16, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_INFO_BLOCK, 16, 12)) {
		goto error;
	}
	track--;
	AVCCom_SetOperand(&cmd, 0, 0x02);
	AVCCom_SetOperand(&cmd, 1, AVC_DS_ENTRY_BY_POSITION);
	AVCCom_SetOperand(&cmd, 2, descriptor >> 8);
	AVCCom_SetOperand(&cmd, 3, descriptor & 0xFF);
	AVCCom_SetOperand(&cmd, 4, track >> 8);
	AVCCom_SetOperand(&cmd, 5, track & 0xFF);
	AVCCom_SetOperand(&cmd, 6, AVC_DS_INFO_BLOCK_BY_TYPE);
	AVCCom_SetOperand(&cmd, 7, AVC_INFO_SIZE_INDICATOR >> 8);
	AVCCom_SetOperand(&cmd, 8, AVC_INFO_SIZE_INDICATOR & 0xFF);
	AVCCom_SetOperand(&cmd, 9, 0x00);
	AVCCom_SetOperand(&cmd, 10, AVC_READ_RESULT_NONE);
	AVCCom_SetOperand(&cmd, 11, 0x00);
	AVCCom_SetOperand(&cmd, 12, 0x00);
	AVCCom_SetOperand(&cmd, 13, 0x00);
	AVCCom_SetOperand(&cmd, 14, 0x00);
	AVCCom_SetOperand(&cmd, 15, 0x00);
	if (!AVCCom_Send(&cmd, fd) || !AVCCom_Recv(&rsp, fd)) {
error:
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	attr->length = (BCD_HIGH(AVCCom_GetData(&rsp, 7)) * 1000 + BCD_LOW(AVCCom_GetData(&rsp, 7)) * 100
	                   + BCD_HIGH(AVCCom_GetData(&rsp, 8)) * 10 + BCD_LOW(AVCCom_GetData(&rsp, 8)))
	        * 3600000
	    + BCD(AVCCom_GetData(&rsp, 9)) * 60000 + BCD(AVCCom_GetData(&rsp, 10)) * 1000
	    + BCD(AVCCom_GetData(&rsp, 11)) * 12;
	attr->groups = ((BCD_HIGH(AVCCom_GetData(&rsp, 7)) * 1000 + BCD_LOW(AVCCom_GetData(&rsp, 7)) * 100
	                    + BCD_HIGH(AVCCom_GetData(&rsp, 8)) * 10 + BCD_LOW(AVCCom_GetData(&rsp, 8)))
	                       * 36000000
	                   + BCD(AVCCom_GetData(&rsp, 9)) * 600000 + BCD(AVCCom_GetData(&rsp, 10)) * 10000
	                   + BCD(AVCCom_GetData(&rsp, 11)) * 116)
	    / 116U;
	if (strncmp(attr->codec, "AT1", 4) == 0) {
		if (attr->channels == 0) {
			attr->groups *= 384;
		} else {
			attr->groups *= 192;
		}
	} else if (attr->bitrate == 132) {
		attr->groups *= 192;
	} else {
		attr->groups *= 96;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/* Reads whether a track is protected against editing. */
BOOL ReadInfoBlockForTrackAttributes(int fd, short descriptor, DWORD track, NETMD_ATTR *attr)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_INFO_BLOCK, 12, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_INFO_BLOCK, 13, 0)) {
		goto error;
	}
	track--;
	/* The track, read for 1 byte at 0x08. */
	AVCCom_SetOperand(&cmd, 0, 0x01);
	AVCCom_SetOperand(&cmd, 1, AVC_DS_ENTRY_BY_POSITION);
	AVCCom_SetOperand(&cmd, 2, descriptor >> 8);
	AVCCom_SetOperand(&cmd, 3, descriptor & 0xFF);
	AVCCom_SetOperand(&cmd, 4, track >> 8);
	AVCCom_SetOperand(&cmd, 5, track & 0xFF);
	AVCCom_SetOperand(&cmd, 6, AVC_READ_RESULT_NONE);
	AVCCom_SetOperand(&cmd, 7, 0x00);
	AVCCom_SetOperand(&cmd, 8, 0x00);
	AVCCom_SetOperand(&cmd, 9, 0x01);
	AVCCom_SetOperand(&cmd, 10, 0x00);
	AVCCom_SetOperand(&cmd, 11, 0x08);
	if (!AVCCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		goto error;
	}
	attr->protect = AVCCom_GetOperand(&rsp, 12) & 1;
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;

error:
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return FALSE;
}

/* The opcode of the disc subunit that reads a descriptor. */
#define AVC_READ_DESCRIPTOR 0x09

/* Reads whether the disc can be edited. */
BOOL ReadMediaAndEditStatusInfoBlock(int fd, BOOL *editable)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_DESCRIPTOR, 17, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_DESCRIPTOR, 17, 9)) {
		goto error;
	}
	AVCCom_SetOperand(&cmd, 0, AVC_DS_DISC_SUBUNIT_STATUS);
	AVCCom_SetOperand(&cmd, 1, 0x01);
	AVCCom_SetOperand(&cmd, 2, 0x02);
	AVCCom_SetOperand(&cmd, 3, AVC_DS_INFO_BLOCK_BY_TYPE);
	AVCCom_SetOperand(&cmd, 4, 0x88);
	AVCCom_SetOperand(&cmd, 5, 0x00);
	AVCCom_SetOperand(&cmd, 6, 0x00);
	AVCCom_SetOperand(&cmd, 7, AVC_DS_INFO_BLOCK_BY_TYPE);
	AVCCom_SetOperand(&cmd, 8, AVC_INFO_MEDIA_AND_EDIT_STATUS >> 8);
	AVCCom_SetOperand(&cmd, 9, AVC_INFO_MEDIA_AND_EDIT_STATUS & 0xFF);
	AVCCom_SetOperand(&cmd, 10, 0x00);
	AVCCom_SetOperand(&cmd, 11, AVC_READ_RESULT_NONE);
	AVCCom_SetOperand(&cmd, 12, 0x00);
	AVCCom_SetOperand(&cmd, 13, 0x00);
	AVCCom_SetOperand(&cmd, 14, 0x00);
	AVCCom_SetOperand(&cmd, 15, 0x00);
	AVCCom_SetOperand(&cmd, 16, 0x00);
	if (!AVCCom_Send(&cmd, fd) || !AVCCom_Recv(&rsp, fd)) {
error:
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	if (AVCCom_GetData(&rsp, 6) & 0x40) {
		*editable = TRUE;
	} else {
		*editable = FALSE;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/*
 * Reads the plug configuration: the recording format, whether it is mono, and one more word.
 * NOTE: bug: the callers pass a single byte for the word.
 */
BOOL ReadPlugConfigurationInfoBlock(int fd, BYTE *format, BYTE *mono, WORD *unknown)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_DESCRIPTOR, 21, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_DESCRIPTOR, 21, 14)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	AVCCom_SetOperand(&cmd, 0, AVC_DS_DISC_SUBUNIT_STATUS);
	AVCCom_SetOperand(&cmd, 1, 0x01);
	AVCCom_SetOperand(&cmd, 2, 0x03);
	AVCCom_SetOperand(&cmd, 3, AVC_DS_INFO_BLOCK_BY_TYPE);
	AVCCom_SetOperand(&cmd, 4, 0x88);
	AVCCom_SetOperand(&cmd, 5, 0x01);
	AVCCom_SetOperand(&cmd, 6, 0x00);
	AVCCom_SetOperand(&cmd, 7, AVC_DS_INFO_BLOCK_BY_TYPE);
	AVCCom_SetOperand(&cmd, 8, 0x88);
	AVCCom_SetOperand(&cmd, 9, 0x05);
	AVCCom_SetOperand(&cmd, 10, 0x00);
	AVCCom_SetOperand(&cmd, 11, AVC_DS_INFO_BLOCK_BY_TYPE);
	AVCCom_SetOperand(&cmd, 12, AVC_INFO_PLUG_CONFIGURATION >> 8);
	AVCCom_SetOperand(&cmd, 13, AVC_INFO_PLUG_CONFIGURATION & 0xFF);
	AVCCom_SetOperand(&cmd, 14, 0x00);
	AVCCom_SetOperand(&cmd, 15, AVC_READ_RESULT_NONE);
	AVCCom_SetOperand(&cmd, 16, 0x00);
	AVCCom_SetOperand(&cmd, 17, 0x00);
	AVCCom_SetOperand(&cmd, 18, 0x00);
	AVCCom_SetOperand(&cmd, 19, 0x00);
	AVCCom_SetOperand(&cmd, 20, 0x00);
	if (!AVCCom_Send(&cmd, fd)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	*format = AVCCom_GetData(&rsp, 10);
	*mono = AVCCom_GetData(&rsp, 11);
	*unknown = (AVCCom_GetData(&rsp, 12) << 8) | AVCCom_GetData(&rsp, 13);
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/* Reads the operating mode of the recorder. */
BOOL ReadOperatingModeInfoBlock(int fd, BYTE *mode)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_DESCRIPTOR, 21, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_DESCRIPTOR, 21, 9)) {
		goto error;
	}
	AVCCom_SetOperand(&cmd, 0, AVC_DS_DISC_SUBUNIT_STATUS);
	AVCCom_SetOperand(&cmd, 1, 0x01);
	AVCCom_SetOperand(&cmd, 2, 0x03);
	AVCCom_SetOperand(&cmd, 3, AVC_DS_INFO_BLOCK_BY_TYPE);
	AVCCom_SetOperand(&cmd, 4, 0x88);
	AVCCom_SetOperand(&cmd, 5, 0x02);
	AVCCom_SetOperand(&cmd, 6, 0x00);
	AVCCom_SetOperand(&cmd, 7, AVC_DS_INFO_BLOCK_BY_TYPE);
	AVCCom_SetOperand(&cmd, 8, 0x88);
	AVCCom_SetOperand(&cmd, 9, 0x05);
	AVCCom_SetOperand(&cmd, 10, 0x00);
	AVCCom_SetOperand(&cmd, 11, AVC_DS_INFO_BLOCK_BY_TYPE);
	AVCCom_SetOperand(&cmd, 12, AVC_INFO_OPERATING_MODE >> 8);
	AVCCom_SetOperand(&cmd, 13, AVC_INFO_OPERATING_MODE & 0xFF);
	AVCCom_SetOperand(&cmd, 14, 0x00);
	AVCCom_SetOperand(&cmd, 15, AVC_READ_RESULT_NONE);
	AVCCom_SetOperand(&cmd, 16, 0x00);
	AVCCom_SetOperand(&cmd, 17, 0x00);
	AVCCom_SetOperand(&cmd, 18, 0x00);
	AVCCom_SetOperand(&cmd, 19, 0x00);
	AVCCom_SetOperand(&cmd, 20, 0x00);
	if (!AVCCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		goto error;
	}
	*mode = AVCCom_GetData(&rsp, 6);
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;

error:
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return FALSE;
}

/*
 * Writes a new title of a track (from 1) over the old one, of length bytes, in chunks of 256 bytes, as
 * WriteInfoBlockForDiscTitle does; each response must name the track.
 */
BOOL WriteInfoBlockForAudioTrackTitle(int fd, short descriptor, DWORD track, char *title, WORD length, int format,
    BYTE charset)
{
	char buf[1778];
	AVCCom cmd;
	AVCCom rsp;
	WORD next = 0;
	WORD len;
	WORD offset;
	WORD chunk;
	WORD remove;

	strncpy_pc2md(buf, title, descriptor, format, charset, sizeof(buf));
	len = strlen(buf);
	if (len == 0 && length == 0) {
		return TRUE;
	}
	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_WRITE_INFO_BLOCK, 18, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_WRITE_INFO_BLOCK, 18, 0)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	track--;
	remove = length > next ? length - next : 0;
	do {
		offset = next;
		if (len > 256) {
			chunk = 256;
			len -= 256;
			next = offset + 256;
		} else {
			chunk = len;
			len = 0;
		}
		AVCCom_SetOperand(&rsp, 10, AVC_PARTIAL_REPLACE_INCOMPLETE);
		while (AVCCom_GetOperand(&rsp, 10) == AVC_PARTIAL_REPLACE_INCOMPLETE) {
			if (!AVCCom_SetDtNum(&cmd, chunk)) {
				AVCCom_Free(&cmd);
				AVCCom_Free(&rsp);
				return FALSE;
			}
			AVCCom_SetOperand(&cmd, 0, 0x02);
			AVCCom_SetOperand(&cmd, 1, AVC_DS_ENTRY_BY_POSITION);
			AVCCom_SetOperand(&cmd, 2, descriptor >> 8);
			AVCCom_SetOperand(&cmd, 3, descriptor & 0xFF);
			AVCCom_SetOperand(&cmd, 4, track >> 8);
			AVCCom_SetOperand(&cmd, 5, track & 0xFF);
			AVCCom_SetOperand(&cmd, 6, AVC_DS_INFO_BLOCK_BY_TYPE);
			AVCCom_SetOperand(&cmd, 7, AVC_INFO_RAW_TEXT >> 8);
			AVCCom_SetOperand(&cmd, 8, AVC_INFO_RAW_TEXT & 0xFF);
			AVCCom_SetOperand(&cmd, 9, 0x00);
			AVCCom_SetOperand(&cmd, 10, AVC_PARTIAL_REPLACE);
			AVCCom_SetOperand(&cmd, 11, 0x00);
			AVCCom_SetOperand(&cmd, 12, chunk >> 8);
			AVCCom_SetOperand(&cmd, 13, chunk & 0xFF);
			AVCCom_SetOperand(&cmd, 14, offset >> 8);
			AVCCom_SetOperand(&cmd, 15, offset & 0xFF);
			AVCCom_SetOperand(&cmd, 16, remove >> 8);
			AVCCom_SetOperand(&cmd, 17, remove & 0xFF);
			memcpy(AVCCom_GetDataAdd(&cmd, 0), buf + offset, chunk);
			if (!AVCCom_Send(&cmd, fd)) {
				AVCCom_Free(&cmd);
				AVCCom_Free(&rsp);
				return FALSE;
			}
			if (!AVCCom_Recv(&rsp, fd)) {
				AVCCom_Free(&cmd);
				AVCCom_Free(&rsp);
				return FALSE;
			}
			if ((WORD)((AVCCom_GetOperand(&rsp, 4) << 8) + AVCCom_GetOperand(&rsp, 5)) != track) {
				AVCCom_Free(&cmd);
				AVCCom_Free(&rsp);
				return FALSE;
			}
			chunk -= (AVCCom_GetOperand(&rsp, 12) << 8) + AVCCom_GetOperand(&rsp, 13);
			offset += (AVCCom_GetOperand(&rsp, 12) << 8) + AVCCom_GetOperand(&rsp, 13);
			remove -= (AVCCom_GetOperand(&rsp, 16) << 8) + AVCCom_GetOperand(&rsp, 17);
		}
	} while (len != 0);
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/* Moves the pickup to the start of a track (from 1). */
BOOL NetMDSearchAudioTrack(int fd, DWORD track)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_SEARCH, 8, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_SEARCH, 8, 0)) {
		goto error;
	}
	track--;
	AVCCom_SetOperand(&cmd, 0, 0xFF);
	AVCCom_SetOperand(&cmd, 1, 0x01);
	AVCCom_SetOperand(&cmd, 2, 0x00);
	AVCCom_SetOperand(&cmd, 3, 0x00);
	AVCCom_SetOperand(&cmd, 4, 0x00);
	AVCCom_SetOperand(&cmd, 5, 0x00);
	AVCCom_SetOperand(&cmd, 6, track >> 8);
	AVCCom_SetOperand(&cmd, 7, track & 0xFF);
	if (!AVCCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		goto error;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;

error:
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return FALSE;
}

/* Moves the pickup to the start of a track (from 0). */
BOOL NetMDAMSByTrack(int fd, WORD track)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_SEARCH, 8, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_SEARCH, 8, 0)) {
		goto error;
	}
	AVCCom_SetOperand(&cmd, 0, 0xFF);
	AVCCom_SetOperand(&cmd, 1, 0x10);
	AVCCom_SetOperand(&cmd, 2, 0x00);
	AVCCom_SetOperand(&cmd, 3, 0x00);
	AVCCom_SetOperand(&cmd, 4, 0x00);
	AVCCom_SetOperand(&cmd, 5, 0x00);
	AVCCom_SetOperand(&cmd, 6, track >> 8);
	AVCCom_SetOperand(&cmd, 7, track & 0xFF);
	if (!AVCCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		goto error;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;

error:
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return FALSE;
}

/* Moves the pickup to a time (in milliseconds) inside a track (from 1). */
BOOL NetMDAMSByTrackHMSF(int fd, DWORD track, int ms)
{
	AVCCom cmd;
	AVCCom rsp;
	BYTE h;
	BYTE m;
	BYTE s;
	BYTE f;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_SEARCH, 12, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_SEARCH, 12, 0)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	track--;
	Time2HMSF(ms, &h, &m, &s, &f);
	AVCCom_SetOperand(&cmd, 0, 0xFF);
	AVCCom_SetOperand(&cmd, 1, 0x00);
	AVCCom_SetOperand(&cmd, 2, 0x00);
	AVCCom_SetOperand(&cmd, 3, 0x00);
	AVCCom_SetOperand(&cmd, 4, 0x00);
	AVCCom_SetOperand(&cmd, 5, 0x00);
	AVCCom_SetOperand(&cmd, 6, track >> 8);
	AVCCom_SetOperand(&cmd, 7, track & 0xFF);
	AVCCom_SetOperand(&cmd, 8, h);
	AVCCom_SetOperand(&cmd, 9, m);
	AVCCom_SetOperand(&cmd, 10, s);
	AVCCom_SetOperand(&cmd, 11, f);
	if (!AVCCom_Send(&cmd, fd)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/* Moves a track (from 1) to another place. */
BOOL NetMDMoveAudioTrack(int fd, DWORD from, DWORD to)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_MOVE, 13, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_MOVE, 13, 0)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	from--;
	to--;
	AVCCom_SetOperand(&cmd, 0, 0xFF);
	AVCCom_SetOperand(&cmd, 1, 0x00);
	AVCCom_SetOperand(&cmd, 2, 0x00);
	AVCCom_SetOperand(&cmd, 3, AVC_DS_ENTRY_BY_POSITION);
	AVCCom_SetOperand(&cmd, 4, NETMD_DESC_TRACKS >> 8);
	AVCCom_SetOperand(&cmd, 5, NETMD_DESC_TRACKS & 0xFF);
	AVCCom_SetOperand(&cmd, 6, from >> 8);
	AVCCom_SetOperand(&cmd, 7, from & 0xFF);
	AVCCom_SetOperand(&cmd, 8, AVC_DS_ENTRY_BY_POSITION);
	AVCCom_SetOperand(&cmd, 9, NETMD_DESC_TRACKS >> 8);
	AVCCom_SetOperand(&cmd, 10, NETMD_DESC_TRACKS & 0xFF);
	AVCCom_SetOperand(&cmd, 11, to >> 8);
	AVCCom_SetOperand(&cmd, 12, to & 0xFF);
	if (!AVCCom_Send(&cmd, fd)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/* Plays from the pickup, in the given mode. */
BOOL NetMDPlayAudio(int fd, BYTE mode)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_PLAY, 5, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_PLAY, 5, 0)) {
		goto error;
	}
	AVCCom_SetOperand(&cmd, 0, 0xFF);
	AVCCom_SetOperand(&cmd, 1, mode);
	AVCCom_SetOperand(&cmd, 2, 0x00);
	AVCCom_SetOperand(&cmd, 3, 0x00);
	AVCCom_SetOperand(&cmd, 4, 0x00);
	if (!AVCCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		goto error;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;

error:
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return FALSE;
}

/* Reads the position of the pickup: the track (from 1) and the time in it, in milliseconds. */
BOOL ReadCurrentPositionIndicatorInfoBlock(int fd, int *track, int *position)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_DESCRIPTOR, 25, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_READ_DESCRIPTOR, 25, 13)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	AVCCom_SetOperand(&cmd, 0, AVC_DS_DISC_SUBUNIT_STATUS);
	AVCCom_SetOperand(&cmd, 1, 0x01);
	AVCCom_SetOperand(&cmd, 2, 0x04);
	AVCCom_SetOperand(&cmd, 3, AVC_DS_INFO_BLOCK_BY_TYPE);
	AVCCom_SetOperand(&cmd, 4, 0x88);
	AVCCom_SetOperand(&cmd, 5, 0x02);
	AVCCom_SetOperand(&cmd, 6, 0x00);
	AVCCom_SetOperand(&cmd, 7, AVC_DS_INFO_BLOCK_BY_TYPE);
	AVCCom_SetOperand(&cmd, 8, 0x88);
	AVCCom_SetOperand(&cmd, 9, 0x05);
	AVCCom_SetOperand(&cmd, 10, 0x00);
	AVCCom_SetOperand(&cmd, 11, AVC_DS_INFO_BLOCK_BY_TYPE);
	AVCCom_SetOperand(&cmd, 12, 0x00);
	AVCCom_SetOperand(&cmd, 13, 0x03);
	AVCCom_SetOperand(&cmd, 14, 0x00);
	AVCCom_SetOperand(&cmd, 15, AVC_DS_INFO_BLOCK_BY_TYPE);
	AVCCom_SetOperand(&cmd, 16, AVC_INFO_POSITION_INDICATOR >> 8);
	AVCCom_SetOperand(&cmd, 17, AVC_INFO_POSITION_INDICATOR & 0xFF);
	AVCCom_SetOperand(&cmd, 18, 0x00);
	AVCCom_SetOperand(&cmd, 19, AVC_READ_RESULT_NONE);
	AVCCom_SetOperand(&cmd, 20, 0x00);
	AVCCom_SetOperand(&cmd, 21, 0x00);
	AVCCom_SetOperand(&cmd, 22, 0x00);
	AVCCom_SetOperand(&cmd, 23, 0x00);
	AVCCom_SetOperand(&cmd, 24, 0x00);
	if (!AVCCom_Send(&cmd, fd)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	/* NOTE: bug: the 1 is added to the low byte alone, so track 256 reads as 511. */
	*track = AVCCom_GetData(&rsp, 7) << 8 | AVCCom_GetData(&rsp, 8) + 1;
	*position = BCD(AVCCom_GetData(&rsp, 9)) * 3600000 + BCD(AVCCom_GetData(&rsp, 10)) * 60000
	    + BCD(AVCCom_GetData(&rsp, 11)) * 1000 + BCD(AVCCom_GetData(&rsp, 12)) * 12;
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/*
 * Turns the recorder on or off; when control is FALSE, only asks whether it would. Returns -2 when the recorder
 * does not know the command.
 */
int NetMDPower(int fd, BOOL on, BOOL control)
{
	AVCCom cmd;
	AVCCom rsp;
	BYTE ctype = control ? AVC_CONTROL : AVC_SPECIFIC_INQUIRY;

	if (!AVCCom_Init(&cmd, ctype, AVC_SUBUNIT_UNIT, AVC_POWER, 1, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, ctype, AVC_SUBUNIT_UNIT, AVC_POWER, 1, 0)) {
		goto error;
	}
	if (on) {
		AVCCom_SetOperand(&cmd, 0, AVC_POWER_ON);
	} else {
		AVCCom_SetOperand(&cmd, 0, AVC_POWER_OFF);
	}
	if (!AVCCom_Send(&cmd, fd) || !AVCCom_Recv(&rsp, fd)) {
error:
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	if (AVCCom_GetCTS(&rsp) == AVC_NOT_IMPLEMENTED) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return -2;
	}
	AVCCom_Free(&rsp);
	AVCCom_Free(&cmd);
	return TRUE;
}

/* Turns the recorder off when it is on, and on when it is off. */
BOOL NetMDPowerToggle(int fd)
{
	AVCCom cmd;
	AVCCom rsp;
	AVCCom ctl;

	if (!AVCCom_Init(&cmd, AVC_STATUS, AVC_SUBUNIT_UNIT, AVC_POWER, 1, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_STATUS, AVC_SUBUNIT_UNIT, AVC_POWER, 1, 0)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	AVCCom_SetOperand(&cmd, 0, AVC_POWER_STATUS);
	if (!AVCCom_Send(&cmd, fd)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	if (!AVCCom_Init(&ctl, AVC_CONTROL, AVC_SUBUNIT_UNIT, AVC_POWER, 1, 0)) {
		goto error;
	}
	if (AVCCom_GetOperand(&rsp, 0) == AVC_POWER_ON) {
		AVCCom_SetOperand(&ctl, 0, AVC_POWER_OFF);
	} else {
		AVCCom_SetOperand(&ctl, 0, AVC_POWER_ON);
	}
	if (!AVCCom_Send(&ctl, fd)) {
		goto error;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		goto error;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	AVCCom_Free(&ctl);
	return TRUE;

error:
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	AVCCom_Free(&ctl);
	return FALSE;
}

/* Ejects the disc; when control is FALSE, only asks whether it would. Returns -2 as NetMDPower does. */
int NetMDEject(int fd, BOOL control)
{
	AVCCom cmd;
	AVCCom rsp;
	BYTE ctype = control ? AVC_CONTROL : AVC_SPECIFIC_INQUIRY;

	if (!AVCCom_Init(&cmd, ctype, AVC_SUBUNIT_DISC, AVC_LOAD_MEDIUM, 3, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, ctype, AVC_SUBUNIT_DISC, AVC_LOAD_MEDIUM, 3, 0)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	AVCCom_SetOperand(&cmd, 0, 0xFF);
	AVCCom_SetOperand(&cmd, 1, AVC_EJECT);
	AVCCom_SetOperand(&cmd, 2, 0x00);
	if (!AVCCom_Send(&cmd, fd) || !AVCCom_Recv(&rsp, fd)) {
		AVCCom_Free(&rsp);
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (AVCCom_GetCTS(&rsp) == AVC_NOT_IMPLEMENTED) {
		AVCCom_Free(&rsp);
		AVCCom_Free(&cmd);
		return -2;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/* Erases a track (from 1). */
BOOL EraseAudioTrack(int fd, DWORD track)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_ERASE, 8, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_ERASE, 8, 0)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	track--;
	AVCCom_SetOperand(&cmd, 0, 0xFF);
	AVCCom_SetOperand(&cmd, 1, 0x01);
	AVCCom_SetOperand(&cmd, 2, 0x00);
	AVCCom_SetOperand(&cmd, 3, AVC_DS_ENTRY_BY_POSITION);
	AVCCom_SetOperand(&cmd, 4, NETMD_DESC_TRACKS >> 8);
	AVCCom_SetOperand(&cmd, 5, NETMD_DESC_TRACKS & 0xFF);
	AVCCom_SetOperand(&cmd, 6, track >> 8);
	AVCCom_SetOperand(&cmd, 7, track & 0xFF);
	if (!AVCCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		goto error;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;

error:
	AVCCom_Free(&rsp);
	AVCCom_Free(&cmd);
	return FALSE;
}

/* Erases the whole disc. */
BOOL NetMDAllDelete(int fd)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_ERASE, 3, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_ERASE, 3, 0)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	AVCCom_SetOperand(&cmd, 0, 0xFF);
	AVCCom_SetOperand(&cmd, 1, 0x00);
	AVCCom_SetOperand(&cmd, 2, 0x00);
	if (!AVCCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		goto error;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;

error:
	AVCCom_Free(&rsp);
	AVCCom_Free(&cmd);
	return FALSE;
}

/*
 * Enters the rehearsal mode on the part of a track between two times, in milliseconds (the track from 1); when
 * control is FALSE, only asks whether it would. Returns -2 as NetMDPower does.
 */
int NetMDEnterRehearsalModePart1(int fd, DWORD startTrack, int startMs, DWORD endTrack, int endMs, BYTE mode,
    BOOL control)
{
	AVCCom cmd;
	AVCCom rsp;
	BYTE startH;
	BYTE startM;
	BYTE startS;
	BYTE startF;
	BYTE endH;
	BYTE endM;
	BYTE endS;
	BYTE endF;
	BYTE ctype = control ? AVC_CONTROL : AVC_SPECIFIC_INQUIRY;

	if (!AVCCom_Init(&cmd, ctype, AVC_SUBUNIT_DISC, AVC_REHEARSAL, 19, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, ctype, AVC_SUBUNIT_DISC, AVC_REHEARSAL, 19, 0)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	Time2HMSF(startMs, &startH, &startM, &startS, &startF);
	Time2HMSF(endMs, &endH, &endM, &endS, &endF);
	startTrack--;
	endTrack--;
	AVCCom_SetOperand(&cmd, 0, 0xFF);
	AVCCom_SetOperand(&cmd, 1, mode);
	AVCCom_SetOperand(&cmd, 2, 0x00);
	AVCCom_SetOperand(&cmd, 3, 0x00);
	AVCCom_SetOperand(&cmd, 4, 0x00);
	AVCCom_SetOperand(&cmd, 5, 0x00);
	AVCCom_SetOperand(&cmd, 6, startTrack >> 8);
	AVCCom_SetOperand(&cmd, 7, startTrack & 0xFF);
	AVCCom_SetOperand(&cmd, 8, startH);
	AVCCom_SetOperand(&cmd, 9, startM);
	AVCCom_SetOperand(&cmd, 10, startS);
	AVCCom_SetOperand(&cmd, 11, startF);
	AVCCom_SetOperand(&cmd, 12, 0x00);
	AVCCom_SetOperand(&cmd, 13, endTrack >> 8);
	AVCCom_SetOperand(&cmd, 14, endTrack & 0xFF);
	AVCCom_SetOperand(&cmd, 15, endH);
	AVCCom_SetOperand(&cmd, 16, endM);
	AVCCom_SetOperand(&cmd, 17, endS);
	AVCCom_SetOperand(&cmd, 18, endF);
	if (!AVCCom_Send(&cmd, fd) || !AVCCom_Recv(&rsp, fd)) {
		AVCCom_Free(&rsp);
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (AVCCom_GetCTS(&rsp) == AVC_NOT_IMPLEMENTED) {
		AVCCom_Free(&rsp);
		AVCCom_Free(&cmd);
		return -2;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/*
 * Enters the rehearsal mode on two parts of tracks, as NetMDEnterRehearsalModePart1 does on one.
 * NOTE: bug: only the first part is sent; the operands of the second stay zero.
 */
int NetMDEnterRehearsalModePart2(int fd, DWORD startTrack, int startMs, DWORD endTrack, int endMs, DWORD startTrack2,
    int startMs2, DWORD endTrack2, int endMs2, BYTE mode, BOOL control)
{
	AVCCom cmd;
	AVCCom rsp;
	BYTE startH;
	BYTE startM;
	BYTE startS;
	BYTE startF;
	BYTE endH;
	BYTE endM;
	BYTE endS;
	BYTE endF;
	BYTE ctype = control ? AVC_CONTROL : AVC_SPECIFIC_INQUIRY;

	if (!AVCCom_Init(&cmd, ctype, AVC_SUBUNIT_DISC, AVC_REHEARSAL, 33, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, ctype, AVC_SUBUNIT_DISC, AVC_REHEARSAL, 33, 0)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	Time2HMSF(startMs, &startH, &startM, &startS, &startF);
	Time2HMSF(endMs, &endH, &endM, &endS, &endF);
	startTrack--;
	endTrack--;
	AVCCom_SetOperand(&cmd, 0, 0xFF);
	AVCCom_SetOperand(&cmd, 1, mode);
	AVCCom_SetOperand(&cmd, 2, 0x00);
	AVCCom_SetOperand(&cmd, 3, 0x00);
	AVCCom_SetOperand(&cmd, 4, 0x00);
	AVCCom_SetOperand(&cmd, 5, 0x00);
	AVCCom_SetOperand(&cmd, 6, startTrack >> 8);
	AVCCom_SetOperand(&cmd, 7, startTrack & 0xFF);
	AVCCom_SetOperand(&cmd, 8, startH);
	AVCCom_SetOperand(&cmd, 9, startM);
	AVCCom_SetOperand(&cmd, 10, startS);
	AVCCom_SetOperand(&cmd, 11, startF);
	AVCCom_SetOperand(&cmd, 12, 0x00);
	AVCCom_SetOperand(&cmd, 13, endTrack >> 8);
	AVCCom_SetOperand(&cmd, 14, endTrack & 0xFF);
	AVCCom_SetOperand(&cmd, 15, endH);
	AVCCom_SetOperand(&cmd, 16, endM);
	AVCCom_SetOperand(&cmd, 17, endS);
	AVCCom_SetOperand(&cmd, 18, endF);
	if (!AVCCom_Send(&cmd, fd) || !AVCCom_Recv(&rsp, fd)) {
		AVCCom_Free(&rsp);
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (AVCCom_GetCTS(&rsp) == AVC_NOT_IMPLEMENTED) {
		AVCCom_Free(&rsp);
		AVCCom_Free(&cmd);
		return -2;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/*
 * Divides a track (from 1) in two at a time, in milliseconds; when control is FALSE, only asks whether it would.
 * Returns -2 as NetMDPower does.
 */
int NetMDDivideAudioTrack(int fd, DWORD track, int ms, BOOL control)
{
	AVCCom cmd;
	AVCCom rsp;
	BYTE h;
	BYTE m;
	BYTE s;
	BYTE f;
	BYTE ctype = control ? AVC_CONTROL : AVC_SPECIFIC_INQUIRY;

	if (!AVCCom_Init(&cmd, ctype, AVC_SUBUNIT_DISC, AVC_DIVIDE, 13, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, ctype, AVC_SUBUNIT_DISC, AVC_DIVIDE, 13, 0)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	track--;
	Time2HMSF(ms, &h, &m, &s, &f);
	AVCCom_SetOperand(&cmd, 0, 0xFF);
	AVCCom_SetOperand(&cmd, 1, 0x00);
	AVCCom_SetOperand(&cmd, 2, 0x00);
	AVCCom_SetOperand(&cmd, 3, AVC_DS_ENTRY_BY_POSITION);
	AVCCom_SetOperand(&cmd, 4, NETMD_DESC_TRACKS >> 8);
	AVCCom_SetOperand(&cmd, 5, NETMD_DESC_TRACKS & 0xFF);
	AVCCom_SetOperand(&cmd, 6, track >> 8);
	AVCCom_SetOperand(&cmd, 7, track & 0xFF);
	AVCCom_SetOperand(&cmd, 8, 0x00);
	AVCCom_SetOperand(&cmd, 9, h);
	AVCCom_SetOperand(&cmd, 10, m);
	AVCCom_SetOperand(&cmd, 11, s);
	AVCCom_SetOperand(&cmd, 12, f);
	if (!AVCCom_Send(&cmd, fd) || !AVCCom_Recv(&rsp, fd)) {
		AVCCom_Free(&rsp);
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (AVCCom_GetCTS(&rsp) == AVC_NOT_IMPLEMENTED) {
		AVCCom_Free(&rsp);
		AVCCom_Free(&cmd);
		return -2;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/*
 * Combines two tracks (from 1) into one; when control is FALSE, only asks whether it would. Returns -2 as
 * NetMDPower does.
 */
int NetMDCombineAudioTrack(int fd, DWORD first, DWORD second, BOOL control)
{
	AVCCom cmd;
	AVCCom rsp;
	BYTE ctype = control ? AVC_CONTROL : AVC_SPECIFIC_INQUIRY;

	if (!AVCCom_Init(&cmd, ctype, AVC_SUBUNIT_DISC, AVC_COMBINE, 13, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, ctype, AVC_SUBUNIT_DISC, AVC_COMBINE, 13, 0)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	first--;
	second--;
	AVCCom_SetOperand(&cmd, 0, 0xFF);
	AVCCom_SetOperand(&cmd, 1, 0x00);
	AVCCom_SetOperand(&cmd, 2, 0x00);
	AVCCom_SetOperand(&cmd, 3, AVC_DS_ENTRY_BY_POSITION);
	AVCCom_SetOperand(&cmd, 4, NETMD_DESC_TRACKS >> 8);
	AVCCom_SetOperand(&cmd, 5, NETMD_DESC_TRACKS & 0xFF);
	AVCCom_SetOperand(&cmd, 6, first >> 8);
	AVCCom_SetOperand(&cmd, 7, first & 0xFF);
	AVCCom_SetOperand(&cmd, 8, AVC_DS_ENTRY_BY_POSITION);
	AVCCom_SetOperand(&cmd, 9, NETMD_DESC_TRACKS >> 8);
	AVCCom_SetOperand(&cmd, 10, NETMD_DESC_TRACKS & 0xFF);
	AVCCom_SetOperand(&cmd, 11, second >> 8);
	AVCCom_SetOperand(&cmd, 12, second & 0xFF);
	if (!AVCCom_Send(&cmd, fd) || !AVCCom_Recv(&rsp, fd)) {
		AVCCom_Free(&rsp);
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (AVCCom_GetCTS(&rsp) == AVC_NOT_IMPLEMENTED) {
		AVCCom_Free(&rsp);
		AVCCom_Free(&cmd);
		return -2;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/*
 * Starts recording a new track in the given mode, and returns its number (from 1) in track; when control is FALSE,
 * only asks whether it would. Returns -2 as NetMDPower does.
 */
int NetMDRecordNewTrack(int fd, BYTE mode, int *track, BOOL control)
{
	AVCCom cmd;
	AVCCom rsp;
	BYTE ctype = control ? AVC_CONTROL : AVC_SPECIFIC_INQUIRY;

	if (!AVCCom_Init(&cmd, ctype, AVC_SUBUNIT_DISC, AVC_RECORD, 7, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, ctype, AVC_SUBUNIT_DISC, AVC_RECORD, 7, 0)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	AVCCom_SetOperand(&cmd, 0, 0xFF);
	AVCCom_SetOperand(&cmd, 1, mode);
	AVCCom_SetOperand(&cmd, 2, 0x00);
	AVCCom_SetOperand(&cmd, 3, 0x01);
	AVCCom_SetOperand(&cmd, 4, 0x00);
	AVCCom_SetOperand(&cmd, 5, 0xFF);
	AVCCom_SetOperand(&cmd, 6, 0xFF);
	if (!AVCCom_Send(&cmd, fd) || !AVCCom_Recv(&rsp, fd)) {
		AVCCom_Free(&rsp);
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (AVCCom_GetCTS(&rsp) == AVC_NOT_IMPLEMENTED) {
		AVCCom_Free(&rsp);
		AVCCom_Free(&cmd);
		return -2;
	}
	*track = ((AVCCom_GetOperand(&rsp, 5) << 8) | AVCCom_GetOperand(&rsp, 6)) + 1;
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/* Stops playing, or recording when record is nonzero. */
BOOL Stop(int fd, BYTE record)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_STOP, 5, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_STOP, 5, 0)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	AVCCom_SetOperand(&cmd, 0, 0xFF);
	AVCCom_SetOperand(&cmd, 1, 0x00);
	AVCCom_SetOperand(&cmd, 2, 0x00);
	AVCCom_SetOperand(&cmd, 3, record);
	AVCCom_SetOperand(&cmd, 4, 0x00);
	if (!AVCCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		goto error;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;

error:
	AVCCom_Free(&rsp);
	AVCCom_Free(&cmd);
	return FALSE;
}

/* Associates a plug of the disc subunit with the list of the audio tracks. */
BOOL AssociatePlugWithAudioChildContentList(int fd, BYTE plug)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_ASSOCIATE, 8, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, AVC_ASSOCIATE, 8, 0)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	AVCCom_SetOperand(&cmd, 0, 0xFF);
	AVCCom_SetOperand(&cmd, 1, 0x01);
	AVCCom_SetOperand(&cmd, 2, 0x00);
	AVCCom_SetOperand(&cmd, 3, plug);
	AVCCom_SetOperand(&cmd, 4, 0x00);
	AVCCom_SetOperand(&cmd, 5, AVC_DS_LIST_BY_ID);
	AVCCom_SetOperand(&cmd, 6, NETMD_DESC_TRACKS >> 8);
	AVCCom_SetOperand(&cmd, 7, NETMD_DESC_TRACKS & 0xFF);
	if (!AVCCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		goto error;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;

error:
	AVCCom_Free(&rsp);
	AVCCom_Free(&cmd);
	return FALSE;
}

/* Configures a source plug of the disc subunit; when control is FALSE, only asks whether it would. */
BOOL NetMDConfigureSourcePlug(int fd, BYTE plug, BYTE format, BOOL control)
{
	AVCCom cmd;
	AVCCom rsp;
	BYTE ctype = control ? AVC_CONTROL : AVC_SPECIFIC_INQUIRY;

	if (!AVCCom_Init(&cmd, ctype, AVC_SUBUNIT_DISC, AVC_CONFIGURE, 10, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, ctype, AVC_SUBUNIT_DISC, AVC_CONFIGURE, 10, 0)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	AVCCom_SetOperand(&cmd, 0, 0xFF);
	AVCCom_SetOperand(&cmd, 1, 0x01);
	AVCCom_SetOperand(&cmd, 2, 0x00);
	AVCCom_SetOperand(&cmd, 3, 0x00);
	AVCCom_SetOperand(&cmd, 4, 0x00);
	AVCCom_SetOperand(&cmd, 5, 0x88);
	AVCCom_SetOperand(&cmd, 6, 0x08);
	AVCCom_SetOperand(&cmd, 7, plug);
	AVCCom_SetOperand(&cmd, 8, format);
	AVCCom_SetOperand(&cmd, 9, 0x00);
	if (!AVCCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		goto error;
	}
	if (AVCCom_GetCTS(&rsp) == AVC_NOT_IMPLEMENTED) {
		goto error;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;

error:
	AVCCom_Free(&rsp);
	AVCCom_Free(&cmd);
	return FALSE;
}

/*
 * Configures the destination plug of the disc subunit for a recording of the given codec, channels and bitrate;
 * when control is FALSE, only asks whether it would. Returns -2 as NetMDPower does.
 */
int NetMDConfigureDestinationPlug(int fd, char *codec, int channels, int bitrate, int size, BOOL control)
{
	AVCCom cmd;
	AVCCom rsp;
	BYTE ctype = control ? AVC_CONTROL : AVC_SPECIFIC_INQUIRY;

	if (!AVCCom_Init(&cmd, ctype, AVC_SUBUNIT_DISC, AVC_CONFIGURE, 15, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, ctype, AVC_SUBUNIT_DISC, AVC_CONFIGURE, 15, 0)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	AVCCom_SetOperand(&cmd, 0, 0xFF);
	AVCCom_SetOperand(&cmd, 1, 0x01);
	AVCCom_SetOperand(&cmd, 2, 0x00);
	AVCCom_SetOperand(&cmd, 3, 0x01);
	AVCCom_SetOperand(&cmd, 4, 0x00);
	AVCCom_SetOperand(&cmd, 5, 0x88);
	AVCCom_SetOperand(&cmd, 6, 0x07);
	AVCCom_SetOperand(&cmd, 7, 0x80);
	AVCCom_SetOperand(&cmd, 8, 0xE0);
	AVCCom_SetOperand(&cmd, 9, 0x01);
	AVCCom_SetOperand(&cmd, 10, 0x10);
	if (strcmp("AT3", codec) == 0) {
		if (bitrate == 132000) {
			AVCCom_SetOperand(&cmd, 11, NETMD_FORMAT_LP2);
		} else {
			AVCCom_SetOperand(&cmd, 11, NETMD_FORMAT_LP4);
		}
	} else {
		AVCCom_SetOperand(&cmd, 11, NETMD_FORMAT_SP);
	}
	if (channels == 1) {
		AVCCom_SetOperand(&cmd, 12, 0x01);
	} else {
		AVCCom_SetOperand(&cmd, 12, 0x00);
	}
	AVCCom_SetOperand(&cmd, 13, size >> 8);
	AVCCom_SetOperand(&cmd, 14, size & 0xFF);
	if (!AVCCom_Send(&cmd, fd) || !AVCCom_Recv(&rsp, fd)) {
		AVCCom_Free(&rsp);
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (AVCCom_GetCTS(&rsp) == AVC_NOT_IMPLEMENTED) {
		AVCCom_Free(&rsp);
		AVCCom_Free(&cmd);
		return -2;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;
}

/* Connects an external plug of the unit to a destination plug of the disc subunit. */
BOOL ConnectExternalPlugAndDestinationPlug(int fd, BYTE plug)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_UNIT, AVC_CONNECT, 5, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_UNIT, AVC_CONNECT, 5, 0)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	AVCCom_SetOperand(&cmd, 0, 0xFF);
	AVCCom_SetOperand(&cmd, 1, AVC_SUBUNIT_UNIT);
	AVCCom_SetOperand(&cmd, 2, plug);
	AVCCom_SetOperand(&cmd, 3, AVC_SUBUNIT_DISC);
	AVCCom_SetOperand(&cmd, 4, 0x00);
	if (!AVCCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		goto error;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;

error:
	AVCCom_Free(&rsp);
	AVCCom_Free(&cmd);
	return FALSE;
}

/* Reserves the recorder for this host, with the given priority, or releases it with priority 0. */
BOOL NetMDExclusiveLogIn(int fd, BYTE priority)
{
	AVCCom cmd;
	AVCCom rsp;
	int i;

	if (!AVCCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_UNIT, AVC_RESERVE, 13, 0)) {
		AVCCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_UNIT, AVC_RESERVE, 13, 0)) {
		AVCCom_Free(&cmd);
		AVCCom_Free(&rsp);
		return FALSE;
	}
	/* The priority, then 12 bytes of reservation text. */
	AVCCom_SetOperand(&cmd, 0, priority);
	for (i = 1; i < 13; i++) {
		AVCCom_SetOperand(&cmd, i, 0xFF);
	}
	if (!AVCCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCCom_Recv(&rsp, fd)) {
		goto error;
	}
	AVCCom_Free(&cmd);
	AVCCom_Free(&rsp);
	return TRUE;

error:
	AVCCom_Free(&rsp);
	AVCCom_Free(&cmd);
	return FALSE;
}

/* The commands of the vendor-dependent frames of a check-out. */
#define NETMD_VDC_AUTHENTICATION_START 0x80
#define NETMD_VDC_AUTHENTICATION_END 0x81
#define NETMD_VDC_GET_LEAF_ID 0x11
#define NETMD_VDC_SEND_LOCAL_EKB 0x12
#define NETMD_VDC_SESSION_START 0x20
#define NETMD_VDC_SESSION_END 0x21
#define NETMD_VDC_SEND_CONTENTS_KEY 0x22
#define NETMD_VDC_GET_HASH_ID 0x23
#define NETMD_VDC_RECORD_OBJECT 0x28
#define NETMD_VDC_STATUS 0x29
#define NETMD_VDC_TERMINATE 0x2A
#define NETMD_VDC_CHECK_IN 0x40
#define NETMD_VDC_SET_OPERATING_RANGE 0x42
#define NETMD_VDC_CHECK_OUT 0x48

/* The IDs the recorder answers with. */
#define NETMD_LEAF_ID_SIZE 8
#define NETMD_HASH_ID_SIZE 8

/* Sends an authentication command, which has no operands of its own. */
BOOL NetMDAuthentication(int fd, BYTE command)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCVDCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, command, 1, 0)) {
		AVCVDCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCVDCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, command, 1, 0)) {
		AVCVDCom_Free(&cmd);
		AVCVDCom_Free(&rsp);
		return FALSE;
	}
	AVCVDCom_SetVdcOperand(&cmd, 0, AVC_VDC_STATUS_NONE);
	if (!AVCVDCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCVDCom_Recv(&rsp, fd, TRUE)) {
		goto error;
	}
	AVCVDCom_Free(&cmd);
	AVCVDCom_Free(&rsp);
	return TRUE;

error:
	AVCVDCom_Free(&rsp);
	AVCVDCom_Free(&cmd);
	return FALSE;
}

BOOL NetMDAuthenticationStart(int fd)
{
	return NetMDAuthentication(fd, NETMD_VDC_AUTHENTICATION_START);
}

BOOL NetMDAuthenticationEnd(int fd)
{
	return NetMDAuthentication(fd, NETMD_VDC_AUTHENTICATION_END);
}

/* Reads the leaf ID of the recorder, whose size goes to size. */
BOOL NetMDMGRGetLeafID(int fd, BYTE *leaf, BYTE *size)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCVDCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_GET_LEAF_ID, 1, 0)) {
		AVCVDCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCVDCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_GET_LEAF_ID, 1, NETMD_LEAF_ID_SIZE)) {
		AVCVDCom_Free(&cmd);
		AVCVDCom_Free(&rsp);
		return FALSE;
	}
	AVCVDCom_SetVdcOperand(&cmd, 0, AVC_VDC_STATUS_NONE);
	if (!AVCVDCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCVDCom_Recv(&rsp, fd, TRUE)) {
		goto error;
	}
	*size = NETMD_LEAF_ID_SIZE;
	memcpy(leaf, AVCVDCom_GetDataAdd(&rsp, 0), NETMD_LEAF_ID_SIZE);
	AVCVDCom_Free(&cmd);
	AVCVDCom_Free(&rsp);
	return TRUE;

error:
	AVCVDCom_Free(&rsp);
	AVCVDCom_Free(&cmd);
	return FALSE;
}

/* The most EKB data a frame of SEND LOCAL EKB carries. */
#define NETMD_EKB_FRAME_MAX 416

/* Sends the local EKB of the host, in two frames when it is longer than NETMD_EKB_FRAME_MAX bytes. */
BOOL NetMDMGRSendLocalEKB(int fd, BYTE *ekb, WORD size)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCVDCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_SEND_LOCAL_EKB, 7, 0)) {
		AVCVDCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCVDCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_SEND_LOCAL_EKB, 7, 0)) {
		AVCVDCom_Free(&cmd);
		AVCVDCom_Free(&rsp);
		return FALSE;
	}
	if (size > NETMD_EKB_FRAME_MAX) {
		if (!AVCVDCom_SetDtNum(&cmd, NETMD_EKB_FRAME_MAX)) {
			AVCVDCom_Free(&cmd);
			AVCVDCom_Free(&rsp);
			return FALSE;
		}
	} else {
		if (!AVCVDCom_SetDtNum(&cmd, size)) {
			AVCVDCom_Free(&cmd);
			AVCVDCom_Free(&rsp);
			return FALSE;
		}
	}
	AVCVDCom_SetVdcOperand(&cmd, 0, AVC_VDC_STATUS_NONE);
	if (size > NETMD_EKB_FRAME_MAX) {
		AVCVDCom_SetVdcOperand(&cmd, 1, NETMD_EKB_FRAME_MAX >> 8);
		AVCVDCom_SetVdcOperand(&cmd, 2, NETMD_EKB_FRAME_MAX & 0xFF);
		memcpy(AVCVDCom_GetDataAdd(&cmd, 0), ekb, NETMD_EKB_FRAME_MAX);
	} else {
		AVCVDCom_SetVdcOperand(&cmd, 1, size >> 8);
		AVCVDCom_SetVdcOperand(&cmd, 2, size & 0xFF);
		memcpy(AVCVDCom_GetDataAdd(&cmd, 0), ekb, size);
	}
	AVCVDCom_SetVdcOperand(&cmd, 3, 0x00);
	AVCVDCom_SetVdcOperand(&cmd, 4, 0x00);
	AVCVDCom_SetVdcOperand(&cmd, 5, size >> 8);
	AVCVDCom_SetVdcOperand(&cmd, 6, size & 0xFF);
	if (!AVCVDCom_Send(&cmd, fd)) {
		AVCVDCom_Free(&rsp);
		AVCVDCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCVDCom_Recv(&rsp, fd, TRUE)) {
		AVCVDCom_Free(&rsp);
		AVCVDCom_Free(&cmd);
		return FALSE;
	}
	if (size > NETMD_EKB_FRAME_MAX) {
		if (!AVCVDCom_SetDtNum(&cmd, size - NETMD_EKB_FRAME_MAX)) {
			AVCVDCom_Free(&rsp);
			AVCVDCom_Free(&cmd);
			return FALSE;
		}
		AVCVDCom_SetVdcOperand(&cmd, 1, (size - NETMD_EKB_FRAME_MAX) >> 8);
		AVCVDCom_SetVdcOperand(&cmd, 2, (size - NETMD_EKB_FRAME_MAX) & 0xFF);
		AVCVDCom_SetVdcOperand(&cmd, 3, NETMD_EKB_FRAME_MAX >> 8);
		AVCVDCom_SetVdcOperand(&cmd, 4, NETMD_EKB_FRAME_MAX & 0xFF);
		memcpy(AVCVDCom_GetDataAdd(&cmd, 0), ekb + NETMD_EKB_FRAME_MAX, size - NETMD_EKB_FRAME_MAX);
		if (!AVCVDCom_Send(&cmd, fd)) {
			AVCVDCom_Free(&rsp);
			AVCVDCom_Free(&cmd);
			return FALSE;
		}
		if (!AVCVDCom_Recv(&rsp, fd, TRUE)) {
			AVCVDCom_Free(&rsp);
			AVCVDCom_Free(&cmd);
			return FALSE;
		}
	}
	AVCVDCom_Free(&cmd);
	AVCVDCom_Free(&rsp);
	return TRUE;
}

/* Starts the session of a check-out: sends 8 bytes and reads back 8 into response. */
BOOL NetMDSessionStart(int fd, BYTE *data, BYTE *response, BYTE kind, BYTE version)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCVDCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_SESSION_START, 4, 8)) {
		AVCVDCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCVDCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_SESSION_START, 4, 8)) {
		AVCVDCom_Free(&cmd);
		AVCVDCom_Free(&rsp);
		return FALSE;
	}
	AVCVDCom_SetVdcOperand(&cmd, 0, AVC_VDC_STATUS_NONE);
	AVCVDCom_SetVdcOperand(&cmd, 1, kind);
	AVCVDCom_SetVdcOperand(&cmd, 2, version);
	AVCVDCom_SetVdcOperand(&cmd, 3, 0x00);
	memcpy(AVCVDCom_GetDataAdd(&cmd, 0), data, 8);
	if (!AVCVDCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCVDCom_Recv(&rsp, fd, TRUE)) {
		goto error;
	}
	memcpy(response, AVCVDCom_GetDataAdd(&rsp, 0), 8);
	AVCVDCom_Free(&cmd);
	AVCVDCom_Free(&rsp);
	return TRUE;

error:
	AVCVDCom_Free(&rsp);
	AVCVDCom_Free(&cmd);
	return FALSE;
}

/* Ends the session of a check-out. */
BOOL NetMDSessionEnd(int fd, BYTE kind, BYTE version)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCVDCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_SESSION_END, 4, 0)) {
		AVCVDCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCVDCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_SESSION_END, 4, 0)) {
		AVCVDCom_Free(&cmd);
		AVCVDCom_Free(&rsp);
		return FALSE;
	}
	AVCVDCom_SetVdcOperand(&cmd, 0, AVC_VDC_STATUS_NONE);
	AVCVDCom_SetVdcOperand(&cmd, 1, kind);
	AVCVDCom_SetVdcOperand(&cmd, 2, version);
	AVCVDCom_SetVdcOperand(&cmd, 3, 0x00);
	if (!AVCVDCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCVDCom_Recv(&rsp, fd, TRUE)) {
		goto error;
	}
	AVCVDCom_Free(&cmd);
	AVCVDCom_Free(&rsp);
	return TRUE;

error:
	AVCVDCom_Free(&rsp);
	AVCVDCom_Free(&cmd);
	return FALSE;
}

/* Sends the 32-byte contents key of the track to check out. */
BOOL NetMDSendContentsKey(int fd, BYTE *key, BYTE kind)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCVDCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_SEND_CONTENTS_KEY, 3, 32)) {
		AVCVDCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCVDCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_SEND_CONTENTS_KEY, 3, 0)) {
		AVCVDCom_Free(&cmd);
		AVCVDCom_Free(&rsp);
		return FALSE;
	}
	AVCVDCom_SetVdcOperand(&cmd, 0, AVC_VDC_STATUS_NONE);
	AVCVDCom_SetVdcOperand(&cmd, 1, kind);
	AVCVDCom_SetVdcOperand(&cmd, 2, 0x00);
	memcpy(AVCVDCom_GetDataAdd(&cmd, 0), key, 32);
	if (!AVCVDCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCVDCom_Recv(&rsp, fd, TRUE)) {
		goto error;
	}
	AVCVDCom_Free(&cmd);
	AVCVDCom_Free(&rsp);
	return TRUE;

error:
	AVCVDCom_Free(&rsp);
	AVCVDCom_Free(&cmd);
	return FALSE;
}

/* How a track of RECORD OBJECT is sent to the recorder, and the frames it is sent in. */
#define NETMD_WIRE_PCM 0x00 /* 2048-byte frames */
#define NETMD_WIRE_ATRAC3_105 0x90 /* 152-byte frames */
#define NETMD_WIRE_ATRAC3_132 0x94 /* 192-byte frames */
#define NETMD_WIRE_ATRAC3_66 0xA8 /* 96-byte frames */

/* How a track of RECORD OBJECT is stored on the disc. */
#define NETMD_DISC_LP4 0
#define NETMD_DISC_LP2 2
#define NETMD_DISC_SP_MONO 4
#define NETMD_DISC_SP_STEREO 6

/*
 * Announces the track to record, of size bytes in the given format, and returns the status byte of the response;
 * the recorder answers it later, with NetMDRecordObjectResponse.
 */
BOOL NetMDRecordObject(int fd, DWORD size, DWORD id, DWORD format, BYTE *status)
{
	AVCCom cmd;
	AVCCom rsp;
	BYTE wireFormat;
	BYTE discFormat;
	DWORD frames;
	BOOL result;

	if (!AVCVDCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_RECORD_OBJECT, 19, 0)) {
		AVCVDCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCVDCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_RECORD_OBJECT, 19, 0)) {
		AVCVDCom_Free(&cmd);
		AVCVDCom_Free(&rsp);
		return FALSE;
	}
	switch (format) {
	case 0x000:
		wireFormat = NETMD_WIRE_PCM;
		discFormat = NETMD_DISC_SP_STEREO;
		frames = size / 2048;
		break;
	case 0x001:
		wireFormat = NETMD_WIRE_PCM;
		discFormat = NETMD_DISC_SP_MONO;
		frames = size / 2048;
		break;
	case NETMD_RECORD_ATRAC3_132:
		wireFormat = NETMD_WIRE_ATRAC3_132;
		discFormat = NETMD_DISC_LP2;
		frames = size / 192;
		break;
	case NETMD_RECORD_ATRAC3_105:
		wireFormat = NETMD_WIRE_ATRAC3_105;
		discFormat = NETMD_DISC_LP2;
		frames = size / 152;
		break;
	case NETMD_RECORD_ATRAC3_66:
		wireFormat = NETMD_WIRE_ATRAC3_66;
		discFormat = NETMD_DISC_LP4;
		frames = size / 96;
		break;
	case 0x200:
		wireFormat = 0x40;
		discFormat = NETMD_DISC_SP_STEREO;
		frames = size / 212;
		break;
	default:
		wireFormat = 0x20;
		discFormat = NETMD_DISC_SP_MONO;
		frames = size / 2048;
		break;
	}
	AVCVDCom_SetVdcOperand(&cmd, 0, AVC_VDC_STATUS_NONE);
	AVCVDCom_SetVdcOperand(&cmd, 1, 0x00);
	AVCVDCom_SetVdcOperand(&cmd, 2, 0x01);
	AVCVDCom_SetVdcOperand(&cmd, 3, 0x00);
	AVCVDCom_SetVdcOperand(&cmd, 4, NETMD_DESC_TRACKS >> 8);
	AVCVDCom_SetVdcOperand(&cmd, 5, NETMD_DESC_TRACKS & 0xFF);
	AVCVDCom_SetVdcOperand(&cmd, 6, 0xFF);
	AVCVDCom_SetVdcOperand(&cmd, 7, 0xFF);
	AVCVDCom_SetVdcOperand(&cmd, 8, 0x00);
	AVCVDCom_SetVdcOperand(&cmd, 9, wireFormat);
	AVCVDCom_SetVdcOperand(&cmd, 10, discFormat);
	AVCVDCom_SetVdcOperand(&cmd, 11, frames >> 24);
	AVCVDCom_SetVdcOperand(&cmd, 12, frames >> 16);
	AVCVDCom_SetVdcOperand(&cmd, 13, frames >> 8);
	AVCVDCom_SetVdcOperand(&cmd, 14, frames);
	AVCVDCom_SetVdcOperand(&cmd, 15, id >> 24);
	AVCVDCom_SetVdcOperand(&cmd, 16, id >> 16);
	AVCVDCom_SetVdcOperand(&cmd, 17, id >> 8);
	AVCVDCom_SetVdcOperand(&cmd, 18, id);
	if (!AVCVDCom_Send(&cmd, fd)) {
		AVCVDCom_Free(&rsp);
		AVCVDCom_Free(&cmd);
		return FALSE;
	}
	result = AVCVDCom_Recv(&rsp, fd, FALSE);
	*status = AVCVDCom_GetVdcOperand(&rsp, 0);
	AVCVDCom_Free(&cmd);
	AVCVDCom_Free(&rsp);
	return result;
}

/* The track the recorder gave the last recorded object, from NetMDRecordObjectResponse. */
static BYTE TrackNo;

/* Waits for the response to NetMDRecordObject: the track it was recorded as, and 32 bytes into response. */
BOOL NetMDRecordObjectResponse(int fd, BYTE *response)
{
	AVCCom rsp;

	if (!AVCVDCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_RECORD_OBJECT, 19, 32)) {
		AVCVDCom_Free(&rsp);
		return FALSE;
	}
	if (!AVCVDCom_Recv(&rsp, fd, TRUE)) {
		AVCVDCom_Free(&rsp);
		return FALSE;
	}
	TrackNo = (AVCVDCom_GetVdcOperand(&rsp, 6) << 8) | AVCVDCom_GetVdcOperand(&rsp, 7);
	memcpy(response, AVCVDCom_GetDataAdd(&rsp, 0), 32);
	AVCVDCom_Free(&rsp);
	return TRUE;
}

/* Checks out the track just recorded, with the 8 bytes of its ID. */
BOOL NetMDCheckOut(int fd, BYTE *id)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCVDCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_CHECK_OUT, 6, 8)) {
		AVCVDCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCVDCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_CHECK_OUT, 6, 0)) {
		AVCVDCom_Free(&cmd);
		AVCVDCom_Free(&rsp);
		return FALSE;
	}
	AVCVDCom_SetVdcOperand(&cmd, 0, AVC_VDC_STATUS_NONE);
	AVCVDCom_SetVdcOperand(&cmd, 1, 0x00);
	AVCVDCom_SetVdcOperand(&cmd, 2, NETMD_DESC_TRACKS >> 8);
	AVCVDCom_SetVdcOperand(&cmd, 3, NETMD_DESC_TRACKS & 0xFF);
	AVCVDCom_SetVdcOperand(&cmd, 4, 0x00);
	AVCVDCom_SetVdcOperand(&cmd, 5, TrackNo);
	memcpy(AVCVDCom_GetDataAdd(&cmd, 0), id, 8);
	if (!AVCVDCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCVDCom_Recv(&rsp, fd, TRUE)) {
		goto error;
	}
	AVCVDCom_Free(&cmd);
	AVCVDCom_Free(&rsp);
	return TRUE;

error:
	AVCVDCom_Free(&rsp);
	AVCVDCom_Free(&cmd);
	return FALSE;
}

/* Reads the hash ID of a track (from 1). */
BOOL NetMDGetHashID(int fd, DWORD track, BYTE *hash)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCVDCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_GET_HASH_ID, 5, 0)) {
		AVCVDCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCVDCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_GET_HASH_ID, 5, NETMD_HASH_ID_SIZE)) {
		AVCVDCom_Free(&cmd);
		AVCVDCom_Free(&rsp);
		return FALSE;
	}
	track--;
	AVCVDCom_SetVdcOperand(&cmd, 0, AVC_VDC_STATUS_NONE);
	AVCVDCom_SetVdcOperand(&cmd, 1, NETMD_DESC_TRACKS >> 8);
	AVCVDCom_SetVdcOperand(&cmd, 2, NETMD_DESC_TRACKS & 0xFF);
	AVCVDCom_SetVdcOperand(&cmd, 3, track >> 8);
	AVCVDCom_SetVdcOperand(&cmd, 4, track & 0xFF);
	if (!AVCVDCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCVDCom_Recv(&rsp, fd, TRUE)) {
		goto error;
	}
	memcpy(hash, AVCVDCom_GetDataAdd(&rsp, 0), NETMD_HASH_ID_SIZE);
	AVCVDCom_Free(&cmd);
	AVCVDCom_Free(&rsp);
	return TRUE;

error:
	AVCVDCom_Free(&rsp);
	AVCVDCom_Free(&cmd);
	return FALSE;
}

/* Checks in a track (from 1); hash, when not NULL, receives the hash ID the recorder answers with. */
BOOL NetMDCheckIn(int fd, DWORD track, BYTE *hash, BYTE mode)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCVDCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_CHECK_IN, 6, 0)) {
		AVCVDCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCVDCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_CHECK_IN, 6, NETMD_HASH_ID_SIZE)) {
		AVCVDCom_Free(&cmd);
		AVCVDCom_Free(&rsp);
		return FALSE;
	}
	track--;
	AVCVDCom_SetVdcOperand(&cmd, 0, AVC_VDC_STATUS_NONE);
	AVCVDCom_SetVdcOperand(&cmd, 1, mode);
	AVCVDCom_SetVdcOperand(&cmd, 2, NETMD_DESC_TRACKS >> 8);
	AVCVDCom_SetVdcOperand(&cmd, 3, NETMD_DESC_TRACKS & 0xFF);
	AVCVDCom_SetVdcOperand(&cmd, 4, track >> 8);
	AVCVDCom_SetVdcOperand(&cmd, 5, track & 0xFF);
	if (!AVCVDCom_Send(&cmd, fd) || !AVCVDCom_Recv(&rsp, fd, TRUE)) {
		AVCVDCom_Free(&rsp);
		AVCVDCom_Free(&cmd);
		return FALSE;
	}
	if (hash != NULL) {
		memcpy(hash, AVCVDCom_GetDataAdd(&rsp, 0), NETMD_HASH_ID_SIZE);
	}
	AVCVDCom_Free(&cmd);
	AVCVDCom_Free(&rsp);
	return TRUE;
}

/* Reads the status of the secure session: two bytes and four more. */
BOOL NetMDStatus(int fd, BYTE *status, BYTE *mode, BYTE *data)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCVDCom_Init(&cmd, AVC_STATUS, AVC_SUBUNIT_DISC, NETMD_VDC_STATUS, 6, 0)) {
		AVCVDCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCVDCom_Init(&rsp, AVC_STATUS, AVC_SUBUNIT_DISC, NETMD_VDC_STATUS, 6, 0)) {
		AVCVDCom_Free(&cmd);
		AVCVDCom_Free(&rsp);
		return FALSE;
	}
	AVCVDCom_SetVdcOperand(&cmd, 0, AVC_VDC_STATUS_NONE);
	AVCVDCom_SetVdcOperand(&cmd, 1, 0x00);
	AVCVDCom_SetVdcOperand(&cmd, 2, 0x00);
	AVCVDCom_SetVdcOperand(&cmd, 3, 0x00);
	AVCVDCom_SetVdcOperand(&cmd, 4, 0x00);
	AVCVDCom_SetVdcOperand(&cmd, 5, 0x00);
	if (!AVCVDCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCVDCom_Recv(&rsp, fd, TRUE)) {
		goto error;
	}
	*status = AVCVDCom_GetVdcOperand(&rsp, 0);
	*mode = AVCVDCom_GetVdcOperand(&rsp, 1);
	data[0] = AVCVDCom_GetVdcOperand(&rsp, 2);
	data[1] = AVCVDCom_GetVdcOperand(&rsp, 3);
	data[2] = AVCVDCom_GetVdcOperand(&rsp, 4);
	data[3] = AVCVDCom_GetVdcOperand(&rsp, 5);
	AVCVDCom_Free(&cmd);
	AVCVDCom_Free(&rsp);
	return TRUE;

error:
	AVCVDCom_Free(&rsp);
	AVCVDCom_Free(&cmd);
	return FALSE;
}

/* Ends the secure session, and lets the other commands through again. */
BOOL NetMDTerminate(int fd, BYTE mode)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCVDCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_TERMINATE, 2, 0)) {
		AVCVDCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCVDCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_TERMINATE, 2, 0)) {
		AVCVDCom_Free(&cmd);
		AVCVDCom_Free(&rsp);
		return FALSE;
	}
	AVCVDCom_SetVdcOperand(&cmd, 0, AVC_VDC_STATUS_NONE);
	AVCVDCom_SetVdcOperand(&cmd, 1, mode);
	SetBusy(FALSE);
	if (!AVCVDCom_Send(&cmd, fd)) {
		goto error;
	}
	if (!AVCVDCom_Recv(&rsp, fd, TRUE)) {
		goto error;
	}
	AVCVDCom_Free(&cmd);
	AVCVDCom_Free(&rsp);
	return TRUE;

error:
	AVCVDCom_Free(&rsp);
	AVCVDCom_Free(&cmd);
	return FALSE;
}

/* Sets the range of tracks (from 1) the secure session works on. */
BOOL NetMDSetOperatingRange(int fd, DWORD first, DWORD last, DWORD track)
{
	AVCCom cmd;
	AVCCom rsp;

	if (!AVCVDCom_Init(&cmd, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_SET_OPERATING_RANGE, 10, 0)) {
		AVCVDCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCVDCom_Init(&rsp, AVC_CONTROL, AVC_SUBUNIT_DISC, NETMD_VDC_SET_OPERATING_RANGE, 10, 0)) {
		AVCVDCom_Free(&cmd);
		AVCVDCom_Free(&rsp);
		return FALSE;
	}
	AVCVDCom_SetOperand(&cmd, 6, 0x02);
	first--;
	last--;
	track--;
	AVCVDCom_SetVdcOperand(&cmd, 0, AVC_VDC_STATUS_NONE);
	AVCVDCom_SetVdcOperand(&cmd, 1, 0x00);
	AVCVDCom_SetVdcOperand(&cmd, 2, NETMD_DESC_TRACKS >> 8);
	AVCVDCom_SetVdcOperand(&cmd, 3, NETMD_DESC_TRACKS & 0xFF);
	AVCVDCom_SetVdcOperand(&cmd, 4, first >> 8);
	AVCVDCom_SetVdcOperand(&cmd, 5, first & 0xFF);
	AVCVDCom_SetVdcOperand(&cmd, 6, last >> 8);
	AVCVDCom_SetVdcOperand(&cmd, 7, last & 0xFF);
	AVCVDCom_SetVdcOperand(&cmd, 8, track >> 8);
	AVCVDCom_SetVdcOperand(&cmd, 9, track & 0xFF);
	if (!AVCVDCom_Send(&cmd, fd)) {
		AVCVDCom_Free(&rsp);
		AVCVDCom_Free(&cmd);
		return FALSE;
	}
	if (!AVCVDCom_Recv(&rsp, fd, TRUE)) {
		AVCVDCom_Free(&rsp);
		AVCVDCom_Free(&cmd);
		return FALSE;
	}
	AVCVDCom_Free(&cmd);
	AVCVDCom_Free(&rsp);
	return TRUE;
}

/* The bulk data of a check-out, sent to the recorder in blocks of SEND_BUF_SIZE bytes. */
#define SEND_BUF_SIZE 0x4000
BYTE SendBuf[SEND_BUF_SIZE] __attribute__((aligned(64)));
DWORD BufPtr = 0;

/*
 * Queues size bytes of the track for the recorder, sending each block as it fills; a size of 0 sends what is left,
 * a negative size drops it. Returns size, or -2 to -4 on failure.
 */
int NetMDSendData(int fd, BYTE *data, int size)
{
	int rest;
	BYTE *p;

	if (size < 0) {
		BufPtr = 0;
		return -1;
	}
	if (size > 0) {
		if (data == NULL) {
			return -2;
		}
		rest = size;
		p = data;
		while (BufPtr + rest >= SEND_BUF_SIZE) {
			memcpy(SendBuf + BufPtr, p, SEND_BUF_SIZE - BufPtr);
			if (!SonyUsbDataSend(fd, SendBuf, SEND_BUF_SIZE)) {
				BufPtr = 0;
				return -3;
			}
			rest -= SEND_BUF_SIZE - BufPtr;
			p += SEND_BUF_SIZE - BufPtr;
			BufPtr = 0;
		}
		memcpy(SendBuf + BufPtr, p, rest);
		BufPtr += rest;
	} else if (BufPtr != 0) {
		if (!SonyUsbDataSend(fd, SendBuf, BufPtr)) {
			BufPtr = 0;
			return -4;
		}
		BufPtr = 0;
	}
	return size;
}

/*
 * The big-endian 32-bit word at p. NOTE: bug: p is not in parentheses, so for p = data + i * 4 the first byte is
 * *data + i * 4.
 */
#define BYTES_TO_DWORD(p) ((*p << 24) + (*(p + 1) << 16) + (*(p + 2) << 8) | *(p + 3))

/*
 * Runs one step of a check-out or check-in: data and size are what the command sends, recv_data and recv_size
 * the room for what it reads back.
 */
BOOL NetMDSendRecv(int fd, DWORD command, BYTE *data, DWORD size, BYTE *recv_data, DWORD recv_size)
{
	BYTE length;
	BOOL result;
	int count;
	int i;

	switch (command) {
	case NETMD_AUTHENTICATION_START:
		return NetMDAuthenticationStart(fd);
	case NETMD_GET_LEAF_ID:
		result = NetMDMGRGetLeafID(fd, recv_data, &length);
		if (length != (BYTE)recv_size) {
			result = FALSE;
		}
		return result;
	case NETMD_SEND_LOCAL_EKB:
		return NetMDMGRSendLocalEKB(fd, data, size);
	case NETMD_SESSION_START:
		return NetMDSessionStart(fd, data, recv_data, data[8], data[9]);
	case NETMD_SEND_CONTENTS_KEY:
		return NetMDSendContentsKey(fd, data, data[32]);
	case NETMD_RECORD_OBJECT:
		if (recv_size == 0 || recv_data == NULL) {
			return FALSE;
		}
		return NetMDRecordObject(fd, BYTES_TO_DWORD(&data[0]), BYTES_TO_DWORD(&data[4]),
		    BYTES_TO_DWORD(&data[8]), recv_data);
	case NETMD_RECORD_OBJECT_RESPONSE:
		if (recv_size < 32 || recv_data == NULL) {
			return FALSE;
		}
		return NetMDRecordObjectResponse(fd, recv_data);
	case NETMD_SEND_CONTENTS_DATA:
		if (NetMDSendData(fd, data, size) < 0) {
			return FALSE;
		}
		return TRUE;
	case NETMD_CHECK_OUT:
		return NetMDCheckOut(fd, data);
	case NETMD_SESSION_END:
		return NetMDSessionEnd(fd, data[0], data[1]);
	case NETMD_AUTHENTICATION_END:
		return NetMDAuthenticationEnd(fd);
	case NETMD_MULTI_CHECK_IN:
		count = size / 4;
		for (i = 0; i < count; i++) {
			if (!NetMDCheckIn(fd, BYTES_TO_DWORD(data + i * 4), recv_data + i * NETMD_HASH_ID_SIZE, 0)) {
				return FALSE;
			}
		}
		return TRUE;
	case NETMD_CHECK_IN:
		if (recv_size < NETMD_HASH_ID_SIZE || recv_data == NULL) {
			return FALSE;
		}
		return NetMDCheckIn(fd, 0xFFFF, recv_data, 1);
	case NETMD_STATUS:
		if (recv_size < 6 || recv_data == NULL) {
			return FALSE;
		}
		return NetMDStatus(fd, recv_data, recv_data + 1, recv_data + 2);
	}
	return FALSE;
}
