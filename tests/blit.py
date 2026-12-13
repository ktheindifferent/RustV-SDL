"""Compare integer and floating point copies for each format pair and blend mode."""
from software_records import compare

compare("blit", 4 * 7 * (30**2 + 48**2) + 3 * 30 * 48, "blits", expect_errors=False)
