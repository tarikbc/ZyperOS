/* SPDX-License-Identifier: GPL-3.0-only */
/* The private networks this launcher knows (src/meshsvc.h) */
#include <stddef.h>

#include "meshsvc.h"

const mesh_service *const mesh_services[] = { &meshsvc_meshnet, NULL };
