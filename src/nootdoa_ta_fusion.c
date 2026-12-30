/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* NoOTDOA v1.1.0: serving-cell TA range anchor + RSTD difference fusion (0 B .data/.bss). */
#include "nootdoa_ta_fusion.h"

#include <errno.h>
#include <math.h>

int nootdoa_fuse_ta_rstd(const softsim_gate_t *g, uint16_t rar_ta,
			 float fine_crs_ns, float rstd_ns,
			 nootdoa_hybrid_fix_t *out)
{
	const int rc = softsim_gate_require_tx(g);
	if (rc != 0) return rc;
	if (!out || rar_ta > 1282U || !isfinite(fine_crs_ns) || !isfinite(rstd_ns)) {
		return -EINVAL;
	}
	const float c_m_per_ns = 0.299792458f;
	out->serving_range_m = softsim_ta_to_range_m(rar_ta) + fine_crs_ns * c_m_per_ns;
	out->serving_uncert_m = 39.035473f; /* +-0.5 TA step */
	out->rstd_ns = rstd_ns;
	out->neighbor_range_m = out->serving_range_m + rstd_ns * c_m_per_ns;
	if (out->neighbor_range_m < 0.0f) out->neighbor_range_m = 0.0f;
	return 0;
}
