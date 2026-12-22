/*
 * Runtime types and functions of the snacc ASN.1 library the usage rights are decoded with.
 */
#ifndef SNACC_H
#define SNACC_H

/* The C library headers of the snacc runtime (its asn-config.h and snacc.h). */
#include <stdio.h>
#include <setjmp.h>
#include <math.h>
#include <stdlib.h>

typedef void (*Asn1ErrorHandler)(char *str, int severity);

struct NibbleBuf {
	/* 0x00 */ char *start;
	/* 0x04 */ char *end;
	/* 0x08 */ char *curr;
	/* 0x0C */ struct NibbleBuf *next;
} /* size = 0x10 */;

typedef struct NibbleBuf NibbleBuf;

struct NibbleMem {
	/* 0x00 */ NibbleBuf *firstNibbleBuf;
	/* 0x04 */ NibbleBuf *currNibbleBuf;
	/* 0x08 */ long unsigned int incrementSize;
} /* size = 0xC */;

typedef struct NibbleMem NibbleMem;

struct ExpBuf {
	/* 0x00 */ char *dataStart;
	/* 0x04 */ char *dataEnd;
	/* 0x08 */ char *curr;
	/* 0x0C */ struct ExpBuf *next;
	/* 0x10 */ struct ExpBuf *prev;
	/* 0x14 */ char *blkStart;
	/* 0x18 */ char *blkEnd;
	/* 0x1C */ int readError;
	/* 0x20 */ int writeError;
} /* size = 0x24 */;

typedef struct ExpBuf ExpBuf;

typedef long unsigned int AsnLen;

typedef unsigned int AsnTag;

typedef enum {
	ANY_CLASS = -2,
	NULL_CLASS = -1,
	UNIV = 0,
	APPL = 64,
	CNTX = 128,
	PRIV = 192,
} BER_CLASS;

typedef enum {
	ANY_FORM = -2,
	NULL_FORM = -1,
	PRIM = 0,
	CONS = 32,
} BER_FORM;

typedef enum {
	NO_TAG_CODE = 0,
	BOOLEAN_TAG_CODE = 1,
	INTEGER_TAG_CODE = 2,
	BITSTRING_TAG_CODE = 3,
	OCTETSTRING_TAG_CODE = 4,
	NULLTYPE_TAG_CODE = 5,
	OID_TAG_CODE = 6,
	OD_TAG_CODE = 7,
	EXTERNAL_TAG_CODE = 8,
	REAL_TAG_CODE = 9,
	ENUM_TAG_CODE = 10,
	SEQ_TAG_CODE = 16,
	SET_TAG_CODE = 17,
	NUMERICSTRING_TAG_CODE = 18,
	PRINTABLESTRING_TAG_CODE = 19,
	TELETEXSTRING_TAG_CODE = 20,
	VIDEOTEXSTRING_TAG_CODE = 21,
	IA5STRING_TAG_CODE = 22,
	UTCTIME_TAG_CODE = 23,
	GENERALIZEDTIME_TAG_CODE = 24,
	GRAPHICSTRING_TAG_CODE = 25,
	VISIBLESTRING_TAG_CODE = 26,
	GENERALSTRING_TAG_CODE = 27,
} BER_UNIV_CODE;

typedef unsigned char AsnBool;

typedef int AsnInt;

typedef unsigned int UAsnInt;

typedef AsnInt AsnEnum;

typedef double AsnReal;

struct AsnOcts {
	/* 0x00 */ long unsigned int octetLen;
	/* 0x04 */ char *octs;
} /* size = 0x8 */;

typedef struct AsnOcts AsnOcts;

struct AsnBits {
	/* 0x00 */ int bitLen;
	/* 0x04 */ char *bits;
} /* size = 0x8 */;

typedef struct AsnBits AsnBits;

typedef AsnOcts AsnOid;

struct OID {
	/* 0x00 */ struct OID *next;
	/* 0x04 */ long int arcNum;
} /* size = 0x8 */;

typedef struct OID OID;

typedef char AsnNull;

typedef void *Table[256];

typedef unsigned int Hash;

struct HashSlot {
	/* 0x00 */ int leaf;
	/* 0x04 */ Hash hash;
	/* 0x08 */ void *value;
	/* 0x0C */ Table *table;
} /* size = 0x10 */;

typedef struct HashSlot HashSlot;

typedef AsnLen (*EncodeFcn)(ExpBuf **b, void *value);

typedef void (*DecodeFcn)(ExpBuf **b, void *value, AsnLen *bytesDecoded, jmp_buf env);

typedef void (*FreeFcn)(void *v);

typedef void (*PrintFcn)(FILE *f, void *v, unsigned short indent);

struct AnyInfo {
	/* 0x00 */ int anyId;
	/* 0x04 */ AsnOid oid;
	/* 0x0C */ AsnInt intId;
	/* 0x10 */ unsigned int size;
	/* 0x14 */ EncodeFcn Encode;
	/* 0x18 */ DecodeFcn Decode;
	/* 0x1C */ FreeFcn Free;
	/* 0x20 */ PrintFcn Print;
} /* size = 0x24 */;

typedef struct AnyInfo AnyInfo;

struct AsnAny {
	/* 0x00 */ AnyInfo *ai;
	/* 0x04 */ void *value;
} /* size = 0x8 */;

typedef struct AsnAny AsnAny;

typedef AsnAny AsnAnyDefinedBy;

struct AsnListNode {
	/* 0x00 */ struct AsnListNode *prev;
	/* 0x04 */ struct AsnListNode *next;
	/* 0x08 */ void *data;
} /* size = 0xC */;

typedef struct AsnListNode AsnListNode;

struct AsnList {
	/* 0x00 */ AsnListNode *first;
	/* 0x04 */ AsnListNode *last;
	/* 0x08 */ AsnListNode *curr;
	/* 0x0C */ int count;
	/* 0x10 */ int dataSize;
} /* size = 0x14 */;

typedef struct AsnList AsnList;

typedef AsnOcts ObjectDescriptor;

typedef AsnOcts NumericString;

typedef AsnOcts PrintableString;

typedef AsnOcts TeletexString;

typedef AsnOcts T61String;

typedef AsnOcts VideotexString;

typedef AsnOcts IA5String;

typedef AsnOcts GraphicString;

typedef AsnOcts VisibleString;

typedef AsnOcts ISO646String;

typedef AsnOcts GeneralString;

typedef AsnOcts UTCTime;

typedef AsnOcts GeneralizedTime;

enum EXTERNALChoiceChoiceId {
	EXTERNALCHOICE_SINGLE_ASN1_TYPE = 0,
	EXTERNALCHOICE_OCTET_ALIGNED = 1,
	EXTERNALCHOICE_ARBITRARY = 2,
};

union EXTERNALChoiceChoiceUnion {
	/* 0x00 */ AsnOcts *single_ASN1_type;
	/* 0x00 */ AsnOcts *octet_aligned;
	/* 0x00 */ AsnBits *arbitrary;
} /* size = 0x4 */;

struct EXTERNALChoice {
	/* 0x00 */ enum EXTERNALChoiceChoiceId choiceId;
	/* 0x04 */ union EXTERNALChoiceChoiceUnion a;
} /* size = 0x8 */;

typedef struct EXTERNALChoice EXTERNALChoice;

struct EXTERNAL {
	/* 0x00 */ AsnOid direct_reference;
	/* 0x08 */ AsnInt *indirect_reference;
	/* 0x0C */ ObjectDescriptor data_value_descriptor;
	/* 0x14 */ struct EXTERNALChoice *encoding;
} /* size = 0x18 */;

typedef struct EXTERNAL EXTERNAL;

/* The elements of the list al in order, each in elmt in turn (asn-list.h). */
#define FOR_EACH_LIST_ELMT(elmt, al) \
	if (!(al))                   \
		;                    \
	else                         \
		for ((al)->curr = (al)->first; (al)->curr && ((elmt) = (void *)(al)->curr->data); (al)->curr = (al)->curr->next)

/* The same, last element first. */
#define FOR_EACH_LIST_ELMT_RVS(elmt, al) \
	if (!(al))                       \
		;                        \
	else                             \
		for ((al)->curr = (al)->last; (al)->curr && ((elmt) = (void *)(al)->curr->data); (al)->curr = (al)->curr->prev)

#define FIRST_LIST_NODE(al) ((al)->first)
#define LAST_LIST_ELMT(al) ((al)->last->data)

/* Configuration of the generated code (asn-config.h): the decoded values live in the nibble memory. */
#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

#define NOT_NULL(ptr) ((ptr) != NULL)
#define ASNBITS_PRESENT(abits) ((abits)->bits != NULL)

#define Asn1Alloc(size) NibbleAlloc(size)
#define Asn1Free(ptr) /* empty */
#define CheckAsn1Alloc(ptr, env) \
	if ((ptr) == NULL)       \
	longjmp(env, -27)

/* Lengths (asn-len.h): only definite lengths are encoded, INDEFINITE_LEN is what BDecLen() returns for "0x80". */
#define INDEFINITE_LEN ~0L
#define BEncConsLen(b, len) BEncDefLen(b, len)
/* Writes a length known to be below 128; unlike BEncDefLen() it does not return the octet it writes. */
#define BEncDefLenTo127(b, len) ExpBufPutByteRvs(b, (unsigned char)len)

#define BDEC_2ND_EOC_OCTET(b, bytesDecoded, env)                                \
	{                                                                       \
		if ((ExpBufGetByte(b) != 0) || (*(b))->readError) {             \
			Asn1Error("ERROR - second octet of EOC not zero\n");   \
			longjmp(env, -28);                                      \
		}                                                               \
		(*bytesDecoded)++;                                              \
	}

/*
 * Tags (asn-tag.h): MAKE_TAG_ID() is a tag as BDecTag() returns it, the identifier octets from the top of the word
 * (only codes below 31 here); BEncTag1() writes the identifier octet and evaluates to its length.
 */
#define MAKE_TAG_ID(cl, fm, cd) ((((AsnTag)(cl)) << 24) | (((AsnTag)(fm)) << 24) | (((AsnTag)(cd)) << 24))
#define EOC_TAG_ID 0
#define BEncTag1(b, class, form, code) \
	1;                             \
	ExpBufPutByteRvs(b, (class) | (form) | (code))

/*
 * Library types implemented by other library types (asn-oid.h, asn-int.h, asn-bool.h, asn-enum.h, asn-any.h,
 * asn-useful.h).
 */
#define BEncAsnOidContent BEncAsnOctsContent
#define FreeAsnOid FreeAsnOcts
#define FreeAsnInt(v)
#define FreeAsnBool(v)

#define BEncAsnEnumContent BEncAsnIntContent
#define BDecAsnEnumContent BDecAsnIntContent
#define PrintAsnEnum PrintAsnInt
#define FreeAsnEnum FreeAsnInt

#define BEncAsnAnyDefinedBy BEncAsnAny
#define BDecAsnAnyDefinedBy BDecAsnAny
#define PrintAsnAnyDefinedBy PrintAsnAny
#define FreeAsnAnyDefinedBy FreeAsnAny

#define BEncPrintableStringContent BEncAsnOctsContent
#define BDecPrintableStringContent BDecAsnOctsContent
#define PrintPrintableString PrintAsnOcts
#define FreePrintableString FreeAsnOcts

#define BEncUTCTimeContent BEncAsnOctsContent
#define BDecUTCTimeContent BDecAsnOctsContent
#define PrintUTCTime PrintAsnOcts
#define FreeUTCTime FreeAsnOcts

#define BEncGeneralizedTimeContent BEncAsnOctsContent
#define BDecGeneralizedTimeContent BDecAsnOctsContent
#define PrintGeneralizedTime PrintAsnOcts
#define FreeGeneralizedTime FreeAsnOcts

/* The snacc runtime (its ebuf library). */

/* ebuf/asn-len.c */
AsnLen BEncDefLen(ExpBuf **b, AsnLen len);
AsnLen BDecLen(ExpBuf **b, AsnLen *bytesDecoded, jmp_buf env);
void BDecEoc(ExpBuf **b, AsnLen *bytesDecoded, jmp_buf env);

/* ebuf/asn-tag.c */
AsnTag BDecTag(ExpBuf **b, AsnLen *bytesDecoded, jmp_buf env);

/* ebuf/asn-int.c */
AsnLen BEncAsnIntContent(ExpBuf **b, AsnInt *data);
void BDecAsnIntContent(ExpBuf **b, AsnTag tag, AsnLen elmtLen, AsnInt *result, AsnLen *bytesDecoded, jmp_buf env);
void PrintAsnInt(FILE *f, AsnInt *v, unsigned short indent);

/* ebuf/asn-bool.c */
AsnLen BEncAsnBoolContent(ExpBuf **b, AsnBool *data);
void BDecAsnBoolContent(ExpBuf **b, AsnTag tag, AsnLen len, AsnBool *result, AsnLen *bytesDecoded, jmp_buf env);
void PrintAsnBool(FILE *f, AsnBool *b, unsigned short indent);

/* ebuf/asn-bits.c */
AsnLen BEncAsnBitsContent(ExpBuf **b, AsnBits *bits);
void BDecAsnBitsContent(ExpBuf **b, AsnTag tagId, AsnLen len, AsnBits *result, AsnLen *bytesDecoded, jmp_buf env);
void FreeAsnBits(AsnBits *v);
void PrintAsnBits(FILE *f, AsnBits *b, unsigned short indent);

/* ebuf/asn-octs.c */
AsnLen BEncAsnOctsContent(ExpBuf **b, AsnOcts *octs);
void BDecAsnOctsContent(ExpBuf **b, AsnTag tagId, AsnLen len, AsnOcts *result, AsnLen *bytesDecoded, jmp_buf env);
void FreeAsnOcts(AsnOcts *o);
void PrintAsnOcts(FILE *f, AsnOcts *o, unsigned short indent);

/* ebuf/asn-oid.c */
void BDecAsnOidContent(ExpBuf **b, AsnTag tag, AsnLen len, AsnOid *result, AsnLen *bytesDecoded, jmp_buf env);
void PrintAsnOid(FILE *f, AsnOid *b, unsigned short indent);

/* ebuf/asn-null.c */
AsnLen BEncAsnNull(ExpBuf **b, AsnNull *data);
void BDecAsnNull(ExpBuf **b, AsnNull *result, AsnLen *bytesDecoded, jmp_buf env);
void PrintAsnNull(FILE *f, AsnNull *b, unsigned short indent);

/* ebuf/asn-list.c */
AsnList *AsnListNew(int dataSize);
void *AsnListAppend(AsnList *list);

/* ebuf/nibble-alloc.c */
extern NibbleMem *nmG;
void InitNibbleMem(unsigned long initialSize, unsigned long incrementSize);
void ShutdownNibbleMem(void);
void *NibbleAlloc(unsigned long size);

/* ebuf/print.c */
extern unsigned short int stdIndentG;
void Indent(FILE *f, unsigned short i);
void Asn1Error(char *str);

/* ebuf/asn-any.c */
void SetAnyTypeByOid(AsnAny *v, AsnOid *id);
void InstallAnyByOid(int anyId, AsnOid *oid, unsigned int size, EncodeFcn encode, DecodeFcn decode, FreeFcn free,
    PrintFcn print);
void FreeAsnAny(AsnAny *v);
AsnLen BEncAsnAny(ExpBuf **b, AsnAny *v);
void BDecAsnAny(ExpBuf **b, AsnAny *result, AsnLen *bytesDecoded, jmp_buf env);
void PrintAsnAny(FILE *f, AsnAny *v, unsigned short indent);

/* ebuf/exp-buf.c */
extern int expBufDataBlkSizeG;
void ExpBufInstallDataInBuf(ExpBuf *buf, char *data, unsigned long len);
unsigned char ExpBufGetByte(ExpBuf **b);
unsigned char ExpBufPeekByte(ExpBuf **b);
void ExpBufPutByteRvs(ExpBuf **b, unsigned char byte);

#endif /* SNACC_H */
