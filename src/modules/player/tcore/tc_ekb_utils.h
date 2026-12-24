/*
 * The local EKB of a usage right (tc_ekb_utils.c): the keys of the EKB on the path of the leaf of the right, and
 * the walk of the key tree they are found with.
 */
#ifndef TC_EKB_UTILS_H
#define TC_EKB_UTILS_H

#include <sys/types.h>

#include "tc_error.h"

u_int roundup8(u_int size);
tc_result_t tc_get_local_ekb(u_char *lekb, int *lekb_size, u_char *ekb, int ekb_size, char *leaf_id, int with_data);
void copy_reverse4(u_char *dst, u_char *src);
int IsBitSetting(char *bits, int bit);
int SearchLeft(char *leaf_id, int level);
int HasE(char *tag, int node);
int HasL(char *tag, int node);
int HasR(char *tag, int node);
tc_result_t tc_convert_ekb_to_localekb(u_char *ekb, int ekb_size, u_char *lekb, int *lekb_size, u_char *ur_data,
    int ur_size);

#endif /* TC_EKB_UTILS_H */
