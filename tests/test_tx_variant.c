/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Host verification for SoftSIM-gated RX/TX variant (synthetic dummy TLV only). */
#include <errno.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "softsim_gate.h"
#include "nootdoa_ta_fusion.h"

static const char DUMMY_TLV[] =
    "0112080910101000000010"
    "021498000000000000000001"
    "032011111111111111111111111111111111"
    "042022222222222222222222222222222222"
    "050400000000";

static int g_fails;
static void chk(bool ok, const char *msg)
{
    printf("  %-56s %s\n", msg, ok ? "ok" : "FAIL");
    if (!ok) g_fails++;
}
static bool nearf(float a, float b, float tol) { return fabsf(a - b) <= tol; }

int main(void)
{

    softsim_gate_t g = {0};
    nootdoa_hybrid_fix_t fx = {0};
    chk(nootdoa_fuse_ta_rstd(&g, 23, 0.0f, 100.0f, &fx) == -EACCES, "unarmed gate rejects fusion");
    chk(softsim_gate_load_hex(&g, DUMMY_TLV, sizeof(DUMMY_TLV) - 1U) == 0, "valid dummy TLV arms gate");
    chk(nootdoa_fuse_ta_rstd(&g, 23, 0.0f, 100.0f, &fx) == 0, "TA=23 + RSTD=100 ns fused");
    chk(nearf(fx.serving_range_m, 1795.63f, 0.2f), "TA=23 serving range 1795.6 m");
    chk(nearf(fx.neighbor_range_m, 1825.61f, 0.2f), "neighbor range adds c*100ns");
    chk(nearf(fx.serving_uncert_m, 39.04f, 0.1f), "quantization +-39.04 m");
    softsim_gate_clear(&g);
    chk(nootdoa_fuse_ta_rstd(&g, 23, 0.0f, 0.0f, &fx) == -EACCES, "clear disarms gate");
    printf("NoOTDOA_TX_VARIANT_TEST fails=%d\n", g_fails);
    return g_fails ? 1 : 0;
}
