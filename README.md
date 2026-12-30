# NoOTDOA

Receive-only **LTE downlink timing and four-pass co-channel successive interference cancellation (SIC)** on ESP32-S3 (`16 MS/s` raw 10-bit IQ, on-board radio). It uses LTE synchronization and cell-specific reference signals plus an experimental positioning reference signal (PRS) detector.

Part of [`P1R4N351/Piranesi-SDR-Suite v15.0.0`](https://github.com/P1R4N351/Piranesi-SDR-Suite). That release reports a decoder footprint of **14,631 B `.text+.rodata` and 0 B `.bss`**. Callers supply the decoder workspace. Output consists of RF, synchronization, timing, and channel measurements.

Version 1.0.1 validates FFT and capture sizes, timing inputs, and the 100 kHz EARFCN raster. The same decoder source is included in [Piranesi-SDR-Suite v15.0.1](https://github.com/P1R4N351/Piranesi-SDR-Suite/releases/tag/v15.0.1).

## Host Verification (`-std=c11 -O2 -Wall -Wextra -Werror -Wconversion -Wno-sign-conversion`)

```sh
make clean && make test
```

The host suite runs nine cases and checks the 60-line limit for decoder functions.

1. `fft_gold_pss_sss_unit`: `fft_err=2.10e-05`, `pss_norm=1.0`
2. `coch_sic_two_cells_same_nid2` *(orthogonal CRS-guided `H_crs_62`)*: `PCI=415 (SIC=32.3 dB) -> PCI=94 RSTD=2474.5 ns (err=0.5 ns)`
3. `coch_sic_three_cells_mixed`: `3/3` unmasked `[12 (0 ns), 218 (1296 ns), 387 (-847 ns)]`
4. `tdd_nlos_leading_edge` *(Hamming-50 25-PRB CRS IFFT)*: `PCI=415 TDD=1 toa_err=3.8 ns, tau=209.2 ns`
5. `prs_ts36211_detect_and_absent`: `ON=19.7 dB (det=1)`, `OFF=1.9 dB (det=0)`
6. `single_cell_multipath_zero_ghosts`: `n=1, SIC=40.9 dB, tau=182.3 ns`
7. `xband_pingpong_rstd_closure`: `rstd=1850.0 ns, d=554.6 m, clos=0.33 ns, odd11=1850.0 ns (clos=-350.0 ns, 0 ppb XTAL), sf_norm=0.000 ns`, invalid inputs rejected
8. `fault_injections_7_of_7`: `7/7` rejected (`0` false cells)
9. `public_api_boundaries`: invalid FFT and capture sizes, invalid timing inputs, and out-of-raster EARFCNs

## Live Dual-Site Results (Bare ESP32-S3, Zero External SDR)

- **Workshop (`SenseCAP Watcher`, `seq=47`, `62.9 s`, `seq_00047_otdoa.json` `2,640 B`):**
  - 5 live LTE carriers locked: `2132.5 MHz` (`PCI=94`, FDD, `28.1 dB`, `SIC=39.0 dB`), `1937.5 MHz` (`PCI=415`, FDD, `27.0 dB`, `SIC=24.2 dB`), `2605.0 MHz` (`PCI=415`, TDD, `28.0 dB`, `SIC=42.4 dB`), `2162.5 MHz` (`PCI=94`, FDD, `26.7 dB`, `SIC=29.6 dB`), and `2120.0 MHz` (`PCI=415`, FDD, `23.0 dB`, `SIC=35.2 dB`).
  - The Band 3 control scan yielded **0 locks in 14 captures**.
  - Same-PCI cross-band timing residuals were **−4.0 ± 7.1 ns** for `2132.5 → 2162.5 MHz` (`PCI 94`) and **−16.1 ± 1.0 ns** for `1937.5 → 2605.0 MHz` (`PCI 415`, FDD to TDD).
  - Four measured triangle closure residuals were `+2.9`, `−5.0`, `−12.4`, and `−4.5 ns`.
- **Home (`M5StickS3`, Bruce restored & verified post-test):**
  - 3 live carriers locked: `1937.5 MHz` (`PCI=156`, FDD, `28.6 dB`, `SIC=42.9 dB`), `2120.0 MHz` (`PCI=156`, FDD, `28.2 dB`, `SIC=20.4 dB`), `2162.5 MHz` (`PCI=193`, FDD, `19.7 dB`, `SIC=16.7 dB`, `tau=86.2 ns`).
  - The Band 3 control scan yielded **0 locks in 14 captures**.
  - The same-PCI pair `2120.0 → 1937.5 MHz` (`PCI 156`) measured **+23.7 ± 1.6 ns**.
  - The `2120 → 1937.5 → 2162.5 MHz` triangle closure was **26.2 ns**.

Pair values are medians and `±` denotes the sample standard deviation of repeated brackets. The archived field binaries preceded the final even-sample median fix, so those medians used the upper middle sample. The [suite dataset](https://github.com/P1R4N351/Piranesi-SDR-Suite/blob/v15.0.0/data/nootdoa_live.json) records capture provenance and counts.

## Scientific Disclosures & Scope Limits

- **Measurement definition.** The API and telemetry field `rstd_ns` report a synchronization-derived timing difference wrapped to the 5 ms PSS half-frame period. TS 36.214 defines RSTD using the closest reference-cell subframe start. The decoder preserves its 5 ms output convention. `range_diff_m` is `c × rstd_ns` and includes any transmit timing offset, propagation bias, and receiver bias. [3GPP TS 36.214 §5.1.12](https://www.etsi.org/deliver/etsi_ts/136200_136299/136214/18.00.00_60/ts_136214v180000p.pdf#page=13)
- **Field validation.** PCI is reused across networks and frequencies. A matching PCI is insufficient to identify a common site or antenna. Triangle closure checks consistency among measured pair differences and cancels stable per-carrier timing offsets. Absolute timing or positioning accuracy requires independently calibrated ground truth.
- **Delay spread.** The 25-PRB, Hamming-50 impulse model gives an approximately 67 ns reference for this estimator. Subtraction in quadrature is an approximation that assumes independent broadening. The measured delay spread also depends on the threshold and observation window.
- **Synthetic coverage.** The field captures measured serving-cell cancellation, multi-band locks, and timing closure. Co-channel neighbor recovery, NLOS leading-edge recovery, and PRS detection passed host-synthetic tests. The PRS test uses a locally generated fixture, and the field captures recorded zero PRS hits.
- **Drift interpolation.** The pre-fix interpolator included whole 5 ms periods in the drift correction. The fix interpolates the residual only. Workshop sequences 46 and 47 are separate field runs, and host test 7 exercises the arithmetic with controlled input.

License: `AGPL-3.0-or-later`.

---

## Receive-Only (Default) vs Opt-In SoftSIM-Gated `RX/TX` Variant (`v1.1.0`)

- **Default build (`-DSDR_ENABLE_TX=OFF`):** 100% receive-only, enforced post-link by `no_tx.cmake` (`0` `esp_sdr_tx_*` / `esp_sdr_dac_*` symbols).
- **Opt-in `RX/TX` build (`-DSDR_ENABLE_TX=ON`):** Links `nootdoa_ta_fusion.{h,c}` and `softsim_gate.{h,c}` (`0 B` static `.data/.bss`, zero compiled-in credentials). All TX operations **fail closed with `-EACCES`** until a valid 130-hex Onomondo/NoModem SoftSIM TLV is loaded into volatile RAM at runtime (e.g., via [`sim2softsim`](https://github.com/P1R4N351/sim2softsim) `uart_load.py`).
- **Capability:** Anchors cross-band RSTD hyperbolic timing differences to serving-cell PRACH→RAR Timing Advance range (`±39.04 m` quantization bin).
- **Measured indoor bench benchmarks (SenseCAP Watcher, ESP32-S3, 8 MB Octal PSRAM, Band 2 / n25 `PCI 156`, `PLMN 302-720`):**
  - 4G LTE B2 (`1937.5 / 1857.5 MHz`): `rar_ta=23–24` (`1,795.6–1,873.7 m`), `0 -> -3646 -> -2460 ppb` (`49–53 °C`), `cal=-4..+9` (`lr=0`), `rar_us=14.30–14.98 ms`, `enc_us=3.07–3.22 ms`, `4/5` `ph=1, ul=1` (`snr=8.7–13.9 dB`). Honest null: `got_ip=false` (`rar_us` alone exceeds `k=1` `13.0 ms` and `k=0` `5.0 ms` budgets).
  - 5G NR n25 (`1975.450 / 1890.320 MHz`): `3/3` SIB1 (`101 B`, CRC `62c6008e`), `3/3` Octal-PSRAM PRACH TX (`gain=12, 15, 17`, `err=0`). Honest null: `rc=-116` (no NR RAR in `ra_win=10`).

```sh
make test tx_test
```
