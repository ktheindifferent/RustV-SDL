"""Compare simulated device discovery through SDL's public joystick API."""
# SPDX-License-Identifier: Zlib
from pathlib import Path

from hid_reports import compare

if __name__ == "__main__":
    compare(Path(__file__).with_suffix(".rv"), 10, 11,
            "USB and Bluetooth discovery, Unicode serials, input, unplug and reconnect matched")
