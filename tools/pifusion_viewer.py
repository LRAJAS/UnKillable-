#!/usr/bin/env python3
"""
PiFusion-IO "Unkillable" Rev 1.0 — 3-Panel Pro Diagnostic & Black-Box Viewer
Usage:
  Live hardware mode:  python pifusion_viewer.py --port COM5 --mode fft --ch 0
  Black-Box download:  python pifusion_viewer.py --port COM5 --mode dump
  Demo mode (no PCB):  python pifusion_viewer.py --demo
"""
import argparse
import math
import time
import numpy as np
import matplotlib.pyplot as plt
from matplotlib.animation import FuncAnimation

try:
    import serial
except ImportError:
    serial = None

SAG_THRESHOLD_V = 4.55
HIGH_RIPPLE_MV = 50.0


def parse_fft_line(line: str):
    parts = line.strip().split(",")
    if len(parts) < 10 or parts[0] != "FFT":
        return None
    ch = int(parts[1])
    fs = float(parts[2])
    vdc = float(parts[3])
    vpp = float(parts[4])
    bins_mv = np.array([float(x) for x in parts[5:]], dtype=np.float32)
    freqs_khz = np.arange(1, len(bins_mv) + 1) * (fs / 512.0) / 1000.0
    return ch, vdc, vpp, freqs_khz, bins_mv


def demo_fft_frame(t: float):
    freqs_khz = np.arange(1, 206) * (500000.0 / 512.0) / 1000.0
    noise = np.random.uniform(0.4, 1.2, size=len(freqs_khz))
    # Simulated 48 kHz BLDC ESC PWM + 2nd harmonic + 125 kHz buck ripple
    esc_f = 48.0 + 2.5 * math.sin(t * 0.7)
    buck_f = 125.0
    spec = noise + 22.0 * np.exp(-0.5 * ((freqs_khz - esc_f) / 1.4) ** 2)
    spec += 9.5 * np.exp(-0.5 * ((freqs_khz - esc_f * 2.0) / 1.6) ** 2)
    spec += 15.0 * np.exp(-0.5 * ((freqs_khz - buck_f) / 1.8) ** 2)
    vdc = 4.96 - 0.04 * abs(math.sin(t * 0.5))
    vpp = 45.0 + 18.0 * abs(math.sin(t * 0.7))
    return 0, vdc, vpp, freqs_khz, spec


def find_top_two_peaks(freqs_khz: np.ndarray, bins_mv: np.ndarray, min_sep_khz: float = 12.0):
    if len(bins_mv) == 0:
        return []
    p1 = int(np.argmax(bins_mv))
    peaks = [(float(freqs_khz[p1]), float(bins_mv[p1]))]
    mask = np.abs(freqs_khz - freqs_khz[p1]) >= min_sep_khz
    if np.any(mask):
        masked = np.where(mask, bins_mv, -1.0)
        p2 = int(np.argmax(masked))
        if masked[p2] > 2.0:
            peaks.append((float(freqs_khz[p2]), float(bins_mv[p2])))
    return peaks


def run_fft_viewer(port: str, baud: int, ch: int, demo: bool):
    ser = None
    if not demo:
        if serial is None:
            raise RuntimeError("Install pyserial: pip install pyserial")
        ser = serial.Serial(port, baud, timeout=1.0)
        time.sleep(0.5)
        ser.write(f"fft {ch}\n".encode())

    history_len = 80
    freqs_khz = np.arange(1, 206) * (500000.0 / 512.0) / 1000.0
    waterfall = np.zeros((history_len, len(freqs_khz)), dtype=np.float32)
    v_hist = np.full(history_len, 5.00, dtype=np.float32)
    v_min_hist = np.full(history_len, 4.98, dtype=np.float32)
    v_max_hist = np.full(history_len, 5.02, dtype=np.float32)
    x_frames = np.arange(-history_len + 1, 1)

    plt.style.use("dark_background")
    fig, (ax_volt, ax_spec, ax_wf) = plt.subplots(
        3, 1, figsize=(11.5, 8.5), gridspec_kw={"height_ratios": [0.85, 1.05, 1.15]}
    )
    fig.canvas.manager.set_window_title(
        "PiFusion-IO 'Unkillable' — Live Power Rail, Spectrum & Waterfall"
    )

    # Panel 1: Live Rail Voltage Strip + Health Status Badge
    (line_vdc,) = ax_volt.plot(x_frames, v_hist, color="#00e676", lw=1.8, label="V_DC (Average)")
    band_vpp = ax_volt.fill_between(
        x_frames, v_min_hist, v_max_hist, color="#00e676", alpha=0.22, label="V_pp Ripple Envelope"
    )
    ax_volt.axhline(
        SAG_THRESHOLD_V, color="#ff5252", ls="--", lw=1.2, label=f"Sag Alarm ({SAG_THRESHOLD_V:.2f} V)"
    )
    ax_volt.set_xlim(x_frames[0], 0)
    ax_volt.set_ylim(4.30, 5.35)
    ax_volt.set_ylabel("Rail Voltage (V)")
    ax_volt.grid(True, alpha=0.25)
    ax_volt.legend(loc="lower left", fontsize=8, ncol=3)
    status_badge = ax_volt.text(
        0.99, 0.88, "CONNECTING...",
        transform=ax_volt.transAxes, ha="right", va="top",
        fontsize=10, fontweight="bold", color="#111111",
        bbox=dict(boxstyle="round,pad=0.35", facecolor="#b0bec5", edgecolor="none")
    )
    volt_title = ax_volt.set_title("PiFusion-IO 'Unkillable' — Waiting for telemetry...")

    # Panel 2: Live 0-200 kHz Spectrum with Auto-Labeled Top 2 Peaks
    (line_spec,) = ax_spec.plot(freqs_khz, np.zeros_like(freqs_khz), color="#00e5ff", lw=1.4)
    ax_spec.set_xlim(0, 200)
    ax_spec.set_ylim(0, 35)
    ax_spec.set_ylabel("Ripple Amplitude (mV)")
    ax_spec.grid(True, alpha=0.25)
    ax_spec.set_title("Sub-200 kHz Switching Regulator & Motor/ESC Noise Spectrum")
    peak_annots = [
        ax_spec.annotate(
            "", xy=(0, 0), xytext=(0, 8), textcoords="offset points",
            ha="center", fontsize=8.5, fontweight="bold", color="#ffd54f",
            arrowprops=dict(arrowstyle="->", color="#ffd54f", lw=0.9), visible=False
        )
        for _ in range(2)
    ]

    # Panel 3: Inferno Waterfall Spectrogram
    img_wf = ax_wf.imshow(
        waterfall, aspect="auto", origin="lower",
        extent=[freqs_khz[0], freqs_khz[-1], 0, history_len],
        cmap="inferno", vmin=0, vmax=25
    )
    ax_wf.set_xlabel("Frequency (kHz)  [500 kSPS ADC, Clean Band < 200 kHz]")
    ax_wf.set_ylabel("History (Frames)")
    fig.colorbar(img_wf, ax=ax_wf, label="Ripple (mV)")

    t0 = time.time()

    def update(_):
        nonlocal waterfall, v_hist, v_min_hist, v_max_hist, band_vpp
        if demo:
            frame = demo_fft_frame(time.time() - t0)
        else:
            raw = ser.readline().decode(errors="ignore")
            frame = parse_fft_line(raw)
        if frame is None:
            return line_vdc, line_spec, img_wf

        c, vdc, vpp, f_khz, bins_mv = frame

        # Update Panel 1 (Voltage strip + Status Badge)
        half_vpp_v = (vpp / 1000.0) * 0.5
        v_hist = np.roll(v_hist, -1)
        v_min_hist = np.roll(v_min_hist, -1)
        v_max_hist = np.roll(v_max_hist, -1)
        v_hist[-1] = vdc
        v_min_hist[-1] = vdc - half_vpp_v
        v_max_hist[-1] = vdc + half_vpp_v

        line_vdc.set_ydata(v_hist)
        band_vpp.remove()
        band_vpp = ax_volt.fill_between(x_frames, v_min_hist, v_max_hist, color="#00e676", alpha=0.22)
        ax_volt.set_ylim(min(4.30, float(np.min(v_min_hist)) - 0.10), max(5.35, float(np.max(v_max_hist)) + 0.10))

        if (vdc - half_vpp_v) < SAG_THRESHOLD_V:
            badge_txt, badge_col = "SAG ALARM", "#ff5252"
        elif vpp > HIGH_RIPPLE_MV:
            badge_txt, badge_col = "HIGH RIPPLE", "#ffb300"
        else:
            badge_txt, badge_col = "RAIL CLEAN", "#00e676"
        status_badge.set_text(f" {badge_txt} ")
        status_badge.get_bbox_patch().set_facecolor(badge_col)
        volt_title.set_text(
            f"Live Rail Monitor | ADC{c} | V_DC = {vdc:.3f} V | Ripple V_pp = {vpp:.1f} mV"
            + ("  [DEMO MODE]" if demo else "")
        )

        # Update Panel 2 (Spectrum + Top 2 Peak Labels)
        line_spec.set_ydata(bins_mv)
        ymax = max(30.0, float(np.max(bins_mv)) * 1.32)
        ax_spec.set_ylim(0, ymax)
        peaks = find_top_two_peaks(f_khz, bins_mv)
        for idx, ann in enumerate(peak_annots):
            if idx < len(peaks):
                pf, pmv = peaks[idx]
                ann.xy = (pf, pmv)
                ann.set_text(f"{pf:.1f} kHz ({pmv:.1f} mV)")
                ann.set_visible(True)
            else:
                ann.set_visible(False)

        # Update Panel 3 (Waterfall)
        waterfall = np.roll(waterfall, -1, axis=0)
        waterfall[-1, :] = bins_mv
        img_wf.set_data(waterfall)
        return line_vdc, line_spec, img_wf

    _ani = FuncAnimation(fig, update, interval=50, blit=False, cache_frame_data=False)
    plt.tight_layout()
    plt.show()
    if ser:
        ser.write(b"stop\n")
        ser.close()


def run_blackbox_dump(port: str, baud: int):
    if serial is None:
        raise RuntimeError("Install pyserial: pip install pyserial")
    ser = serial.Serial(port, baud, timeout=2.0)
    time.sleep(0.4)
    ser.write(b"dump\n")
    idx, vsys, vbus = [], [], []
    header = ""
    while True:
        line = ser.readline().decode(errors="ignore").strip()
        if not line:
            break
        if line.startswith("BB_BEGIN"):
            header = line
        elif line == "BB_END":
            break
        elif header:
            parts = line.split(",")
            if len(parts) == 3:
                idx.append(int(parts[0]) / 250.0)  # ms @ 250 kSPS
                vsys.append(float(parts[1]))
                vbus.append(float(parts[2]))
    ser.close()
    if not idx:
        print("No Black-Box waveform captured in Flash.")
        return
    plt.style.use("dark_background")
    fig, ax = plt.subplots(figsize=(11, 5))
    ax.plot(idx, vsys, label="V_SYS (ADC0)", color="#00e5ff", lw=1.2)
    ax.plot(idx, vbus, label="VBUS_USB (ADC1)", color="#ffab40", lw=1.0, alpha=0.85)
    ax.axhline(SAG_THRESHOLD_V, color="#ff5252", ls="--", lw=1.0, label=f"Sag Trigger ({SAG_THRESHOLD_V:.2f} V)")
    ax.set_xlabel("Time (ms)  [250 kSPS/ch]")
    ax.set_ylabel("Rail Voltage (V)")
    ax.set_title(f"PiFusion-IO Black-Box Capture — {header}")
    ax.grid(True, alpha=0.25)
    ax.legend()
    plt.tight_layout()
    plt.show()


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description="PiFusion-IO Unkillable Live FFT & Black-Box Viewer")
    ap.add_argument("--port", default="COM5", help="USB-C CDC serial port")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--mode", choices=["fft", "dump"], default="fft")
    ap.add_argument("--ch", type=int, default=0, choices=[0, 1, 2], help="ADC channel (0=V_SYS, 1=VBUS, 2=TP_SNIFF)")
    ap.add_argument("--demo", action="store_true", help="Run synthetic live FFT waterfall without hardware")
    args = ap.parse_args()
    if args.mode == "dump" and not args.demo:
        run_blackbox_dump(args.port, args.baud)
    else:
        run_fft_viewer(args.port, args.baud, args.ch, args.demo)
