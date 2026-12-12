"""Compare multi-device, multi-finger input, pressure, cancellation and mouse synthesis."""
from input_trace import compare

record, actual = compare("touch", __doc__)
frames, states, mouse, down, up, motion, cancel, *_ = record.unpack(actual[-record.size:])
assert frames == 16384 and states > 24000 and mouse > 3000
assert down > 10000 and up > 6000 and motion > 9000 and cancel > 3000
assert len(actual) == record.size * (frames + states + mouse + down + up + motion + cancel + 1)
print(f"{frames:,} polls, {states:,} finger states, {mouse:,} mouse events, "
      f"{down:,} downs, {up:,} ups, {motion:,} motions, {cancel:,} cancellations matched")
