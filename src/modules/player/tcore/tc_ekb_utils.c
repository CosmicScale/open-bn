/*
 * The local EKB of a usage right: the keys of the EKB on the path from the leaf of the right up to the root of the
 * key tree, found by walking the tag of the EKB with the leaf ID.
 */
#include <sys/types.h>
#include <string.h>

#include "tc_types.h"
#include "tc_log.h"
#include "ri.h"
#include "tc_ekb_utils.h"
#include "tc_internal.h"

/* The deepest level of the key tree. */
const int cnMaxLevel = 64;
/* The size of one key of the EKB. */
const int cnKeySize = 16;
/* The level the walk of the key tree starts at. */
const int cnSubRootLevel = 0;
/* The result of a walk that ends in a revoked node. */
const int cnRevoked = -1;
/* The offset of a level whose node has no key. */
const int cnInvalidOffset = -1;

/* The header of an EKB; the tag, the keys and the data follow it. */
typedef struct {
	/* 0x00 */ u_int32_t version;
	/* 0x04 */ u_int32_t reserved;
	/* 0x08 */ u_char ver_chck_val[24];
	/* 0x20 */ u_int32_t tag_size;
	/* 0x24 */ u_int32_t key_size;
	/* 0x28 */ u_int32_t data_size;
	/* 0x2C */ char tag[0];
} /* size = 0x2C */ ekb_header_t;

/* The header of a local EKB; the keys follow it. */
typedef struct {
	/* 0x00 */ u_int32_t num_keys;
	/* 0x04 */ u_int32_t depth;
	/* 0x08 */ u_int32_t version;
	/* 0x0C */ u_int32_t reserved;
	/* 0x10 */ u_char keys[0];
} /* size = 0x10 */ local_ekb_header_t;

/* The part of a local EKB that is cleared before it is built. */
#define LOCAL_EKB_CLEAR_SIZE 44

static u_int32_t my_ntohl(u_int32_t netlong);
static u_int32_t my_htonl(u_int32_t hostlong);
static int traverse(int *offsets, u_int size, char *leaf_id, char *tag, u_int tag_size);

/* Rounds a size up to a multiple of 8. */
u_int roundup8(u_int size)
{
	return (size + 7) & ~7;
}

/*
 * Builds in lekb (*lekb_size bytes, updated to the size used) the local EKB of the leaf leaf_id from the EKB ekb
 * (ekb_size bytes): its version, the keys from the leaf up to the root, the check value of the version and, if
 * with_data, the data of the EKB and its tag without the trailing zero bytes. Returns TC_OK, TC_ERR_REVOKED (no
 * key on the path of the leaf) or TC_ERR_EKB_CORRUPT, logged with the line.
 */
tc_result_t tc_get_local_ekb(u_char *lekb, int *lekb_size, u_char *ekb, int ekb_size, char *leaf_id, int with_data)
{
	ekb_header_t *header = (ekb_header_t *)ekb;
	local_ekb_header_t *lheader = (local_ekb_header_t *)lekb;
	int offsets[cnMaxLevel];
	u_int tag_size;
	u_int key_size;
	u_int data_size;
	u_char *keys;
	u_char *p;
	u_char *end;
	int max_offset;
	int depth;
	int i;
	int line;

	tag_size = my_ntohl(header->tag_size);
	key_size = my_ntohl(header->key_size);
	data_size = my_ntohl(header->data_size);
	if (ekb_size < sizeof(ekb_header_t) + tag_size + key_size + data_size) {
		line = __LINE__;
		goto corrupt;
	}

	depth = traverse(offsets, sizeof(offsets), leaf_id, header->tag, tag_size);
	if (depth <= 0) {
		line = __LINE__;
		goto revoked;
	}

	memset(lekb, 0, LOCAL_EKB_CLEAR_SIZE);
	lheader->version = header->version;
	/* The keys follow the tag, aligned to 8 bytes from the data size word. */
	keys = ekb + (roundup8(tag_size + 4) + 40);
	p = lheader->keys;
	max_offset = key_size / cnKeySize - 1;
	/* A key is copied only if it leaves room for itself and the check value of the version. */
	end = lekb + *lekb_size - 40;
	while (depth-- > 0) {
		if (offsets[depth] == cnInvalidOffset) {
			continue;
		}
		if (offsets[depth] > max_offset) {
			line = __LINE__;
			goto corrupt;
		}
		if (lheader->depth == 0) {
			lheader->depth = my_htonl(depth + 1);
		}
		if (p > end) {
			line = __LINE__;
			goto corrupt;
		}
		memcpy(p, keys + offsets[depth] * cnKeySize, cnKeySize);
		p += cnKeySize;
	}
	if ((lheader->num_keys = my_htonl((p - lheader->keys) / cnKeySize)) == 0) {
		line = __LINE__;
		goto revoked;
	}
	/* The error exits sit between the keys and the rest of the local EKB. */
	goto copy_check_value;

revoked:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_REVOKED, line);
	return TC_ERR_REVOKED;

corrupt:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, TC_ERR_EKB_CORRUPT, line);
	return TC_ERR_EKB_CORRUPT;

copy_check_value:
	memcpy(p, header->ver_chck_val, sizeof(header->ver_chck_val));
	p += sizeof(header->ver_chck_val);
	if (with_data) {
		memcpy(p, &header->tag[tag_size + key_size], data_size);
		p += data_size;
		for (i = tag_size; i != 0 && header->tag[i - 1] == '\0'; i--)
			;
		memcpy(p, header->tag, i);
		p += i;
	}
	*lekb_size = p - lekb;
	return TC_OK;
}

/* Copies the 4 bytes of src to dst in the reverse order. */
void copy_reverse4(u_char *dst, u_char *src)
{
	dst[0] = src[3];
	dst[1] = src[2];
	dst[2] = src[1];
	dst[3] = src[0];
}

/* Converts a 32-bit value of the EKB (big-endian) to the byte order of the host (little-endian). */
static u_int32_t my_ntohl(u_int32_t netlong)
{
	u_int32_t hostlong;

	copy_reverse4((u_char *)&hostlong, (u_char *)&netlong);
	return hostlong;
}

/* Converts a 32-bit value of the host (little-endian) to the byte order of the EKB (big-endian). */
static u_int32_t my_htonl(u_int32_t hostlong)
{
	u_int32_t netlong;

	copy_reverse4((u_char *)&netlong, (u_char *)&hostlong);
	return netlong;
}

/* Returns the bit bit of the bit string bits, counted from the most significant bit of its first byte. */
int IsBitSetting(char *bits, int bit)
{
	return (char)(bits[bit / 8] << (bit % 8)) < 0;
}

/* Tells whether the path to the leaf goes left at level. */
int SearchLeft(char *leaf_id, int level)
{
	return !IsBitSetting(leaf_id, level);
}

/* Tells whether the node node of the tag has a key: the first of its 3 bits. */
int HasE(char *tag, int node)
{
	return IsBitSetting(tag, node * 3);
}

/* Tells whether the node node of the tag has a left child: its second bit is clear. */
int HasL(char *tag, int node)
{
	return !IsBitSetting(tag, node * 3 + 1);
}

/* Tells whether the node node of the tag has a right child: its third bit is clear. */
int HasR(char *tag, int node)
{
	return !IsBitSetting(tag, node * 3 + 2);
}

/*
 * Walks the tag (tag_size bytes) of an EKB from the root along the path of leaf_id, and stores in offsets (size
 * bytes) the index of the key of each level on the path, or cnInvalidOffset for a node without a key. The nodes of
 * the tag are in breadth-first order. Returns the number of levels walked, or cnRevoked if the path ends in a
 * revoked node or the tag ends early.
 */
static int traverse(int *offsets, u_int size, char *leaf_id, char *tag, u_int tag_size)
{
	int skip = 0;
	int next = 0;
	int node = 0;
	int key = 0;
	int last_node;
	int level;

	last_node = tag_size * 8 / 3 - 1;
	for (level = cnSubRootLevel; level < size / sizeof(int); level++) {
		if (SearchLeft(leaf_id, level)) {
			if (!HasL(tag, node)) {
				if (HasR(tag, node)) {
					return cnRevoked;
				}
				break;
			}
			next = HasR(tag, node) ? 1 : 0;
		} else {
			if (!HasR(tag, node)) {
				if (HasL(tag, node)) {
					return cnRevoked;
				}
				break;
			}
			if (HasL(tag, node)) {
				skip++;
			}
		}
		while (skip--) {
			node++;
			if (node > last_node) {
				write_log(TC_LOG_ERR, "%s() line = [%d]", __FUNCTION__, __LINE__);
				return cnRevoked;
			}
			if (HasE(tag, node)) {
				key++;
			}
			if (HasL(tag, node)) {
				next++;
			}
			if (HasR(tag, node)) {
				next++;
			}
		}
		node++;
		if (node > last_node) {
			write_log(TC_LOG_ERR, "%s() line = [%d]", __FUNCTION__, __LINE__);
			return cnRevoked;
		}
		if (HasE(tag, node)) {
			offsets[level] = key++;
		} else {
			offsets[level] = cnInvalidOffset;
		}
		skip = next;
		next = 0;
	}
	return level;
}

/*
 * Builds in lekb (*lekb_size bytes, updated to the size used) the local EKB of the usage right ur_data (ur_size
 * bytes) from the EKB ekb (ekb_size bytes), with its data and the leaf ID of the right. Returns TC_OK or the result
 * of the step that failed, logged with the line.
 */
tc_result_t tc_convert_ekb_to_localekb(u_char *ekb, int ekb_size, u_char *lekb, int *lekb_size, u_char *ur_data,
    int ur_size)
{
	char leaf_id[16];
	tc_result_t result;
	int line;

	if ((result = get_leaf_id((char *)ur_data, ur_size, leaf_id)) != TC_OK
	    || (result = tc_get_local_ekb(lekb, lekb_size, ekb, ekb_size, leaf_id, 1)) != TC_OK) {
		line = __LINE__;
		goto error;
	}
	return TC_OK;

error:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}
