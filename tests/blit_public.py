"""Check the public SDL format conversion, blitting and scaling paths."""
from software_records import compare

compare("blit_public", 47**2 + 2 * 48**2, "public conversions and surface copies", expect_errors=False)
