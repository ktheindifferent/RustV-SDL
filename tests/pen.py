"""Compare dual-pen proximity, tip switches, axes, hover and emulated devices."""
from input_trace import compare

record, actual = compare("pen", __doc__)
frames, proximity, tip, motion, axes, buttons, touch, mouse, *_ = record.unpack(actual[-record.size:])
assert frames == 16384 and proximity > 12000 and tip > 14000 and motion > 12000 and axes > 25000
assert buttons > 9500 and mouse > 5000 and touch > 5000
assert len(actual) == record.size * (2 * frames + proximity + tip + motion + axes + buttons + touch + mouse + 10)
print(f"{frames * 2:,} polls, {proximity:,} proximity, {tip:,} tip, {motion:,} motion, {axes:,} axis, "
      f"{buttons:,} button, {touch:,} touch and {mouse:,} mouse events matched")
