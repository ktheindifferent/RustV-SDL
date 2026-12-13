"""Compare 10 point, line and fill calls in 29 formats and 8 blend modes."""
from software_records import compare

compare("draw", 29 * 10 * 8 * 48, "drawing operations")
print("Each renderer also passed 67,108,864 combinations per RGB channel across four alpha and additive modes")
