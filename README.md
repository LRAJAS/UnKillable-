# PiFusion-IO "Unkillable" — Rugged 4-Layer RP2350B Controller

[![KiCad 10](https://img.shields.io/badge/KiCad-10.0-314CB0?logo=kicad&logoColor=white)](https://www.kicad.org/)
[![DRC](https://img.shields.io/badge/DRC-0%20Errors%20%7C%200%20Unconnected-2ea44f)](hardware/compact/drc_report.json)
[![Layers](https://img.shields.io/badge/PCB-4--Layer%20EMI%20Hardened-0969da)](#4-layer-stackup--emiemc-architecture)
[![MCU](https://img.shields.io/badge/MCU-RP2350B%20QFN--80-C51A4A)](#hardware-architecture)
[![License](https://img.shields.io/badge/License-All%20Rights%20Reserved-d73a49)](LICENSE)

**PiFusion-IO "Unkillable"** is a 4-layer, EMI-hardened **Raspberry Pi RP2350B (QFN-80)** embedded controller and flight-computer carrier engineered to survive real-world lab, robotics, and field abuse — featuring reverse-polarity P-MOSFET protection, TVS surge clamping, PTC fusing, LC π-filtering, USB-C / external power OR-ing, and full 48-GPIO breakout.

Two production-verified editions with **100% BOM and schematic parity** are included:
- **Standard Edition (`56.0 × 85.0 mm`)** — generous routing & silkscreen margins
- **Compact Edition (`53.5 × 81.0 mm`, `-9.0%` area)** — tightened to the physical `2.54 mm` header & 4-layer EMI corridor floor with zero rule or keepout compromises

---

## 3D Renders

| Standard Edition (`56.0 × 85.0 mm`) | Compact Edition (`53.5 × 81.0 mm`) |
| :---: | :---: |
| ![PiFusion-IO Unkillable Standard 3D Top](media/Unkillable_Standard_3D_Top.png) | ![PiFusion-IO Unkillable Compact 3D Top](media/Unkillable_Compact_3D_Top.png) |

---

## Hardware Architecture

| Subsystem | Implementation | Key Specs |
| :--- | :--- | :--- |
| **MCU Core** | Raspberry Pi **RP2350B** (`QFN-80`, `0.40 mm` pitch) | Dual Cortex-M33 / Hazard3 RISC-V, **48 GPIOs** (`J_LEFT` + `J_RIGHT`), 4-side 45° parallel ribbon fanout |
| **Non-Volatile Memory** | **W25Q128JVE** (`16 MB` QSPI Flash, WSON-8) | Dedicated `BOOTSEL` (`SW2` + `1 kΩ`) & `10 kΩ` `/QSPI_SS` pull-up |
| **Rugged Power Entry** | `J1` (`5.08 mm` outward-facing terminal) → `F1` PTC → `D1` (`SMAJ5.0A` TVS) → `Q1` (`DMP3013SFV` P-MOSFET, `13 mΩ`) → `L1/C1/C2` LC π-filter | Reverse-polarity protected, ESD/surge clamped, **strict `5.0 V` (`4.5–5.5 V`) input** |
| **Power OR-ing & LDO** | `D4` (`MBRS340` Schottky) + `JP_MEAS` inline current header + `U3` (`AP2112K-3.3`) | Seamless USB-C / `J1` OR-ing without back-feeding host PC; `≤ 300 mA` continuous `+3V3` budget |
| **USB-C & ESD** | Edge-mounted `J4` (`USB4105-GF-A`) + `U4` (`USBLC6-2SC6`) + `5.1 kΩ` CC + `27 Ω` series | `90 Ω` differential pair, **`F.Cu` only, `0` vias**, `< 0.18 mm` intra-pair skew |
| **Analog & Diagnostics** | Ferrite-isolated `ADC_AVDD` (`FB1`/`C11`), `V_SYS` (`100k/20k`) & `VBUS` (`100k/100k`) dividers, `TP_SNIFF` RF/EMI sniffer tap | Safe ADC scaling (`0.83 V` @ 5V `V_SYS`, `2.50 V` @ 5V `VBUS`), dedicated `SWD` (`J3`) & `I2C` (`J_I2C`) headers |
| **User Controls** | `SW1` (`RUN_RESET`), `SW2` (`BOOTSEL`), `SW3` (`USER_BTN` on `GPIO24`) | Hardware `1 ms` RC reset debounce on `/RUN` |

---

## 4-Layer Stackup & EMI/EMC Architecture

- **L1 (`F.Cu`):** Components, high-speed USB-C differential pair (`0` vias), QFN-80 45° fanout, power entry.
- **L2 (`In1.Cu`):** **Solid unbroken `GND` reference plane** across the entire board for minimal return-path loop inductance.
- **L3 (`In2.Cu`):** Split power plane — main `+3V3` copper pour with isolated high-priority `V_SYS` and `+1V1` core islands.
- **L4 (`B.Cu`):** Secondary signal routing with **10/10 critical `B.Cu` EMI keepouts clean** underneath `J1`, `F1`, `Q1`, `D1`, `D2`, `D4`, `L1`, `L2`, `U3`, and `Y1` (including native KiCad Rule Areas under `L1`, `L2`, and `U3`).

---

## Verification & Pre-Production Audit

Both editions pass **KiCad 10 Native DRC (`0 violations, 0 unconnected items`)**, **KiCad 10 ERC (`0 errors`)**, and standard 4-layer fabrication rules (`≥ 0.130 mm` trace, `0.25 / 0.45 mm` vias, `0.100 mm` annular ring).

> **Important before ordering/powering on:** Review [docs/Pre_Production_Audit.md](docs/Pre_Production_Audit.md) for critical bring-up and BOM notes (strict `5.0 V` input limit, `1.0 A` PTC fuse recommendation for `F1`, `3.3 µH ≥ 1 A` shielded power inductor for `L2`, `JP_MEAS` jumper requirement, and `D5` LED `180°` assembly note).

---

## Unified Rev 1.0 Firmware & Live PC Diagnostics (`firmware/` + `tools/`)

Out of the box, Rev 1.0 ships with a unified **RP2350B C/Pico-SDK diagnostic & telemetry firmware** (`firmware/`) paired with a real-time Python viewer (`tools/pifusion_viewer.py`):

1. **Power-Rail "Black Box" Flight Recorder (`blackbox` / `dump`):** Continuous `250 kSPS/ch` DMA capture of `V_SYS` (`ADC0`) + `VBUS` (`ADC1`) into `.noinit` SRAM with early sag trigger (`< 4.55 V`) and crash recovery dumped to the `16 MB` QSPI Flash.
2. **Sub-200 kHz Switching Regulator & Motor Noise Analyzer (`fft [0|1|2]`):** Core 1 `512-point` Radix-2 FFT @ `500 kSPS` streaming live ripple spectra over USB-C to a real-time waterfall dashboard (`python tools/pifusion_viewer.py --demo` to preview without hardware).
3. **Long-Term Field Power Quality Logger (`logger` / `logdump`):** 1 Hz min/max/avg `V_SYS`, `VBUS`, RP2350B die temperature, and reset-event logging to Flash (`> 9 hours` @ 1 Hz or `> 22 days` @ 1/min in the 1 MB ring partition).
4. **Hardware Bring-Up Self-Test (`selftest`):** Validates rail voltages, die temp, `SW3`, and `D5` Blue LED over USB-C CDC.

---

## Repository Structure

```text
UnKillable-/
├── hardware/
│   ├── standard/          # Standard Edition (56.0 x 85.0 mm) KiCad 10 + DRC + fab/ (JLCPCB Gerbers/BOM/CPL)
│   └── compact/           # Compact Edition (53.5 x 81.0 mm) KiCad 10 + DRC + fab/ (JLCPCB Gerbers/BOM/CPL)
├── firmware/              # Unified RP2350B C/Pico-SDK firmware (Black Box, Live FFT, Field Logger, Self-Test)
├── tools/                 # Python live FFT waterfall & Black-Box waveform viewer (with --demo mode)
├── docs/
│   ├── PiFusion_IO_Unkillable_Datasheet.md
│   └── Pre_Production_Audit.md
└── media/
    ├── Unkillable_Standard_3D_Top.png
    └── Unkillable_Compact_3D_Top.png
```

## Documentation
- **Product Datasheet:** [docs/PiFusion_IO_Unkillable_Datasheet.md](docs/PiFusion_IO_Unkillable_Datasheet.md)
- **Pre-Production Audit & Bring-Up Checklist:** [docs/Pre_Production_Audit.md](docs/Pre_Production_Audit.md)

---

## License & Copyright

**Copyright © 2026 LRAJAS (PiFusion-IO). All Rights Reserved.**

All hardware designs, schematics, PCB layouts, 3D renders, and documentation in this repository are proprietary. No permission is granted to copy, modify, fabricate, distribute, or sell any part of this design without prior express written permission from the author. See [LICENSE](LICENSE) for full terms.
