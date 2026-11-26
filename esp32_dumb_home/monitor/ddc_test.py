"""Check DDC/CI brightness control on every monitor, one by one.
Reads the brightness, sets it to 50 for 3 seconds, then restores it.
Watch which screen changes so you know which monitor is which number.
"""
import time
from monitorcontrol import get_monitors

monitors = get_monitors()
print(f"Found {len(monitors)} monitor(s)")
for i, m in enumerate(monitors):
    try:
        with m:
            orig = m.get_luminance()
            print(f"monitor {i}: brightness {orig}, setting 50 for 3 s, watch which screen changes")
            m.set_luminance(50)
            time.sleep(3)
            m.set_luminance(orig)
            print(f"monitor {i}: OK, restored to {orig}")
    except Exception as e:
        print(f"monitor {i}: DDC/CI failed: {e}")
