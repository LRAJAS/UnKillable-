# Pre-Production Electrical, Thermal & DFM Audit

This document summarizes the pre-fabrication verification performed on both the **Standard (`56.0 × 85.0 mm`)** and **Compact (`53.5 × 81.0 mm`)** editions of **PiFusion-IO "Unkillable"**.

## 1. Automated Verification Summary
- **KiCad 10 Native DRC (Standard):** `0 violations`, `0 unconnected items`
- **KiCad 10 Native DRC (Compact):** `0 violations`, `0 unconnected items`
- **KiCad 10 Native ERC (Schematic):** `0 errors`
- **Critical `B.Cu` EMI Keepouts:** `10 / 10 CLEAN` (`J1, F1, Q1, D1, D2, D4, L1, L2, U3, Y1`)
- **90 Ω USB-C Differential Pair:** `F.Cu` only, `0 vias`, intra-pair skew `< 0.18 mm` (Compact) / `< 0.03 mm` (Standard)
- **DFM (JLCPCB / PCBWay 4-Layer Standard):**
  - Min trace width: `0.130 mm` (`≥ 0.090 mm` spec)
  - Min via drill / diameter: `0.250 mm / 0.450 mm` (`≥ 0.150 / 0.250 mm` spec)
  - Min annular ring: `0.100 mm` (`≥ 0.075 mm` spec)

## 2. Critical Assembly & Bring-Up Notes (Read Before Powering On!)
1. **Strict `5.0 V` Supply Limit (`4.5–5.5 V`):**
   - `D1` (`SMAJ5.0A`) begins clamping at `6.4 V` and `U3` (`AP2112K-3.3`) has an absolute maximum rating of `6.0–6.5 V`.
   - Do **not** apply `12 V` or multi-cell LiPo voltages directly to `J1`.
2. **Recommended Fuse (`F1`) Selection — Use `1.0 A` PTC:**
   - Replace the nominal `3 A` fuse with a **`1.0 A` (750 mA–1.0 A hold) 1812 PTC resettable fuse** so downstream shorts trip the fuse well before `0.18–0.25 mm` internal/compact power traces overheat (IPC-2152).
3. **RP2350B Internal 1.1 V Buck Inductor (`L2`):**
   - Populate `L2` with a **`3.3 µH` `0805` (2012) shielded power inductor rated `Isat ≥ 1.0 A`, `DCR ≤ 130 mΩ`** (per Raspberry Pi RP2350 hardware design guidelines) to prevent core saturation under load spikes.
4. **3.3 V LDO Thermal Budget (`U3`, `AP2112K-3.3`, SOT-23-5):**
   - At `5.0 V` input ($\theta_{JA} \approx 200^\circ\text{C/W}$), keep total continuous `+3V3` current draw (MCU + external header loads) **`≤ 300 mA`** ($P_D \le 0.51\text{ W}$).
5. **Blue User LED (`D5`) Polarity Note:**
   - On Rev 1.0, `D5` (`LED_0603_1608Metric`) has Pad 1 (Cathode) on `GPIO25` and Pad 2 (Anode) on `R10 -> GND`. Populate `D5` rotated **`180°`** during assembly (or rework in Rev 1.1) so it illuminates normally when `GPIO25` is driven high.
6. **Current Measurement Jumper (`JP_MEAS`):**
   - `JP_MEAS` is wired in series between `V_SYS` and `U3` VIN. A `2.54 mm` jumper shunt (or inline ammeter) **must be installed** on `JP_MEAS` for the board to power on.
7. **12 MHz Crystal (`Y1`) Selection:**
   - Use a `12 MHz` `3225` crystal with **`C_L = 12 pF`** (`drive ≥ 100 µW`) and `18–20 pF` load capacitors (`C8`, `C9`).
