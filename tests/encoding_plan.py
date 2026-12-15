"""Compare the portable converter with the pinned SDL built-in implementation."""
# SPDX-License-Identifier: Zlib
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

from slice_probe import ROOT, build_slice_probe

# Linux SDL normally delegates to libc. Select the other branch in an
# isolated test object. No upstream object is linked to the port itself.
REFERENCE = """
#include <stddef.h>
#include "SDL_iconv.c"
size_t sdl_reference(int from, int to, const unsigned char *src, size_t n,
                     unsigned char *dst, size_t size, size_t state[4]) {
    struct SDL_iconv_data_t cd = {from, to};
    const char *in = (const char *)src;
    char *out = (char *)dst;
    size_t left = n, space = size;
    size_t result = SDL_iconv(&cd, &in, &left, &out, &space);
    state[0] = cd.src_fmt;
    state[1] = cd.dst_fmt;
    state[2] = n - left;
    state[3] = size - space;
    return result;
}
"""


def main(compiler):
    with TemporaryDirectory() as work:
        path = Path(work)
        ref = path / "reference.o"
        (path / "SDL_internal.h").write_text("#include <SDL3/SDL.h>\n")
        (path / "reference.c").write_text(REFERENCE)
        subprocess.run([os.environ.get("CC", "cc"), "-O2", "-ffunction-sections", "-fdata-sections",
                        "-I", path, "-I", ROOT / "upstream/include", "-I", ROOT / "upstream/src/stdlib",
                        "-c", path / "reference.c", "-o", ref], check=True)
        program = path / "encoding"
        build_slice_probe(compiler, "encoding_plan", program, link=ref)
        subprocess.run([program], check=True)


if __name__ == "__main__":
    main(Path(sys.argv[1]) if len(sys.argv) > 1 else Path(os.environ["RUSTV_COMPILER"]))
