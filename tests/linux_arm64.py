"""Keep the ARM64-only invocation available for existing builds."""
# SPDX-License-Identifier: Zlib
from linux_cross import main

if __name__ == "__main__":
    main("ARM64")
