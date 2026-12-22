/*
 * Support routines of the SAL parameter protocol: packing call arguments, SAL string objects and decoding the
 * results a secure module returns.
 */
#ifndef SPP_SUP_H
#define SPP_SUP_H

#include "../sal/sal.h"

void print_string(char *name, sal_value_t str);
u_char *read_contents(char *path, int *size);
u_char *pack_integer(int n, u_char *p);
u_char *pack_pointer(void *addr, int size, u_char *p);
u_char *new_string(sal_value_t str);
sal_string_t *new_sal_string(sal_value_t str);
sal_string_t *set_sal_string(sal_string_t *s, sal_value_t str);
void clear_sal_string(sal_string_t *s);
void delete_sal_string(sal_string_t *s);
int sal_decode_int(u_char *p, int size);
long sal_decode_arbit_int_to_long(u_char *p);
char *sal_decode_string(u_char *p, int size, int *len);
sal_value_t *sal_decode_vector(u_char *p, int size, int *count);
int decode_asn_element(u_char *p, sal_value_t *elem);
u_char *exec_bc(int entry, void *code, int code_size, u_char *buf, int len, int *size);

#endif
