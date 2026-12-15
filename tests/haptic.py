"""Compare virtual haptic devices, gain limits and both SDL rumble modes."""
from pathlib import Path
import re

from input_trace import compare

# The virtual joystick goes through SDL's normal haptic dispatch. Redirect
# just the HID backend to a recorder and keep the rest of the library intact.
source = Path(__file__).with_suffix(".c").read_text(encoding="utf-8")
names = sorted(set(re.findall(r"\b__wrap_(SDL_HIDAPI_\w+)\(", source)))
assert len(names) == 16
link = [f"-Wl,--wrap={name}" for name in names]
record, data = compare("haptic", __doc__, link=link, row="=H")
levels, gains = 2 * 65540, 2 * 101 * 103
assert len(data) == (levels + gains) * record.size
print(f"Six opens, {levels:,} rumble levels and {gains:,} gain settings matched")
