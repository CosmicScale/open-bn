/*
 * The OCMs (the code modules of the DRM: the SAL, the usage rules, the ICV, the LCM) the core initializes its
 * parts with (tc_ocmloader.c).
 */
#ifndef TC_OCMLOADER_H
#define TC_OCMLOADER_H

#include <sys/types.h>

#include "tc_types.h"

/* The OCMs, by the file names load_ocm() takes. */
#define OCM_DRM "drm.ocm"
#define OCM_DRM_REG "drm_reg.ocm"
#define OCM_DRM_ICV "drm_icv.ocm"
#define OCM_RENDERER "renderer.ocm"
#define OCM_RIPPER "ripper.ocm"
#define OCM_PDLCM "pdlcm.ocm"
#define OCM_INIT "LG_init.ocm"

tc_result_t load_ocm(char *ocm_name, u_char **ocm_p, size_t *ocm_size_p);
void free_ocm(u_char *ocm);

/* The OCMs built into the module, as get_ocm_info() numbers them; OCM_ID_FILE is read from the OCM directory. */
#define OCM_ID_DRM 0
#define OCM_ID_DRM_REG 1
#define OCM_ID_PDLCM 2
#define OCM_ID_RENDERER 3
#define OCM_ID_RIPPER 4
#define OCM_ID_DRM_ICV 5
#define OCM_ID_FILE -1

/* Defined with the OCMs built into the module. */
int get_ocm_info(int ocm_id, u_char **ocm_p, size_t *ocm_size_p);

#endif /* TC_OCMLOADER_H */
