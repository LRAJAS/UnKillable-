#!/usr/bin/env python3
"""
PiFusion-IO "Unkillable" Rev 1.0 — Live FFT Waterfall & Black-Box Viewer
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
    # Simulated 48 kHz BLDC ESC PWM + 120 kHz buck ripple + harmonics
    esc_f = 48.0 + 2.5 * math.sin(t * 0.7)
    buck_f = 125.0
    spec = noise + 22.0 * np.exp(-0.5 * ((freqs_khz - esc_f) / 1.4) ** 2)
    spec += 9.5 * np.exp(-0.5 * ((freqs_khz - esc_f * 2.0) / 1.6) ** 2)
    spec += 15.0 * np.exp(-0.5 * ((freqs_khz - buck_f) / 1.8) ** 2)
    vdc = 4.96 - 0.04 * abs(math.sin(t * 0.5))
    vpp = 45.0 + 18.0 * abs(math.sin(t * 0.7))
    return 0, vdc, vpp, freqs_khz, spec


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

    plt.style.use("dark_background")
    fig, (ax_spec, ax_wf) = plt.subplots(2, 1, figsize=(11, 7), gridspec_kw={"height_ratios": [1, 1.2]})
    fig.canvas.manager.set_window_title("PiFusion-IO 'Unkillable' — Sub-200 kHz Ripple & Motor Noise Analyzer")

    (line_spec,) = ax_spec.plot(freqs_khz, np.zeros_like(freqs_khz), color="#00e5ff", lw=1.4)
    ax_spec.set_xlim(0, 200)
    ax_spec.set_ylim(0, 35)
    ax_spec.set_ylabel("Ripple Amplitude (mV)")
    ax_spec.grid(True, alpha=0.25)
    title_txt = ax_spec.set_title("Connecting...")

    img_wf = ax_wf.imshow(
        waterfall, aspect="auto", origin="lower",
        extent=[freqs_khz[0], freqs_khz[-1], 0, history_len],
        cmap="inferno", vmin=0, vmax=25
    )
    ax_wf.set_xlabel("Frequency (kHz)  [500 kSPS ADC, Clean Band < 200 kHz]")
    ax_wf.set_ylabel("History (Frames)")
    fig.colorbar(img_wf, ax=ax_wf, label="mV")

    t0 = time.time()

    def update(_):
        nonlocal waterfall
        frame = None
        if demo:
            frame = demo_fft_frame(time.time() - t0)
        else:
            raw = ser.readline().decode(errors="ignore")
            frame = parse_fft_line(raw)
        if frame is None:
            return line_spec, img_wf
        c, vdc, vpp, f_khz, bins_mv = frame
        line_spec.set_ydata(bins_mv)
        ax_spec.set_ylim(0, max(30.0, float(np.max(bins_mv)) * 1.25))
        peak_idx = int(np.argmax(bins_mv))
        title_txt.set_text(
            f"PiFusion-IO Unkillable | ADC{c} | V_DC={vdc:.3f} V | V_pp={vpp:.1f} mV | "
            f"Peak={bins_mv[peak_idx]:.1f} mV @ {f_khz[peak_idx]:.1f} kHz"
            + ("  [DEMO MODE]" if demo else "")
        )
        waterfall = np.roll(waterfall, -1, axis=0)
        waterfall[-1, :] = bins_mv
        img_wf.set_data(waterfall)
        return line_spec, img_wf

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
    ax.axhline(4.55, color="#ff5252", ls="--", lw=1.0, label="Sag Trigger (4.55 V)")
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
