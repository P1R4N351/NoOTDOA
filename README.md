# NoOTDOA

Receive-only **3GPP TS 36.211 §6.10.4 / TS 36.214 Cellular `OTDOA`/`RSTD` Positioning & 4-Pass Co-Channel Successive Interference Cancellation (`SIC`)** engine for bare ESP32-S3 (`16 MS/s` raw 10-bit IQ, zero external SDR, zero GPS).

Part of [`P1R4N351/Piranesi-SDR-Suite v15.0.0`](https://github.com/P1R4N351/Piranesi-SDR-Suite). Strictly receive-only (`NOOTDOA_RX_ONLY=1`), zero `malloc`, **`14,631 B` `.text+.rodata`, `0 B` `.bss`**, NASA Power-of-Ten (`<= 60` lines/fn, zero unbounded `while` loops). Extracts **only public PHY timing/positioning metrics** (`rf_khz`, `earfcn`, `pci`, `nid2`, `nid1`, `is_tdd`, `subframe`, `pass_idx`, `toa_ns`, `rstd_ns`, `range_diff_m`, `pss_rho`, `sss_ratio`, `crs_snr_db`, `crs_rsrp_rel_db`, `sic_cancel_db`, `cfo_hz`, `cfo_ppb`, `tau_rms_ns`, `prs_snr_db`, `prs_detected`, `pdp_db[16]`); zero `MCC/MNC/TAC/CellID/IMSI/TMSI/RNTI` or geographic coordinates.

## Host Verification (`-std=c11 -O2 -Wall -Wextra -Werror -Wconversion -Wno-sign-conversion`)

```sh
make clean && make test
```

`P10_FN_LEN_CHECK bad=0`, `0` `while` loops in `src/nootdoa.c`, **`8/8` PASS**:
1. `fft_gold_pss_sss_unit`: `fft_err=2.10e-05`, `pss_norm=1.0`
2. `coch_sic_two_cells_same_nid2` *(orthogonal CRS-guided `H_crs_62`)*: `PCI=415 (SIC=32.3 dB) -> PCI=94 RSTD=2474.5 ns (err=0.5 ns)`
3. `coch_sic_three_cells_mixed`: `3/3` unmasked `[12 (0 ns), 218 (1296 ns), 387 (-847 ns)]`
4. `tdd_nlos_leading_edge` *(Hamming-50 25-PRB CRS IFFT)*: `PCI=415 TDD=1 toa_err=3.8 ns, tau=209.2 ns`
5. `prs_ts36211_detect_and_absent`: `ON=19.7 dB (det=1)`, `OFF=1.9 dB (det=0)`
6. `single_cell_multipath_zero_ghosts`: `n=1, SIC=40.9 dB, tau=182.3 ns`
7. `xband_pingpong_rstd_closure`: `rstd=1850.0 ns, d=554.6 m, clos=0.33 ns, odd11=1850.0 ns (clos=-350.0 ns, 0 ppb XTAL), sf_norm=0.000 ns`, invalid inputs rejected
8. `fault_injections_7_of_7`: `7/7` rejected (`0` false cells)

## Live Dual-Site Results (Bare ESP32-S3, Zero External SDR)

- **Workshop (`SenseCAP Watcher`, `seq=47`, `62.9 s`, `seq_00047_otdoa.json` `2,640 B`):**
  - 5 live LTE carriers locked matching ground truth: `2132.5 MHz` (`PCI=94`, FDD, `28.1 dB`, `SIC=39.0 dB`), `1937.5 MHz` (`PCI=415`, FDD, `27.0 dB`, `SIC=24.2 dB`), `2605.0 MHz` (`PCI=415`, TDD, `28.0 dB`, `SIC=42.4 dB`), `2162.5 MHz` (`PCI=94`, FDD, `26.7 dB`, `SIC=29.6 dB`), and `2120.0 MHz` (`PCI=415`, FDD, `23.0 dB`, `SIC=35.2 dB`).
  - Band 3 DCS-1800 negative control: **`0/14`** false cells (`ctrl_mr=0.0`).
  - Same-sector zero-baseline cross-band `RSTD`: `2132.5 -> 2162.5` (`PCI 94 -> 94`): **`-4.0 ± 7.1 ns`**; `1937.5 -> 2605.0` (`PCI 415 -> 415`, FDD↔TDD across `667.5 MHz`): **`-16.1 ± 1.0 ns`**.
  - **`4/4` `RTD`-invariant triangle closures:** `+2.9 ns` (`0.87 m`), `-5.0 ns` (`-1.50 m`), `-12.4 ns` (`-3.72 m`), `-4.5 ns` (`-1.35 m`).
- **Home (`M5StickS3`, Bruce restored & verified post-test):**
  - 3 live carriers locked: `1937.5 MHz` (`PCI=156`, FDD, `28.6 dB`, `SIC=42.9 dB`), `2120.0 MHz` (`PCI=156`, FDD, `28.2 dB`, `SIC=20.4 dB`), `2162.5 MHz` (`PCI=193`, FDD, `19.7 dB`, `SIC=16.7 dB`, `tau=86.2 ns`).
  - Band 3 negative control: **`0/14`** false cells (`ctrl_mr=0.0`).
  - Same-sector `2120.0 -> 1937.5` (`PCI 156 -> 156`): **`+23.7 ± 1.6 ns`** (`+7.1 m`).
  - Triangle closure (`2120 -> 1937.5 -> 2162.5`): **`26.2 ns`** (`7.85 m`).

## Scientific Disclosures & Scope Limits

- **`c · RSTD = (d_B - d_A) + c · RTD_{B,A}`:** Without 3GPP LPP (`TS 36.355`) E-SMLC transmit timing assistance (`RTD_{B,A}`), inter-eNodeB `RSTD` includes unknown inter-site/inter-operator timing offset (e.g. Home `PCI 156 -> 193` reports `-7,993.1 ns` even though `PCI=193` is `11.2 dB` weaker with larger `tau_rms`). Only same-sector zero-baseline pairs and `RTD`-invariant triangle closures isolate pure timing accuracy.
- **25-PRB (`4.5 MHz`) Hamming-50 `tau_rms` floor:** Intrinsic impulse-response floor is `~67 ns`; excess multipath spread requires quadrature subtraction `sqrt(max(0, tau_meas^2 - 67.0^2))`.
- **Host-synthetic vs. live:** Serving-cell SIC cancellation (`16.7–53.0 dB`, `0` ghosts), multi-band locks, `0/14` B3 controls, clock closures, and triangle closures are live-verified. Multi-cell co-channel neighbor unmasking (`sic_unmasked=0` indoors), NLOS leading-edge recovery (`TEST 4`), and `TS 36.211 §6.10.4` `PRS` detection (`prs_detected=0` indoors; `0.15–3.75%` hit probability in a `2.88 ms` span for `160–1280 ms` PRS periodicity) are host-synthetic verified only.
- **`ta_interp` fix ablation:** Initial `nootdoa_xband_rstd` interpolated `frac * (n_hf * 5 ms + clos)`, injecting `±1.47–2.50 ms` errors on odd `n_hf` brackets (`seq=46` pre-fix); corrected to `frac * clos` with double-precision `fmod(..., 5e6)`.

License: `AGPL-3.0-or-later`.
