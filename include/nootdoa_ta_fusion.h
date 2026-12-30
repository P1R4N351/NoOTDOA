/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* NoOTDOA v1.1.0: opt-in SoftSIM-gated TA-anchored hybrid RSTD positioning. */
#ifndef NOOTDOA_TA_FUSION_H_
#define NOOTDOA_TA_FUSION_H_

#include <stdint.h>
#include "softsim_gate.h"

typedef struct {
	float serving_range_m;
	float serving_uncert_m;
	float neighbor_range_m;
	float rstd_ns;
} nootdoa_hybrid_fix_t;

int nootdoa_fuse_ta_rstd(const softsim_gate_t *g, uint16_t rar_ta,
			 float fine_crs_ns, float rstd_ns,
			 nootdoa_hybrid_fix_t *out);

#endif /* NOOTDOA_TA_FUSION_H_ */
