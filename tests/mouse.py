"""Compare generated pointer events, polling and subpixel accumulation."""
from input_trace import compare

record, actual = compare("mouse", __doc__)
frames, motions, clicks, wheels, transforms, *_ = record.unpack(actual[-record.size:])
assert frames > 32000 and motions > 30000 and clicks > 8000 and wheels == 18000 and transforms > 8000
assert len(actual) == record.size * (frames + motions + clicks + wheels + 1)
print(f"{frames:,} polls, {motions:,} motions, {clicks:,} button events, {wheels:,} wheel events, "
      f"{transforms:,} custom transforms matched")
