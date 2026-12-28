/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Host unit + co-channel SIC + NLOS + PRS + fault-injection tests for NoOTDOA v1.0.0 (8/8). */
#include "nootdoa.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static uint64_t g_rng = 0xD1B54A32D192ED03ULL;
static float rand_u(void)
{
	g_rng ^= g_rng << 13; g_rng ^= g_rng >> 7; g_rng ^= g_rng << 17;
	return (float)(g_rng & 0xFFFFFFu) / (float)0x1000000u;
}
static float rand_n(void)
{
	return sqrtf(-2.0f * logf(rand_u() + 1e-7f)) * cosf(2.0f * (float)M_PI * rand_u());
}

static uint32_t pack_10b(float ii, float qq)
{
	int a = (int)lrintf(ii), b = (int)lrintf(qq);
	if (a > 511) a = 511; if (a < -512) a = -512;
	if (b > 511) b = 511; if (b < -512) b = -512;
	return (((uint32_t)a & 0x3FFu) << 10) | ((uint32_t)b & 0x3FFu);
}

static void add_ofdm_sym(float buf[][2], int n_tot, int fft_pos, int cp_len,
			 const float fd[2048], float amp, float cfo_hz)
{
	static float tmp[2048];
	memcpy(tmp, fd, sizeof(tmp));
	nootdoa_fft_radix2(tmp, 1024, 1);
	const float wstep = 2.0f * (float)M_PI * cfo_hz / NOOTDOA_FS_15M;
	for (int m = -cp_len; m < 1024; m++) {
		const int idx = fft_pos + m;
		if (idx < 0 || idx >= n_tot) continue;
		const int ti = (m < 0) ? (m + 1024) : m;
		const float sr = (tmp[2 * ti] / 1024.0f) * amp;
		const float si = (tmp[2 * ti + 1] / 1024.0f) * amp;
		const float ang = wstep * (float)(m + cp_len);
		const float cs = cosf(ang), sn = sinf(ang);
		buf[idx][0] += sr * cs - si * sn;
		buf[idx][1] += sr * sn + si * cs;
	}
}

static void add_lte_cell(const nootdoa_ws_t *ws, float buf[][2], int n_tot,
			 int pss_pos, int pci, int sf, int is_tdd,
			 float amp, float cfo_hz, int add_prs)
{
	const int nid2 = pci % 3, nid1 = pci / 3;
	const int slot0 = pss_pos - (is_tdd ? 2272 : 6656);
	const int base_ns = (sf ? 10 : 0) + (is_tdd ? 2 : 0);
	static float fd[2048];
	/* PSS */
	memset(fd, 0, sizeof(fd));
	for (int k = 0; k < 62; k++) {
		const int sc = (k < 31) ? (k - 31) : (k - 30);
		const int bi = (sc >= 0) ? sc : (sc + 1024);
		fd[2 * bi] = ws->pss_fd[nid2][k][0];
		fd[2 * bi + 1] = ws->pss_fd[nid2][k][1];
	}
	add_ofdm_sym(buf, n_tot, pss_pos, 72, fd, amp, cfo_hz);
	/* SSS */
	const int sss_pos = pss_pos - (is_tdd ? 3296 : 1096);
	const int q1 = nid1 / 30;
	const int q = (nid1 + q1 * (q1 + 1) / 2) / 30;
	const int mv = nid1 + q * (q + 1) / 2;
	const int m0 = mv % 31, m1 = (m0 + mv / 31 + 1) % 31;
	memset(fd, 0, sizeof(fd));
	for (int k = 0; k < 31; k++) {
		const int d0 = (sf ? ws->sss_s[(k + m1) % 31] : ws->sss_s[(k + m0) % 31]) * ws->sss_c[(k + nid2) % 31];
		const int d1 = (sf ? ws->sss_s[(k + m0) % 31] : ws->sss_s[(k + m1) % 31]) * ws->sss_c[(k + nid2 + 3) % 31] *
			       (sf ? ws->sss_z[(k + (m1 & 7)) % 31] : ws->sss_z[(k + (m0 & 7)) % 31]);
		const int sc0 = (2 * k < 31) ? (2 * k - 31) : (2 * k - 30);
		const int sc1 = (2 * k + 1 < 31) ? (2 * k + 1 - 31) : (2 * k + 1 - 30);
		fd[2 * ((sc0 >= 0) ? sc0 : (sc0 + 1024))] = (float)d0;
		fd[2 * ((sc1 >= 0) ? sc1 : (sc1 + 1024))] = (float)d1;
	}
	add_ofdm_sym(buf, n_tot, sss_pos, 72, fd, amp, cfo_hz);
	/* CRS (l=0,4) & optional PRS */
	static const int sym_off[7] = { 80, 1176, 2272, 3368, 4464, 5560, 6656 };
	static const uint8_t l_even[3] = { 3u, 5u, 6u };
	static const uint8_t l_odd[4] = { 2u, 3u, 5u, 6u };
	for (int ds = -4; ds <= 4; ds++) {
		const int ns = ((base_ns + ds) % 20 + 20) % 20;
		if (is_tdd && !(ns == 0 || ns == 1 || ns == 2 || ns == 10 || ns == 11 || ns == 12)) continue;
		const int sl_start = slot0 + ds * 7680;
		for (int li = 0; li < 2; li++) {
			const uint32_t l = (li == 0) ? 0u : 4u;
			const int v_eff = (((li == 0) ? 0 : 3) + (pci % 6)) % 6;
			const uint32_t c_init = (1u << 10) * (7u * ((uint32_t)ns + 1u) + l + 1u) * (2u * (uint32_t)pci + 1u) + 2u * (uint32_t)pci + 1u;
			uint32_t x1 = 0u, x2 = 0u;
			nootdoa_gold_init(c_init, &x1, &x2);
			for (int i = 0; i < 170; i++) (void)nootdoa_gold_bit(&x1, &x2);
			memset(fd, 0, sizeof(fd));
			for (int m = 0; m < 50; m++) {
				const float pr = nootdoa_gold_bit(&x1, &x2) ? -0.70710678f : 0.70710678f;
				const float pi = nootdoa_gold_bit(&x1, &x2) ? -0.70710678f : 0.70710678f;
				const int kr = 6 * (m - 25) + v_eff;
				const int sc = (kr < 0) ? kr : (kr + 1);
				const int bi = (sc >= 0) ? sc : (sc + 1024);
				fd[2 * bi] = pr; fd[2 * bi + 1] = pi;
			}
			add_ofdm_sym(buf, n_tot, sl_start + sym_off[l], (li == 0 ? 80 : 72), fd, amp, cfo_hz);
		}
		if (!add_prs) continue;
		const int is_odd = ns & 1;
		const uint8_t *lt = is_odd ? l_odd : l_even;
		const int nl = is_odd ? 4 : 3;
		const bool avoid_sync = ((ns >> 1) == 0 || (ns >> 1) == 5);
		for (int li = 0; li < nl; li++) {
			const uint32_t l = lt[li];
			const int v_eff = (6 - (int)l + (pci % 6)) % 6;
			const uint32_t c_init = (1u << 28) * ((uint32_t)pci / 512u) +
				(1u << 10) * (7u * ((uint32_t)ns + 1u) + l + 1u) * (2u * ((uint32_t)pci % 512u) + 1u) +
				2u * ((uint32_t)pci % 512u) + 1u;
			uint32_t x1 = 0u, x2 = 0u;
			nootdoa_gold_init(c_init, &x1, &x2);
			for (int i = 0; i < 170; i++) (void)nootdoa_gold_bit(&x1, &x2);
			memset(fd, 0, sizeof(fd));
			for (int m = 0; m < 50; m++) {
				const float pr = nootdoa_gold_bit(&x1, &x2) ? -0.70710678f : 0.70710678f;
				const float pi = nootdoa_gold_bit(&x1, &x2) ? -0.70710678f : 0.70710678f;
				const int kr = 6 * (m - 25) + v_eff;
				const int sc = (kr < 0) ? kr : (kr + 1);
				if (avoid_sync && abs(sc) <= 36) continue;
				const int bi = (sc >= 0) ? sc : (sc + 1024);
				fd[2 * bi] = pr; fd[2 * bi + 1] = pi;
			}
			add_ofdm_sym(buf, n_tot, sl_start + sym_off[l], 72, fd, amp * 0.9f, cfo_hz);
		}
	}
}

static void iq15_to_16m(const float buf[][2], int n_15m, float noise_std,
			uint32_t *words, int n_words)
{
	const float ratio = NOOTDOA_FS_15M / NOOTDOA_FS_16M;
	for (int k = 0; k < n_words; k++) {
		const float p = (float)k * ratio;
		const int i0 = (int)p;
		const float fr = p - (float)i0;
		float r = 0.0f, im = 0.0f;
		if (i0 + 1 < n_15m) {
			r = buf[i0][0] + (buf[i0 + 1][0] - buf[i0][0]) * fr;
			im = buf[i0][1] + (buf[i0 + 1][1] - buf[i0][1]) * fr;
		}
		words[k] = pack_10b(r + noise_std * rand_n(), im + noise_std * rand_n());
	}
}

static void test1_fft_gold_pss_sss_unit(nootdoa_ws_t *ws)
{
	float b[2048];
	for (int i = 0; i < 1024; i++) { b[2 * i] = rand_n(); b[2 * i + 1] = rand_n(); }
	float orig[2048];
	memcpy(orig, b, sizeof(b));
	nootdoa_fft_radix2(b, 1024, -1);
	nootdoa_fft_radix2(b, 1024, 1);
	float err = 0.0f;
	for (int i = 0; i < 2048; i++) {
		const float d = fabsf(b[i] / 1024.0f - orig[i]);
		if (d > err) err = d;
	}
	assert(err < 1e-4f);
	for (int r = 0; r < 3; r++) {
		float e = 0.0f;
		for (int m = 0; m < 128; m++) e += ws->pss_td[r][m][0] * ws->pss_td[r][m][0] + ws->pss_td[r][m][1] * ws->pss_td[r][m][1];
		assert(fabsf(e - 1.0f) < 1e-4f);
	}
	printf("[TEST 1] fft_gold_pss_sss_unit: fft_err=%.2e pss_norm=1.0 OK\n", (double)err);
}

static void test2_coch_sic_two_cells_same_nid2(nootdoa_ws_t *ws)
{
	static float buf[44240][2];
	static uint32_t words[46080];
	memset(buf, 0, sizeof(buf));
	const int p0 = 20000;
	const float dt_ns = 2450.0f;
	const int p1 = p0 + (int)lrintf(dt_ns * NOOTDOA_FS_15M / 1e9f);
	const float exp_rstd_ns = (float)(p1 - p0) * (1e9f / NOOTDOA_FS_15M);
	add_lte_cell(ws, buf, 44240, p0, 415, 0, 0, 500.0f, -12500.0f, 0); /* nid2=1 */
	add_lte_cell(ws, buf, 44240, p1, 94,  0, 0, 125.0f, -12500.0f, 0); /* nid2=1, -12 dB! */
	iq15_to_16m(buf, 44240, 2.5f, words, 46080);
	nootdoa_scan_out_t out;
	const int rc = nootdoa_scan_16m(ws, words, 46080, 2132500u, 66661u, 0.0f, 0.0f, &out);
	assert(rc >= 2 && out.cells[0].pci == 415u && out.cells[1].pci == 94u);
	assert(out.cells[0].sic_cancel_db >= 14.0f);
	assert(out.cells[1].pass_idx == 1u);
	assert(fabsf(out.cells[1].rstd_ns - exp_rstd_ns) < 18.0f);
	printf("[TEST 2] coch_sic_two_cells_same_nid2: PCI=%u(SIC=%.1fdB) -> PCI=%u RSTD=%.1fns (err=%.1fns) OK\n",
	       (unsigned)out.cells[0].pci, (double)out.cells[0].sic_cancel_db,
	       (unsigned)out.cells[1].pci, (double)out.cells[1].rstd_ns,
	       (double)(out.cells[1].rstd_ns - exp_rstd_ns));
}

static void test3_coch_sic_three_cells_mixed(nootdoa_ws_t *ws)
{
	static float buf[44240][2];
	static uint32_t words[46080];
	memset(buf, 0, sizeof(buf));
	const int p0 = 20000;
	add_lte_cell(ws, buf, 44240, p0, 12,  0, 0, 500.0f, 3200.0f, 0); /* nid2=0, 0 dB */
	add_lte_cell(ws, buf, 44240, p0 + 20, 218, 0, 0, 180.0f, 3200.0f, 0); /* nid2=2, -9 dB, +1302 ns */
	add_lte_cell(ws, buf, 44240, p0 - 13, 387, 0, 0, 130.0f, 3200.0f, 0); /* nid2=0, -11.7 dB, -846 ns */
	iq15_to_16m(buf, 44240, 2.0f, words, 46080);
	nootdoa_scan_out_t out;
	const int rc = nootdoa_scan_16m(ws, words, 46080, 1937500u, 675u, 0.0f, 0.0f, &out);
	assert(rc >= 3);
	int f12 = 0, f218 = 0, f387 = 0;
	for (int i = 0; i < out.n_cells; i++) {
		if (out.cells[i].pci == 12u) f12 = 1;
		if (out.cells[i].pci == 218u) f218 = 1;
		if (out.cells[i].pci == 387u) f387 = 1;
	}
	assert(f12 && f218 && f387);
	printf("[TEST 3] coch_sic_three_cells_mixed: %u/3 unmasked [", (unsigned)out.n_cells);
	for (int i = 0; i < out.n_cells; i++) printf("%s%u(%.0fns)", i ? "," : "", out.cells[i].pci, out.cells[i].rstd_ns);
	printf("] OK\n");
}

static void test4_tdd_nlos_leading_edge(nootdoa_ws_t *ws)
{
	static float buf[44240][2];
	static uint32_t words[46080];
	memset(buf, 0, sizeof(buf));
	const int p0 = 20000;
	add_lte_cell(ws, buf, 44240, p0,     415, 0, 1, 360.0f, -6000.0f, 0); /* direct path */
	add_lte_cell(ws, buf, 44240, p0 + 8, 415, 0, 1, 450.0f, -6000.0f, 0); /* +521 ns, +2 dB stronger NLOS echo */
	iq15_to_16m(buf, 44240, 2.5f, words, 46080);
	nootdoa_scan_out_t out;
	const int rc = nootdoa_scan_16m(ws, words, 46080, 2605000u, 40740u, 0.0f, 0.0f, &out);
	assert(rc >= 1 && out.cells[0].pci == 415u && out.cells[0].is_tdd == 1u);
	const float exp_toa = (float)p0 * (1e9f / NOOTDOA_FS_15M);
	const float err_ns = fabsf(out.cells[0].toa_ns - exp_toa);
	assert(err_ns < 40.0f);
	printf("[TEST 4] tdd_nlos_leading_edge: PCI=%u TDD=%u toa_err=%.1fns tau=%.1fns OK\n",
	       (unsigned)out.cells[0].pci, (unsigned)out.cells[0].is_tdd, (double)err_ns, (double)out.cells[0].tau_rms_ns);
}

static void test5_prs_detect_and_absent(nootdoa_ws_t *ws)
{
	static float buf[44240][2];
	static uint32_t words[46080];
	nootdoa_scan_out_t out_on, out_off;
	memset(buf, 0, sizeof(buf));
	add_lte_cell(ws, buf, 44240, 20000, 94, 0, 0, 320.0f, 0.0f, 1);
	iq15_to_16m(buf, 44240, 3.0f, words, 46080);
	assert(nootdoa_scan_16m(ws, words, 46080, 2132500u, 66661u, 0.0f, 0.0f, &out_on) >= 1);
	assert(out_on.cells[0].prs_detected == 1u && out_on.cells[0].prs_snr_db >= 14.0f);

	memset(buf, 0, sizeof(buf));
	add_lte_cell(ws, buf, 44240, 20000, 94, 0, 0, 320.0f, 0.0f, 0);
	iq15_to_16m(buf, 44240, 3.0f, words, 46080);
	assert(nootdoa_scan_16m(ws, words, 46080, 2132500u, 66661u, 0.0f, 0.0f, &out_off) >= 1);
	assert(out_off.cells[0].prs_detected == 0u);
	printf("[TEST 5] prs_ts36211_detect_and_absent: ON=%.1fdB(det=1) OFF=%.1fdB(det=0) OK\n",
	       (double)out_on.cells[0].prs_snr_db, (double)out_off.cells[0].prs_snr_db);
}

static void test6_single_cell_multipath_zero_ghosts(nootdoa_ws_t *ws)
{
	static float buf[44240][2];
	static uint32_t words[46080];
	memset(buf, 0, sizeof(buf));
	add_lte_cell(ws, buf, 44240, 20000,      94, 0, 0, 420.0f, -4500.0f, 0);
	add_lte_cell(ws, buf, 44240, 20000 + 4,  94, 0, 0, 265.0f, -4500.0f, 0); /* +260 ns -4 dB */
	add_lte_cell(ws, buf, 44240, 20000 + 12, 94, 0, 0, 150.0f, -4500.0f, 0); /* +781 ns -9 dB */
	iq15_to_16m(buf, 44240, 2.5f, words, 46080);
	nootdoa_scan_out_t out;
	const int rc = nootdoa_scan_16m(ws, words, 46080, 2132500u, 66661u, 0.0f, 0.0f, &out);
	assert(rc == 1 && out.cells[0].pci == 94u && out.cells[0].sic_cancel_db >= 12.0f);
	printf("[TEST 6] single_cell_multipath_zero_ghosts: n=1 SIC=%.1fdB tau=%.1fns OK\n",
	       (double)out.cells[0].sic_cancel_db, (double)out.cells[0].tau_rms_ns);
}

static void test7_xband_pingpong_rstd_closure(void)
{
	const double cpu_mhz = 240.0;
	const float xtal_ppb = -6500.0f;
	const double scale = (1e9 / (cpu_mhz * 1e6)) * (1.0 - (double)xtal_ppb * 1e-9);
	const uint64_t t0_a1 = 100000000ULL;
	const uint64_t t0_b  = t0_a1 + (uint64_t)llround(9000000.0 / scale);
	const uint64_t t0_a2 = t0_a1 + (uint64_t)llround(18000000.0 / scale);
	const float toa_a1 = 1234500.0f;
	const float toa_a2 = 3234500.0f;  /* 18 ms = 3*5ms + 3ms -> (toa_a1 - 3ms) mod 5ms */
	const float toa_b  = 2234500.0f + 1850.0f; /* 9 ms = 1*5ms + 4ms + 1850 ns true RSTD */
	const nootdoa_xband_res_t r = nootdoa_xband_rstd(t0_a1, toa_a1, t0_b, toa_b, t0_a2, toa_a2, cpu_mhz, xtal_ppb);
	assert(r.valid == 1u && fabsf(r.closure_err_ns) < 2.0f && fabsf(r.xband_rstd_ns - 1850.0f) < 2.0f);
	/* Non-integer half-frame span (54 ms = 10.8*5ms -> n_hf=11 odd) + uncalibrated 0 ppb crystal! */
	const uint64_t t_b2  = t0_a1 + (uint64_t)llround(27000000.0 / scale);
	const uint64_t t_a22 = t0_a1 + (uint64_t)llround(54000000.0 / scale);
	const float toa_a22 = 2234500.0f; /* 54 ms = 11*5ms - 1ms -> toa_a1 + 1ms */
	const float toa_b2  = 4234500.0f + 1850.0f; /* 27 ms = 6*5ms - 3ms -> toa_a1 + 3ms + 1850 ns */
	const nootdoa_xband_res_t r2 = nootdoa_xband_rstd(t0_a1, toa_a1, t_b2, toa_b2, t_a22, toa_a22, cpu_mhz, 0.0f);
	assert(r2.valid == 1u && fabsf(r2.xband_rstd_ns - 1850.0f) < 2.0f && fabsf(r2.closure_err_ns) > 100.0f);
	nootdoa_cell_t cf = { 0 }, ct = { 0 };
	cf.is_tdd = 0u; cf.toa_ns = 433333.3333f;
	ct.is_tdd = 1u; ct.toa_ns = 1147916.6667f;
	assert(fabsf(nootdoa_sf_toa_ns(&ct) - nootdoa_sf_toa_ns(&cf)) < 0.1f);
	const nootdoa_xband_res_t bad1 = nootdoa_xband_rstd(t0_a1, toa_a1, t_b2, toa_b2, t_a22, toa_a22, 0.0, 0.0f);
	const nootdoa_xband_res_t bad2 = nootdoa_xband_rstd(t0_a1, toa_a1, t0_a1, toa_b2, t_a22, toa_a22, cpu_mhz, 0.0f);
	assert(bad1.valid == 0u && bad2.valid == 0u);
	printf("[TEST 7] xband_pingpong_rstd_closure: rstd=%.1fns d=%.1fm clos=%.2fns odd11=%.1fns(clos=%.1fns) sf_norm=%.3fns OK\n",
	       (double)r.xband_rstd_ns, (double)r.range_diff_m, (double)r.closure_err_ns,
	       (double)r2.xband_rstd_ns, (double)r2.closure_err_ns,
	       (double)fabsf(nootdoa_sf_toa_ns(&ct) - nootdoa_sf_toa_ns(&cf)));
}

static void test8_fault_injections(nootdoa_ws_t *ws)
{
	static uint32_t words[46080];
	nootdoa_scan_out_t out;
	int rej = 0;
	for (int k = 0; k < 46080; k++) words[k] = pack_10b(50.0f * rand_n(), 50.0f * rand_n());
	if (nootdoa_scan_16m(ws, words, 46080, 1937500u, 675u, 0.0f, 0.0f, &out) == 0) rej++;
	for (int k = 0; k < 46080; k++) {
		const float ph = 2.0f * (float)M_PI * 1.1e6f * (float)k / NOOTDOA_FS_16M;
		words[k] = pack_10b(200.0f * cosf(ph), 200.0f * sinf(ph));
	}
	if (nootdoa_scan_16m(ws, words, 46080, 1937500u, 675u, 0.0f, 0.0f, &out) == 0) rej++;
	for (int k = 0; k < 46080; k++) {
		float lr = 0.0f, li = 0.0f;
		for (int t = -10; t <= 10; t++) {
			const float ph = 2.0f * (float)M_PI * (float)t * 170000.0f * (float)k / NOOTDOA_FS_16M + (float)(t * t);
			lr += cosf(ph); li += sinf(ph);
		}
		words[k] = pack_10b(25.0f * lr, 25.0f * li);
	}
	if (nootdoa_scan_16m(ws, words, 46080, 1937500u, 675u, 0.0f, 0.0f, &out) == 0) rej++;
	for (int k = 0; k < 46080; k++) words[k] = pack_10b((k & 1) ? 511.0f : -512.0f, 511.0f);
	if (nootdoa_scan_16m(ws, words, 46080, 1937500u, 675u, 0.0f, 0.0f, &out) == 0) rej++;
	if (nootdoa_scan_16m(ws, words, 1000, 1937500u, 675u, 0.0f, 0.0f, &out) < 0) rej++;
	if (nootdoa_scan_16m(NULL, words, 46080, 1937500u, 675u, 0.0f, 0.0f, &out) < 0) rej++;
	for (int k = 0; k < 46080; k++) words[k] = pack_10b(300.0f, -250.0f);
	if (nootdoa_scan_16m(ws, words, 46080, 1937500u, 675u, 0.0f, 0.0f, &out) == 0) rej++;
	assert(rej == 7);
	printf("[TEST 8] fault_injections_7_of_7: %d/7 rejected (0 false cells) OK\n", rej);
}

static void test9_public_api_boundaries(nootdoa_ws_t *ws)
{
	float fft[6] = { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f };
	const float original[6] = { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f };
	nootdoa_fft_radix2(fft, 3, -1);
	assert(memcmp(fft, original, sizeof(fft)) == 0);

	nootdoa_scan_out_t out = { .n_cells = 1u };
	assert(nootdoa_scan_15m(ws, (int)NOOTDOA_MAX_15M + 8, 0u, 0u, 0.0f, &out) == -1);
	assert(out.n_cells == 0u);
	memset(ws->iq15, 0, sizeof(ws->iq15));
	assert(nootdoa_scan_15m(ws, (int)NOOTDOA_MAX_15M, 0u, 0u, 0.0f, &out) == 0);
	assert(nootdoa_scan_15m(ws, 4096, 0u, 0u, NAN, &out) == -1);
	static uint32_t words[46080];
	assert(nootdoa_scan_16m(ws, words, 46080, 0u, 0u, NAN, 0.0f, &out) == -1);
	assert(nootdoa_scan_16m(ws, words, 46080, 0u, 0u, 0.0f, INFINITY, &out) == -1);

	const nootdoa_xband_res_t bad_toa = nootdoa_xband_rstd(1, 0.0f, 1200001, NAN, 2400001, 0.0f, 240.0, 0.0f);
	const nootdoa_xband_res_t bad_clock = nootdoa_xband_rstd(1, 0.0f, 1200001, 0.0f, 2400001, 0.0f, NAN, 0.0f);
	const nootdoa_xband_res_t bad_ppb = nootdoa_xband_rstd(1, 0.0f, 1200001, 0.0f, 2400001, 0.0f, 240.0, 1e9f);
	assert(!bad_toa.valid && !bad_clock.valid && !bad_ppb.valid);
	assert(bad_toa.xband_rstd_ns == 0.0f && bad_clock.bracket_ms == 0.0f);

	assert(nootdoa_freq_to_earfcn(1930000u) == 600u);
	assert(nootdoa_freq_to_earfcn(1989900u) == 1199u);
	assert(nootdoa_freq_to_earfcn(1879900u) == 1949u);
	assert(nootdoa_freq_to_earfcn(2689900u) == 41589u);
	assert(nootdoa_freq_to_earfcn(2199900u) == 67335u);
	assert(nootdoa_freq_to_earfcn(1990000u) == 0u);
	assert(nootdoa_freq_to_earfcn(1880000u) == 0u);
	assert(nootdoa_freq_to_earfcn(2690000u) == 0u);
	assert(nootdoa_freq_to_earfcn(2200000u) == 0u);
	assert(nootdoa_freq_to_earfcn(1937550u) == 0u);
	printf("[TEST 9] public API rejects invalid sizes, timing inputs, and off-grid frequencies OK\n");
}

int main(void)
{
	static nootdoa_ws_t ws;
	nootdoa_init(&ws);
	test1_fft_gold_pss_sss_unit(&ws);
	test2_coch_sic_two_cells_same_nid2(&ws);
	test3_coch_sic_three_cells_mixed(&ws);
	test4_tdd_nlos_leading_edge(&ws);
	test5_prs_detect_and_absent(&ws);
	test6_single_cell_multipath_zero_ghosts(&ws);
	test7_xband_pingpong_rstd_closure();
	test8_fault_injections(&ws);
	test9_public_api_boundaries(&ws);
	printf("ALL NOOTDOA TESTS PASSED\n");
	return 0;
}
