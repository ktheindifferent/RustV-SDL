"""Compare camera scaling and conversion, queue saturation and frame release."""
from input_trace import compare

record, data = compare("camera", __doc__)
opens, closes, images, frames, releases, pixels, *_ = record.unpack(data[-record.size:])
assert opens == closes == 24
assert frames == releases == 624
assert images == 480
assert pixels == 160 * (20 * 12 + 7 * 5 + 37 * 19)
rows = sum(h * ((w + 11) // 12) for w, h in ((20, 12), (7, 5), (37, 19)))
assert len(data) == (rows * 160 + images + 1) * record.size
print(f"{opens} opens, {images} images, {pixels:,} pixels and {releases} releases matched")
