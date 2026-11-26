"""Monitor auto-brightness: reads lux from the ESP32 (USB serial) and sets the
brightness of every DDC/CI monitor.

Setup (Windows):  pip install pyserial monitorcontrol
Run:              python auto_brightness.py
Close the Arduino Serial Monitor / Plotter first, they hold the COM port.
Ctrl+C restores each monitor's original brightness.
"""
import sys
import time

import serial
from monitorcontrol import get_monitors

# ---------- Settings you can change ----------
PORT = "COM5"
BAUD = 115200
DARK_LUX = 5.0        # at or below this lux -> MIN_PCT
BRIGHT_LUX = 170.0    # at or above this lux -> MAX_PCT (tune for your room)
MIN_PCT = 15          # never go darker than this
MAX_PCT = 100
ALPHA = 0.3           # smoothing: lower = calmer, higher = faster
MIN_CHANGE = 4        # only touch the monitor if the target moved by this many %
MIN_INTERVAL = 5      # ...and at most once every this many seconds
# ---------------------------------------------


def lux_to_pct(lux):
    t = (lux - DARK_LUX) / (BRIGHT_LUX - DARK_LUX)
    t = max(0.0, min(1.0, t))
    return round(MIN_PCT + t * (MAX_PCT - MIN_PCT))


def set_all(monitors, maxes, pct):
    for i, m in enumerate(monitors):
        try:
            with m:
                # each monitor has its own scale (some top out at 50, not 100)
                m.set_luminance(round(pct / 100 * maxes[i]))
        except Exception as e:  # a monitor without DDC/CI, or a KVM in the way
            print(f"  monitor {i}: could not set brightness ({e})")


def read_all(monitors):
    out = {}
    for i, m in enumerate(monitors):
        try:
            with m:
                cur, mx = m.vcp.get_vcp_feature(0x10)   # 0x10 = luminance: (current, maximum)
                out[i] = (cur, mx)
        except Exception:
            pass
    return out


def open_port():
    """Keep trying until the ESP32's COM port is available (not plugged in yet, or busy)."""
    while True:
        try:
            return serial.Serial(PORT, BAUD, timeout=2)
        except serial.SerialException:
            print(f"{PORT} not available, retrying in 5 s...")
            time.sleep(5)


def main():
    monitors = get_monitors()
    if not monitors:
        sys.exit("No DDC/CI monitors found. Enable DDC/CI in each monitor's menu.")
    info = read_all(monitors)
    skipped = len(monitors) - len(info)
    # keep only the monitors that answer DDC/CI, so a stubborn one doesn't spam errors
    monitors = [m for i, m in enumerate(monitors) if i in info]
    info = list(info.values())                       # [(current, max), ...] in the same order
    original = {i: cur for i, (cur, mx) in enumerate(info)}
    maxes = {i: mx for i, (cur, mx) in enumerate(info)}
    print(f"Controlling {len(monitors)} monitor(s), skipping {skipped} without DDC/CI. "
          f"Original brightness: {original}, scale maximums: {maxes}")

    ser = open_port()
    ema = None
    current = None
    last_write = 0.0
    try:
        while True:
            try:
                line = ser.readline().decode(errors="ignore").strip()
            except serial.SerialException:   # USB dropped (sleep/wake, cable): reconnect
                print("Serial connection lost, reconnecting...")
                ser.close()
                ser = open_port()
                continue
            if not line.startswith("LUX:"):
                continue
            try:
                lux = float(line[4:])
            except ValueError:
                continue
            ema = lux if ema is None else ema + ALPHA * (lux - ema)
            target = lux_to_pct(ema)
            now = time.time()
            if current is None or (abs(target - current) >= MIN_CHANGE
                                   and now - last_write >= MIN_INTERVAL):
                set_all(monitors, maxes, target)
                current = target
                last_write = now
            print(f"lux {lux:6.1f}  smoothed {ema:6.1f}  target {target:3d}%  monitor {current}%")
    except KeyboardInterrupt:
        pass
    finally:
        for i, m in enumerate(monitors):
            if i in original:
                try:
                    with m:
                        m.set_luminance(original[i])
                except Exception:
                    pass
        print("Restored original brightness.")


if __name__ == "__main__":
    main()
