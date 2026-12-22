/*
 * The atom tree of the QT library's composer: atom packages built for each atom type, read from an MQT file
 * (mqtFSetupMqtTree), found by type or path, moved, added and removed, and walked with one of their functions.
 */
#include <sys/types.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "mqt_compose.h"
#include "mqt_parse.h"
#include "mqtinf_c.h"
#include "common/mqt_common.h"

/* The depth of the stack of mqtFSetupMqtTree. */
#define MQT_STACK_SIZE 128

static mqt_ret_t debugPrintAPack(MqtAtomPackage *ap)
{
	u_int32_t i;

	for (i = 0; i < ap->level; i++) {
		printf("    ");
	}
	printf("type:");
	MQT_PRINT_TYPE(ap->atom->type);
	printf(" size:%ld ", ap->atom->size);
	printf("offset:%ld ", (u_int32_t)ap->offset);
	printf("level:%d ", ap->level);
	printf("nchil:%d ", ap->nchil);
	if (ap->kind == MQT_APACK_CONTAINER) {
		printf("container\n");
	} else if (ap->kind == MQT_APACK_LEAF) {
		printf("leaf\n");
	} else {
		printf("unknown\n");
	}
	fflush(stdout);
	return MQT_RET_OK;
}

static int apush(MqtAtomPackage *ap, MqtAtomPackage ***top, MqtAtomPackage **end)
{
	if (*top >= end) {
		dmsg("stack overflow!!\n");
		return -1;
	}
	**top = ap;
	(*top)++;
	return 0;
}

static MqtAtomPackage *apop(MqtAtomPackage ***top, MqtAtomPackage **bottom)
{
	MqtAtomPackage *ap;

	if (bottom < *top) {
		ap = *--(*top);
	} else {
		dmsg("stack underflow!!\n");
		ap = NULL;
	}
	return ap;
}

u_int32_t mqtCountBrosAtom(MqtAtomPackage *parent, u_int32_t type)
{
	u_int32_t i;
	u_int32_t n = 0;

	for (i = 0; i < parent->n_ent; i++) {
		if (parent->ent[i]->atom->type == type) {
			n++;
		}
	}
	return n;
}

/* Swaps two children of the package at path. */
mqt_ret_t mqtChangePositionInParent(MqtAtomPackage *start, char *path, u_int32_t type_a, u_int32_t index_a,
    u_int32_t type_b, u_int32_t index_b)
{
	MqtAtomPackage *parent;
	MqtAtomPackage *ap_a;
	u_int32_t pos_a;
	MqtAtomPackage *ap_b;
	u_int32_t pos_b;
	mqt_ret_t ret;

	if (start == NULL || path == NULL) {
		dmsg("mqtChangePositionInParent():marformed input.\n");
		return MQT_RET_MALFORMED_INPUT;
	}
	ret = mqtFindAtomPackageByPath(start, path, &parent);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtFindAtomPackageByTypeAndParent(parent, type_a, index_a, &ap_a, &pos_a);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ret = mqtFindAtomPackageByTypeAndParent(parent, type_b, index_b, &ap_b, &pos_b);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if (type_a == MQT_TYPE_TRAK && type_b == MQT_TYPE_TRAK) {
		dmsg("mqtChangePositionInParent():not supported!\n");
		return MQT_RET_NOT_SUPPORTED;
	}
	parent->ent[pos_a] = ap_b;
	parent->ent[pos_b] = ap_a;
	return MQT_RET_OK;
}

mqt_ret_t mqtRemoveContainerAtomPackageFromTree(MqtAtomPackage *parent, u_int32_t type, u_int32_t index)
{
	MqtAtomPackage *ap;
	u_int32_t pos;
	MqtAtomPackage **ent;
	mqt_ret_t ret;

	if (type == MQT_TYPE_TRAK) {
		dmsg("mqtRemoceContainerAtomPackageFromTree():not supported!\n");
		return MQT_RET_NOT_SUPPORTED;
	}
	if (parent != NULL && parent->kind != MQT_APACK_CONTAINER) {
		dmsg("mqtRemoveContainerAtomPackageFromTree():parent must be a container atom package!\n");
		return MQT_RET_MALFORMED_INPUT;
	}
	if (parent->n_ent == 0) {
		dmsg("mqtRemoveContainerAtomPackageFromTree():parent->n_ent is 0\n");
		return MQT_RET_MALFORMED_INPUT;
	}
	ret = mqtFindAtomPackageByTypeAndParent(parent, type, index, &ap, &pos);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if (ap->kind != MQT_APACK_CONTAINER) {
		dmsg("mqtRemoveContainerAtomPackageFromTree():removed atom package must be container.!\n");
		return MQT_RET_MALFORMED_INPUT;
	}
	if (pos < parent->n_ent - 1) {
		memmove(&parent->ent[pos], &parent->ent[pos + 1], (parent->n_ent - pos - 1) * sizeof(MqtAtomPackage *));
	}
	ent = parent->ent;
	parent->n_ent--;
	parent->ent = realloc(ent, parent->n_ent * sizeof(MqtAtomPackage *));
	if (parent->ent == NULL) {
		free(ent);
		return MQT_RET_MALLOC_FAILED;
	}
	return MQT_RET_OK;
}

mqt_ret_t mqtRemoveLeafAtomPackageFromTree(MqtAtomPackage *parent, u_int32_t type, u_int32_t index)
{
	MqtAtomPackage *ap;
	u_int32_t pos;
	MqtAtomPackage **ent;
	mqt_ret_t ret;

	if (parent != NULL && parent->kind != MQT_APACK_CONTAINER) {
		dmsg("mqtRemoveLeafAtomPackageFromTree():parent must be a container atom package!\n");
		return MQT_RET_MALFORMED_INPUT;
	}
	if (parent->n_ent == 0) {
		dmsg("mqtRemoveLeafAtomPackageFromTree():parent->n_ent is 0\n");
		return MQT_RET_MALFORMED_INPUT;
	}
	ret = mqtFindAtomPackageByTypeAndParent(parent, type, index, &ap, &pos);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	if (ap->kind != MQT_APACK_LEAF && ap->kind != MQT_APACK_UNKNOWN) {
		dmsg("mqtRemoveLeafAtomPackageFromTree():removed atom package must be leaf or unknown.!\n");
		return MQT_RET_MALFORMED_INPUT;
	}
	if (pos < parent->n_ent - 1) {
		memmove(&parent->ent[pos], &parent->ent[pos + 1], (parent->n_ent - pos - 1) * sizeof(MqtAtomPackage *));
	}
	ent = parent->ent;
	parent->n_ent--;
	parent->ent = realloc(ent, parent->n_ent * sizeof(MqtAtomPackage *));
	if (parent->ent == NULL) {
		free(ent);
		return MQT_RET_MALLOC_FAILED;
	}
	return MQT_RET_OK;
}

/* Adds ap as the last child of parent; a new track takes the next track ID of the movie header. */
mqt_ret_t mqtAddAtomPackageToTree(MqtAtomPackage *parent, MqtAtomPackage *ap)
{
	MqtAtomPackage *mvhd;
	u_int32_t pos;
	MqtAtomPackage **ent;
	mqt_ret_t ret;

	if (parent != NULL && parent->kind != MQT_APACK_CONTAINER) {
		dmsg("mqtAddContainerAtomPackageToTree():parent must be a container atom package!\n");
		return MQT_RET_MALFORMED_INPUT;
	}
	if (ap->atom->type == MQT_TYPE_TRAK) {
		ret = mqtFindAtomPackageByTypeAndParent(parent, MQT_TYPE_MVHD, 0, &mvhd, &pos);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		((MqtMovieHeaderAtom *)mvhd->atom)->MovieHeader.NextTrackID++;
	}
	ent = parent->ent;
	parent->n_ent++;
	parent->ent = realloc(ent, parent->n_ent * sizeof(MqtAtomPackage *));
	if (parent->ent == NULL) {
		free(ent);
		return MQT_RET_MALLOC_FAILED;
	}
	parent->ent[parent->n_ent - 1] = ap;
	return MQT_RET_OK;
}

/* Finds the child of parent that is the index-th (from 0) of the given type, and its position. */
mqt_ret_t mqtFindAtomPackageByTypeAndParent(MqtAtomPackage *parent, u_int32_t type, u_int32_t index,
    MqtAtomPackage **found, u_int32_t *pos)
{
	MqtAtomPackage *child;
	u_int32_t i;
	u_int32_t n = 0;

	if (parent->kind != MQT_APACK_CONTAINER || parent == NULL) {
		return MQT_RET_NOT_FOUND;
	}
	for (i = 0; i < parent->n_ent; i++) {
		child = parent->ent[i];
		if (child->atom->type == type) {
			if (n == index) {
				*found = child;
				*pos = i;
				return MQT_RET_OK;
			}
			n++;
		}
	}
	return MQT_RET_NOT_FOUND;
}

/*
 * Finds the package at path: four-character types, each with an optional index from 1, separated by '/' and ended
 * by ';' ("moov/trak2/mdia;"). An absolute path starts at the root.
 */
mqt_ret_t mqtFindAtomPackageByPath(MqtAtomPackage *start, char *path, MqtAtomPackage **found)
{
	u_int32_t i = 0;
	MqtAtomPackage *ap;
	u_char type[4];
	u_int32_t index;
	u_int32_t pos;
	mqt_ret_t ret;

	if (path[0] == '/') {
		if (start->atom->type != MQT_TYPE_ROOT) {
			dmsg("ERROR:mqtFindAtomPackageByPath:start_apack must be root when path is absolute.\n");
			return MQT_RET_MALFORMED_INPUT;
		}
		i = 1;
	}
	ap = start;
	while (path[i] != ';') {
		memcpy(type, &path[i], 4);
		i += 4;
		index = 0;
		while (path[i] >= '0' && path[i] <= '9') {
			index = index * 10 + (path[i] - '0');
			i++;
		}
		if (index != 0) {
			index--;
		}
		if (path[i] == '/') {
			i++;
		} else if (path[i] != ';') {
			dmsg("ERROR:mqtFindAtomPackageByPath():invalid path[%s]\n", path);
			return MQT_RET_NOT_FOUND;
		}
		ret = mqtFindAtomPackageByTypeAndParent(ap, MQT_GET_UINT32(type), index, found, &pos);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		ap = *found;
	}
	return MQT_RET_OK;
}

mqt_ret_t mqtSelectExecFunc(MqtAtomPackage *ap, MqtExecArgs *args, int func)
{
	switch (func) {
	case MQT_EXEC_PRINT:
		return ap->print(ap);
	case MQT_EXEC_ABSTRACT:
		return ap->abstract(args->fd, args->offset, ap->atom);
	case MQT_EXEC_SHOW:
		ap->show(ap->atom);
		return MQT_RET_OK;
	case MQT_EXEC_CALC_SIZE:
		ap->calc_size(ap);
		return MQT_RET_OK;
	case MQT_EXEC_WRITE:
		return ap->write(args->fd, &args->buf, ap->atom);
	case MQT_EXEC_DELETE:
		mqtDelAtomPackage(ap);
		return MQT_RET_OK;
	default:
		return MQT_RET_NOT_SUPPORTED;
	}
}

/* Applies func to every package of the tree at root, a container before its children or after them. */
mqt_ret_t mqtApplyFuncToTree(MqtAtomPackage *root, MqtExecArgs *args, int func, int order)
{
	MqtAtomPackage *ap;
	MqtAtomPackage *child;
	MqtAtomPackage *parent;
	mqt_ret_t ret;

	dmsg("beginning of mqtApplyFuncToTree().\n");
	ap = root;
	ap->nchil = ap->n_ent;
	do {
		if (ap->kind == MQT_APACK_CONTAINER) {
			if (ap->nchil == ap->n_ent && order == MQT_ORDER_PRE) {
				ret = mqtSelectExecFunc(ap, args, func);
				if (ret != MQT_RET_OK) {
					return ret;
				}
			}
			if (ap->nchil != 0) {
				child = ap->ent[ap->n_ent - ap->nchil];
				ap->nchil--;
				ap = child;
				ap->nchil = ap->n_ent;
			} else if (ap != root) {
				parent = ap->parent;
				if (order == MQT_ORDER_POST) {
					ret = mqtSelectExecFunc(ap, args, func);
					if (ret != MQT_RET_OK) {
						return ret;
					}
				}
				ap = parent;
			}
		} else if (ap != root) {
			parent = ap->parent;
			ret = mqtSelectExecFunc(ap, args, func);
			if (ret != MQT_RET_OK) {
				return ret;
			}
			ap = parent;
		}
	} while (ap != root || ap->nchil != 0);
	if (order == MQT_ORDER_POST) {
		ret = mqtSelectExecFunc(ap, args, func);
		if (ret != MQT_RET_OK) {
			return ret;
		}
	}
	return MQT_RET_OK;
}

/* Returns a leaf package with no atom, whose functions are those of the default atom. */
MqtAtomPackage *mqtNewOpaqueAtomPackage(u_int32_t type, MqtAtomPackage *parent)
{
	MqtAtomPackage *ap;

	ap = malloc(sizeof(MqtAtomPackage));
	if (ap == NULL) {
		return NULL;
	}
	ap->kind = MQT_APACK_LEAF;
	ap->nchil = 0;
	ap->offset = 0;
	ap->print = debugPrintAPack;
	ap->parent = parent;
	ap->n_ent = 0;
	ap->ent = NULL;
	ap->atom = NULL;
	ap->abstract = mqtAbstractDefaultAtom;
	ap->show = mqtShowDefaultAtom;
	ap->calc_size = mqtCalcSizeDefaultAtom;
	ap->write = mqtWriteDefaultAtom;
	ap->del = mqtDelDefaultAtom;
	return ap;
}

/*
 * Returns a package for an atom of the given type, with its atom zeroed; NULL for a leaf type it does not know. The
 * sizes are those of the atom structures of mqtinf_c.c.
 */
MqtAtomPackage *mqtNewAtomPackage(u_int32_t type, MqtAtomPackage *parent)
{
	MqtAtomPackage *ap;

	ap = malloc(sizeof(MqtAtomPackage));
	if (ap == NULL) {
		return NULL;
	}
	if (mqtIsContainerAtom(type)) {
		ap->kind = MQT_APACK_CONTAINER;
	} else if (mqtIsLeafAtom(type)) {
		ap->kind = MQT_APACK_LEAF;
	} else {
		ap->kind = MQT_APACK_UNKNOWN;
	}
	ap->nchil = 0;
	ap->offset = 0;
	if (parent != NULL) {
		ap->level = parent->level + 1;
	} else {
		ap->level = 0;
	}
	ap->print = debugPrintAPack;
	ap->parent = parent;
	ap->n_ent = 0;
	ap->ent = NULL;
	if (ap->kind == MQT_APACK_CONTAINER) {
		ap->atom = calloc(1, sizeof(MqtBaseAtom));
		ap->abstract = mqtAbstractContainerAtom;
		ap->show = mqtShowContainerAtom;
		ap->calc_size = mqtCalcSizeContainerAtom;
		ap->write = mqtWriteContainerAtom;
		ap->del = mqtDelContainerAtom;
	} else if (ap->kind == MQT_APACK_LEAF) {
		if (type == MQT_TYPE_WIDE || type == MQT_TYPE_FREE) {
			ap->atom = calloc(1, 16);
			ap->abstract = mqtAbstractDefaultAtom;
			ap->show = mqtShowDefaultAtom;
			ap->calc_size = mqtCalcSizeDefaultAtom;
			ap->write = mqtWriteDefaultAtom;
			ap->del = mqtDelDefaultAtom;
		} else if (type == MQT_TYPE_MDAT) {
			ap->atom = calloc(1, 32);
			ap->abstract = mqtAbstractMediaDataAtom;
			ap->show = mqtShowMediaDataAtom;
			ap->calc_size = mqtCalcSizeMediaDataAtom;
			ap->write = mqtWriteMediaDataAtom;
			ap->del = mqtDelMediaDataAtom;
		} else if (type == MQT_TYPE_MVHD) {
			ap->atom = calloc(1, sizeof(MqtMovieHeaderAtom));
			ap->abstract = mqtAbstractMovieHeaderAtom;
			ap->show = mqtShowMovieHeaderAtom;
			ap->calc_size = mqtCalcSizeMovieHeaderAtom;
			ap->write = mqtWriteMovieHeaderAtom;
			ap->del = mqtDelMovieHeaderAtom;
		} else if (type == MQT_TYPE_CRGN || type == MQT_TYPE_CTAB) {
			ap->atom = calloc(1, 16);
			ap->abstract = mqtAbstractDefaultAtom;
			ap->show = mqtShowDefaultAtom;
			ap->calc_size = mqtCalcSizeDefaultAtom;
			ap->write = mqtWriteDefaultAtom;
			ap->del = mqtDelDefaultAtom;
		} else if (type == MQT_TYPE_TKHD) {
			ap->atom = calloc(1, 92);
			ap->abstract = mqtAbstractTrackHeaderAtom;
			ap->show = mqtShowTrackHeaderAtom;
			ap->calc_size = mqtCalcSizeTrackHeaderAtom;
			ap->write = mqtWriteTrackHeaderAtom;
			ap->del = mqtDelTrackHeaderAtom;
		} else if (type == MQT_TYPE_KMAT) {
			ap->atom = calloc(1, 16);
			ap->abstract = mqtAbstractDefaultAtom;
			ap->show = mqtShowDefaultAtom;
			ap->calc_size = mqtCalcSizeDefaultAtom;
			ap->write = mqtWriteDefaultAtom;
			ap->del = mqtDelDefaultAtom;
		} else if (type == MQT_TYPE_ELST) {
			ap->atom = calloc(1, 20);
			ap->abstract = mqtAbstractEditListAtom;
			ap->show = mqtShowEditListAtom;
			ap->calc_size = mqtCalcSizeEditListAtom;
			ap->write = mqtWriteEditListAtom;
			ap->del = mqtDelEditListAtom;
		} else if (type == MQT_TYPE_LOAD) {
			ap->atom = calloc(1, 16);
			ap->abstract = mqtAbstractDefaultAtom;
			ap->show = mqtShowDefaultAtom;
			ap->calc_size = mqtCalcSizeDefaultAtom;
			ap->write = mqtWriteDefaultAtom;
			ap->del = mqtDelDefaultAtom;
		} else if (type == MQT_TYPE_MDHD) {
			ap->atom = calloc(1, 32);
			ap->abstract = mqtAbstractMediaHeaderAtom;
			ap->show = mqtShowMediaHeaderAtom;
			ap->calc_size = mqtCalcSizeMediaHeaderAtom;
			ap->write = mqtWriteMediaHeaderAtom;
			ap->del = mqtDelMediaHeaderAtom;
		} else if (type == MQT_TYPE_HDLR) {
			ap->atom = calloc(1, 288);
			if (parent->atom->type == MQT_TYPE_MDIA) {
				ap->abstract = mqtAbstractMediaHandlerReferenceAtom;
			}
			if (parent->atom->type == MQT_TYPE_MINF) {
				ap->abstract = mqtAbstractDataHandlerReferenceAtom;
			}
			ap->show = mqtShowHandlerReferenceAtom;
			ap->calc_size = mqtCalcSizeHandlerReferenceAtom;
			ap->write = mqtWriteHandlerReferenceAtom;
			ap->del = mqtDelHandlerReferenceAtom;
		} else if (type == MQT_TYPE_VMHD) {
			ap->atom = calloc(1, 20);
			ap->abstract = mqtAbstractVideoMediaInformationHeaderAtom;
			ap->show = mqtShowVideoMediaInformationHeaderAtom;
			ap->calc_size = mqtCalcSizeVideoMediaInformationHeaderAtom;
			ap->write = mqtWriteVideoMediaInformationHeaderAtom;
			ap->del = mqtDelVideoMediaInformationHeaderAtom;
		} else if (type == MQT_TYPE_SMHD) {
			ap->atom = calloc(1, 16);
			ap->abstract = mqtAbstractSoundMediaInformationHeaderAtom;
			ap->show = mqtShowSoundMediaInformationHeaderAtom;
			ap->calc_size = mqtCalcSizeSoundMediaInformationHeaderAtom;
			ap->write = mqtWriteSoundMediaInformationHeaderAtom;
			ap->del = mqtDelSoundMediaInformationHeaderAtom;
		} else if (type == MQT_TYPE_GMIN) {
			ap->atom = calloc(1, 24);
			ap->abstract = mqtAbstractBaseMediaInfoAtom;
			ap->show = mqtShowBaseMediaInfoAtom;
			ap->calc_size = mqtCalcSizeBaseMediaInfoAtom;
			ap->write = mqtWriteBaseMediaInfoAtom;
			ap->del = mqtDelBaseMediaInfoAtom;
		} else if (type == MQT_TYPE_TEXT) {
			ap->atom = calloc(1, 44);
			ap->abstract = mqtAbstractTextAtom;
			ap->show = mqtShowTextAtom;
			ap->calc_size = mqtCalcSizeTextAtom;
			ap->write = mqtWriteTextAtom;
			ap->del = mqtDelTextAtom;
		} else if (type == MQT_TYPE_DREF) {
			ap->atom = calloc(1, 20);
			ap->abstract = mqtAbstractDataReferenceAtom;
			ap->show = mqtShowDataReferenceAtom;
			ap->calc_size = mqtCalcSizeDataReferenceAtom;
			ap->write = mqtWriteDataReferenceAtom;
			ap->del = mqtDelDataReferenceAtom;
		} else if (type == MQT_TYPE_STTS) {
			ap->atom = calloc(1, 20);
			ap->abstract = mqtAbstractTimeToSampleAtom;
			ap->show = mqtShowTimeToSampleAtom;
			ap->calc_size = mqtCalcSizeTimeToSampleAtom;
			ap->write = mqtWriteTimeToSampleAtom;
			ap->del = mqtDelTimeToSampleAtom;
		} else if (type == MQT_TYPE_STSS) {
			ap->atom = calloc(1, 20);
			ap->abstract = mqtAbstractSyncSampleAtom;
			ap->show = mqtShowSyncSampleAtom;
			ap->calc_size = mqtCalcSizeSyncSampleAtom;
			ap->write = mqtWriteSyncSampleAtom;
			ap->del = mqtDelSyncSampleAtom;
		} else if (type == MQT_TYPE_STSD) {
			ap->atom = calloc(1, sizeof(MqtSampleDescriptionAtom));
			ap->abstract = mqtAbstractSampleDescriptionAtom;
			ap->show = mqtShowSampleDescriptionAtom;
			ap->calc_size = mqtCalcSizeSampleDescriptionAtom;
			ap->write = mqtWriteSampleDescriptionAtom;
			ap->del = mqtDelSampleDescriptionAtom;
		} else if (type == MQT_TYPE_STSZ) {
			ap->atom = calloc(1, 24);
			ap->abstract = mqtAbstractSampleSizeAtom;
			ap->show = mqtShowSampleSizeAtom;
			ap->calc_size = mqtCalcSizeSampleSizeAtom;
			ap->write = mqtWriteSampleSizeAtom;
			ap->del = mqtDelSampleSizeAtom;
		} else if (type == MQT_TYPE_STSC) {
			ap->atom = calloc(1, 20);
			ap->abstract = mqtAbstractSampleToChunkAtom;
			ap->show = mqtShowSampleToChunkAtom;
			ap->calc_size = mqtCalcSizeSampleToChunkAtom;
			ap->write = mqtWriteSampleToChunkAtom;
			ap->del = mqtDelSampleToChunkAtom;
		} else if (type == MQT_TYPE_STCO) {
			ap->atom = calloc(1, 20);
			ap->abstract = mqtAbstractChunkOffsetAtom;
			ap->show = mqtShowChunkOffsetAtom;
			ap->calc_size = mqtCalcSizeChunkOffsetAtom;
			ap->write = mqtWriteChunkOffsetAtom;
			ap->del = mqtDelChunkOffsetAtom;
		} else if (type == MQT_TYPE_STSH) {
			ap->atom = calloc(1, 16);
			ap->abstract = mqtAbstractDefaultAtom;
			ap->show = mqtShowDefaultAtom;
			ap->calc_size = mqtCalcSizeDefaultAtom;
			ap->write = mqtWriteDefaultAtom;
			ap->del = mqtDelDefaultAtom;
		} else if (type == MQT_TYPE_SDP) {
			ap->atom = calloc(1, 12);
			ap->abstract = mqtAbstractSDPAtom;
			ap->show = mqtShowSDPAtom;
			ap->calc_size = mqtCalcSizeSDPAtom;
			ap->write = mqtWriteSDPAtom;
			ap->del = mqtDelSDPAtom;
		} else if (mqtIsTextUserDataType(type)) {
			ap->atom = calloc(1, sizeof(MqtUdtaTxtEnt));
			ap->abstract = mqtAbstractUdtaTxtEnt;
			ap->show = mqtShowUdtaTxtEnt;
			ap->calc_size = mqtCalcSizeUdtaTxtEnt;
			ap->write = mqtWriteUdtaTxtEnt;
			ap->del = mqtDelUdtaTxtEnt;
		} else if (type == MQT_TYPE_CDUR) {
			ap->atom = calloc(1, sizeof(MqtUdtaContDurEnt));
			ap->abstract = mqtAbstractUdtaContDurEnt;
			ap->show = mqtShowUdtaContDurEnt;
			ap->calc_size = mqtCalcSizeUdtaContDurEnt;
			ap->write = mqtWriteUdtaContDurEnt;
			ap->del = mqtDelUdtaContDurEnt;
		} else if (type == MQT_TYPE_STYP) {
			ap->atom = calloc(1, 16);
			ap->abstract = mqtAbstractSigSchmAtom;
			ap->show = mqtShowSigSchmAtom;
			ap->calc_size = mqtCalcSizeSigSchmAtom;
			ap->write = mqtWriteSigSchmAtom;
			ap->del = mqtDelSigSchmAtom;
		} else if (type == MQT_TYPE_TRGT) {
			ap->atom = calloc(1, 20);
			ap->abstract = mqtAbstractSigTargetAtom;
			ap->show = mqtShowSigTargetAtom;
			ap->calc_size = mqtCalcSizeSigTargetAtom;
			ap->write = mqtWriteSigTargetAtom;
			ap->del = mqtDelSigTargetAtom;
		} else if (type == MQT_TYPE_SGNR) {
			ap->atom = calloc(1, 20);
			ap->abstract = mqtAbstractSignerAtom;
			ap->show = mqtShowSignerAtom;
			ap->calc_size = mqtCalcSizeSignerAtom;
			ap->write = mqtWriteSignerAtom;
			ap->del = mqtDelSignerAtom;
		} else if (type == MQT_TYPE_DSIG) {
			ap->atom = calloc(1, 20);
			ap->abstract = mqtAbstractDigitSigAtom;
			ap->show = mqtShowDigitSigAtom;
			ap->calc_size = mqtCalcSizeDigitSigAtom;
			ap->write = mqtWriteDigitSigAtom;
			ap->del = mqtDelDigitSigAtom;
		} else if (type == MQT_TYPE_TKPT) {
			ap->atom = calloc(1, 20);
			ap->abstract = mqtAbstractTrackPropertyAtom;
			ap->show = mqtShowTrackPropertyAtom;
			ap->calc_size = mqtCalcSizeTrackPropertyAtom;
			ap->write = mqtWriteTrackPropertyAtom;
			ap->del = mqtDelTrackPropertyAtom;
		} else if (type == MQT_TYPE_FTYP) {
			ap->atom = calloc(1, 24);
			ap->abstract = mqtAbstractFileTypeCompAtom;
			ap->show = mqtShowFileTypeCompAtom;
			ap->calc_size = mqtCalcSizeFileTypeCompAtom;
			ap->write = mqtWriteFileTypeCompAtom;
			ap->del = mqtDelFileTypeCompAtom;
		} else if (type == MQT_TYPE_PRFL) {
			ap->atom = calloc(1, 20);
			ap->abstract = mqtAbstractProfileAtom;
			ap->show = mqtShowProfileAtom;
			ap->calc_size = mqtCalcSizeProfileAtom;
			ap->write = mqtWriteProfileAtom;
			ap->del = mqtDelProfileAtom;
		} else if (type == MQT_TYPE_EXTD) {
			ap->atom = calloc(1, 16);
			ap->abstract = mqtAbstractDefaultAtom;
			ap->show = mqtShowDefaultAtom;
			ap->calc_size = mqtCalcSizeDefaultAtom;
			ap->write = mqtWriteDefaultAtom;
			ap->del = mqtDelDefaultAtom;
		} else {
			free(ap);
			return NULL;
		}
	} else {
		ap->atom = calloc(1, 16);
		ap->abstract = mqtAbstractDefaultAtom;
		ap->show = mqtShowDefaultAtom;
		ap->calc_size = mqtCalcSizeDefaultAtom;
		ap->write = mqtWriteDefaultAtom;
		ap->del = mqtDelDefaultAtom;
	}
	if (ap->atom == NULL) {
		free(ap);
		return NULL;
	}
	ap->atom->size = 0;
	ap->atom->type = type;
	return ap;
}

void mqtDelAtomPackage(MqtAtomPackage *ap)
{
	if (ap != NULL) {
		if (ap->atom != NULL) {
			ap->del(ap->atom);
		}
		if (ap->ent != NULL) {
			free(ap->ent);
		}
		free(ap);
	}
}

/* Reads the atoms of the MQT file into a tree of packages under a 'root' container, returned in *root_p. */
mqt_ret_t mqtFSetupMqtTree(int fd, MqtAtomPackage **root_p)
{
	AtomSizeAndType st;
	MqtAtomPackage *stack[MQT_STACK_SIZE];
	MqtAtomPackage **top = stack;
	MqtAtomPackage **end = &stack[MQT_STACK_SIZE];
	u_int64_t offset;
	u_int64_t trak_offset;
	u_int64_t next;
	MqtAtomPackage *ap;
	MqtAtomPackage *parent;
	MqtAtomPackage **ent;
	u_int32_t level;
	u_int32_t type;
	mqt_ret_t ret;

	lseek(fd, 0, SEEK_SET);
	trak_offset = 0;
	offset = 0;
	type = MQT_TYPE_ROOT;
	ap = mqtNewAtomPackage(type, NULL);
	if (ap == NULL) {
		return MQT_RET_MALLOC_FAILED;
	}
	*root_p = ap;
	ap->kind = MQT_APACK_CONTAINER;
	ap->atom->size = -1;
	ap->atom->type = type;
	ret = mqtFCountChildAtoms(fd, ap->atom->size, &ap->nchil);
	if (ret != MQT_RET_OK) {
		return ret;
	}
	ap->offset = 0;
	ap->level = 0;
	level = 1;
	if (apush(ap, &top, end) < 0) {
		return MQT_RET_INVALID_MEMORY_ACCESS;
	}
	while (mqtFGlanceAtomSizeAndType(fd, &st) == MQT_RET_OK) {
		next = mqtFCalcNextAtomOffset(fd, &st);
		parent = apop(&top, stack);
		if (parent == NULL) {
			return MQT_RET_INVALID_MEMORY_ACCESS;
		}
		if (apush(parent, &top, end) < 0) {
			return MQT_RET_INVALID_MEMORY_ACCESS;
		}
		ap = mqtNewAtomPackage(MQT_GET_UINT32(st.atom_type), parent);
		if (ap == NULL) {
			return MQT_RET_MALLOC_FAILED;
		}
		ret = ap->abstract(fd, trak_offset, ap->atom);
		if (ret != MQT_RET_OK) {
			return ret;
		}
		if (ap->kind == MQT_APACK_CONTAINER) {
			ret = mqtFCountChildAtoms(fd, ap->atom->size - 8, &ap->nchil);
			if (ret != MQT_RET_OK) {
				return ret;
			}
		} else if (ap->kind == MQT_APACK_LEAF) {
			ap->nchil = 0;
		} else {
			ap->nchil = 0;
		}
		ap->offset = offset;
		if (ap->atom->type == MQT_TYPE_TRAK) {
			trak_offset = offset;
		}
		ap->level = level;
		ap->parent = parent;
		parent->n_ent++;
		ent = ap->parent->ent;
		ap->parent->ent = realloc(ent, ap->parent->n_ent * sizeof(MqtAtomPackage *));
		if (ap->parent->ent == NULL) {
			free(ent);
			return MQT_RET_MALLOC_FAILED;
		}
		ap->parent->ent[ap->parent->n_ent - 1] = ap;
		if (ap->kind == MQT_APACK_CONTAINER && ap->nchil != 0) {
			ap->nchil--;
			level++;
			if (apush(ap, &top, end) < 0) {
				return MQT_RET_INVALID_MEMORY_ACCESS;
			}
		} else {
			lseek(fd, next, SEEK_SET);
			offset = next;
			while ((ap = apop(&top, stack)) != NULL && ap->nchil == 0) {
				level--;
			}
			if (ap == NULL) {
				return MQT_RET_INVALID_MEMORY_ACCESS;
			}
			ap->nchil--;
			if (apush(ap, &top, end) < 0) {
				return MQT_RET_INVALID_MEMORY_ACCESS;
			}
		}
	}
	return MQT_RET_OK;
}

/* Returns the index-th (from 0) entry of the sample description atom with the given data format. */
MqtSampleDescriptionTable *mqtGetSampleDescriptionTable(MqtSampleDescriptionAtom *stsd, u_int32_t format,
    u_int32_t index)
{
	u_int32_t i;

	index++;
	for (i = 0; i < stsd->NumberOfEntries; i++) {
		if (stsd->SampleDescriptionTable[i].sdh.DataFormat == format) {
			index--;
		}
		if (index == 0) {
			return &stsd->SampleDescriptionTable[i];
		}
	}
	return NULL;
}

/* Returns the index-th (from 0) extension of the given type of an ATRAC3 or video sample description. */
MqtSampleDescriptionExt *mqtGetSampleDescriptionExt(MqtSampleDescriptionTable *sd, u_int32_t type, u_int32_t index)
{
	MqtSampleDescriptionExt *ext;
	u_int32_t n;
	u_int32_t i;

	if (sd->sdh.DataFormat == MQT_TYPE_DRMA || sd->sdh.DataFormat == MQT_TYPE_AT3) {
		n = sd->sdv1.NumberOfExtEntries;
		ext = sd->sdv1.sdex;
	} else if (sd->sdh.DataFormat == MQT_TYPE_DRMV || sd->sdh.DataFormat == MQT_TYPE_JPEG) {
		n = sd->vide.NumberOfExtEntries;
		ext = sd->vide.sdex;
	} else {
		return NULL;
	}
	index++;
	for (i = 0; i < n; i++) {
		if (ext[i].base.type == type) {
			index--;
		}
		if (index == 0) {
			return &ext[i];
		}
	}
	return NULL;
}

/* Returns in *code the level code of the PRID for an ATRAC3 bit rate in bits per second. */
mqt_ret_t mqtGetPridAt3LevelCode(u_int32_t bitrate, u_int32_t *code)
{
	switch (bitrate) {
	case 33000:
		*code = 0x10;
		break;
	case 47000:
		*code = 0x20;
		break;
	case 66000:
		*code = 0x30;
		break;
	case 94000:
		*code = 0x40;
		break;
	case 105000:
		*code = 0x50;
		break;
	case 132000:
		*code = 0x60;
		break;
	case 146000:
		*code = 0x70;
		break;
	case 176000:
		*code = 0x80;
		break;
	default:
		return MQT_RET_NOT_SUPPORTED;
	}
	return MQT_RET_OK;
}
