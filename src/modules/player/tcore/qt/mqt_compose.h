/*
 * The atom tree of the QT library's composer: each atom of an MQT file in an atom package, with its place in the tree
 * and the functions that read, show, size, write and free it.
 */
#ifndef MQT_COMPOSE_H
#define MQT_COMPOSE_H

#include <sys/types.h>

#include "mqtparse_api.h"

/* The kinds of atom package. */
#define MQT_APACK_CONTAINER 1
#define MQT_APACK_LEAF 2
#define MQT_APACK_UNKNOWN 3

/* The functions mqtSelectExecFunc applies to an atom package. */
#define MQT_EXEC_PRINT 0
#define MQT_EXEC_ABSTRACT 1
#define MQT_EXEC_SHOW 2
#define MQT_EXEC_CALC_SIZE 3
#define MQT_EXEC_WRITE 4
#define MQT_EXEC_DELETE 5

/* The orders in which mqtApplyFuncToTree visits a container and its children. */
#define MQT_ORDER_PRE 0
#define MQT_ORDER_POST 1

typedef struct _MqtAtomPackage {
	/* 0x00 */ u_int32_t kind; /* MQT_APACK_* */
	/* 0x04 */ u_int32_t nchil; /* children still to be visited */
	/* 0x08 */ u_int64_t offset; /* of the atom in the file */
	/* 0x10 */ u_int32_t level; /* depth in the tree, 0 for the root */
	/* 0x14 */ struct _MqtAtomPackage *parent;
	/* 0x18 */ MqtBaseAtom *atom;
	/* 0x1C */ u_int32_t n_ent;
	/* 0x20 */ struct _MqtAtomPackage **ent; /* the children */
	/* 0x24 */ mqt_ret_t (*print)(struct _MqtAtomPackage *ap);
	/* 0x28 */ mqt_ret_t (*abstract)(int fd, u_int64_t offset, void *atom);
	/* 0x2C */ void (*show)(void *atom);
	/* 0x30 */ void (*calc_size)(struct _MqtAtomPackage *ap);
	/* 0x34 */ mqt_ret_t (*write)(int fd, u_char **buf_p, void *atom);
	/* 0x38 */ void (*del)(void *atom);
} /* size = 0x40 */ MqtAtomPackage;

/* The arguments of the functions of mqtSelectExecFunc. */
typedef struct _MqtExecArgs {
	/* 0x00 */ int fd;
	/* 0x04 */ u_char *buf;
	/* 0x08 */ u_int64_t offset;
} /* size = 0x10 */ MqtExecArgs;

u_int32_t mqtCountBrosAtom(MqtAtomPackage *parent, u_int32_t type);
mqt_ret_t mqtChangePositionInParent(MqtAtomPackage *start, char *path, u_int32_t type_a, u_int32_t index_a,
    u_int32_t type_b, u_int32_t index_b);
mqt_ret_t mqtRemoveContainerAtomPackageFromTree(MqtAtomPackage *parent, u_int32_t type, u_int32_t index);
mqt_ret_t mqtRemoveLeafAtomPackageFromTree(MqtAtomPackage *parent, u_int32_t type, u_int32_t index);
mqt_ret_t mqtAddAtomPackageToTree(MqtAtomPackage *parent, MqtAtomPackage *ap);
mqt_ret_t mqtFindAtomPackageByTypeAndParent(MqtAtomPackage *parent, u_int32_t type, u_int32_t index,
    MqtAtomPackage **found, u_int32_t *pos);
mqt_ret_t mqtFindAtomPackageByPath(MqtAtomPackage *start, char *path, MqtAtomPackage **found);
mqt_ret_t mqtSelectExecFunc(MqtAtomPackage *ap, MqtExecArgs *args, int func);
mqt_ret_t mqtApplyFuncToTree(MqtAtomPackage *root, MqtExecArgs *args, int func, int order);
MqtAtomPackage *mqtNewOpaqueAtomPackage(u_int32_t type, MqtAtomPackage *parent);
MqtAtomPackage *mqtNewAtomPackage(u_int32_t type, MqtAtomPackage *parent);
void mqtDelAtomPackage(MqtAtomPackage *ap);
mqt_ret_t mqtFSetupMqtTree(int fd, MqtAtomPackage **root_p);
MqtSampleDescriptionTable *mqtGetSampleDescriptionTable(MqtSampleDescriptionAtom *stsd, u_int32_t format,
    u_int32_t index);
MqtSampleDescriptionExt *mqtGetSampleDescriptionExt(MqtSampleDescriptionTable *sd, u_int32_t type, u_int32_t index);
mqt_ret_t mqtGetPridAt3LevelCode(u_int32_t bitrate, u_int32_t *code);

#endif /* MQT_COMPOSE_H */
