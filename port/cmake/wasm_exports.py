"""Apply EMSCRIPTEN_KEEPALIVE to RustV definitions in a relocatable Wasm object.

The browser calls these functions from JavaScript, outside the native call
graph. A plain exported name is insufficient for wasm-ld to retain them.
Also restore the Emscripten names of data segments containing inline JS
and library dependencies. Only linking metadata changes. Code, data and
relocations stay byte-identical.
"""

from io import BytesIO
from pathlib import Path
import sys

EXPORTED = 0x20
NO_STRIP = 0x80
UNDEFINED = 0x10
EXPLICIT_NAME = 0x40
LOCAL = 0x02


def read(stream, count):
    data = stream.read(count)
    if len(data) != count:
        raise ValueError("Truncated Wasm object")
    return data


def uint(stream):
    value = 0
    for shift in range(0, 35, 7):
        byte = read(stream, 1)[0]
        value |= (byte & 127) << shift
        if byte < 128 and value < 1 << 32:
            return value
    raise ValueError("Invalid Wasm u32")


def encode(value):
    out = bytearray()
    while value >= 128:
        out.append(128 | (value & 127))
        value >>= 7
    out.append(value)
    return bytes(out)


def string(stream):
    return read(stream, uint(stream))


def record(tag, payload):
    return tag + encode(len(payload)) + payload


def table(payload, requested, found):
    stream = BytesIO(payload)
    out = bytearray()
    cursor = 0
    for _ in range(uint(stream)):
        kind = read(stream, 1)[0]
        start = stream.tell()
        flags = uint(stream)
        end = stream.tell()
        if kind == 1:  # Data symbols have a name and an optional segment range.
            string(stream)
            if not flags & UNDEFINED:
                for _ in range(3):
                    uint(stream)
        elif kind == 3:  # Section
            uint(stream)
        elif kind in (0, 2, 4, 5):  # Function, global, tag or table
            uint(stream)
            if flags & UNDEFINED and not flags & EXPLICIT_NAME:
                continue
            name = string(stream)
            if kind == 0 and name in requested:
                if name in found or flags & (UNDEFINED | LOCAL):
                    raise ValueError(f"Expected one external definition of {name!r}")
                found.add(name)
                out.extend(payload[cursor:start])
                out.extend(encode(flags | EXPORTED | NO_STRIP))
                cursor = end
        else:
            raise ValueError(f"Unknown Wasm symbol kind {kind}")
    if stream.read(1):
        raise ValueError("Unexpected bytes after the Wasm symbol table")
    out.extend(payload[cursor:])
    return out


def segments(payload):
    """Tag the RustV statics consumed by the Emscripten post-link step."""
    stream = BytesIO(payload)
    count = uint(stream)
    out = bytearray(encode(count))
    for _ in range(count):
        label = string(stream)
        alignment, flags = uint(stream), uint(stream)
        if b"__rustv_em_asm_" in label:
            label = b"em_asm"
        elif label.startswith(b".data.__em_lib_deps_"):
            label = b"em_lib_deps"
        out.extend(record(b"", label))
        out.extend(encode(alignment))
        out.extend(encode(flags))
    if stream.read(1):
        raise ValueError("Invalid Wasm segment table")
    return out


def keepalive(data, names):
    stream = BytesIO(data)
    if read(stream, 8) != b"\0asm\1\0\0\0":
        raise ValueError("Expected a WebAssembly 1.0 object")
    requested = {name.encode() for name in names}
    found = set()
    while tag := stream.read(1):
        start = stream.tell() - 1
        size = uint(stream)
        end = stream.tell() + size
        if end > len(data):
            raise ValueError("Invalid section size")
        if tag != b"\0" or string(stream) != b"linking":
            stream.seek(end)
            continue
        if uint(stream) != 2:
            raise ValueError("Expected version 2 of the Wasm linking section")
        updated = bytearray(b"\x07linking\x02")
        while stream.tell() < end:
            kind = read(stream, 1)
            payload = string(stream)
            if kind == b"\x05":
                payload = segments(payload)
            elif kind == b"\x08":
                payload = table(payload, requested, found)
            updated.extend(record(kind, payload))
        if stream.tell() != end or found != requested:
            raise ValueError(f"Check Wasm linking section. Missing {sorted(requested - found)}")
        return data[:start] + record(tag, updated) + data[end:]
    raise ValueError("Missing Wasm linking section")


if __name__ == "__main__":
    path = Path(sys.argv[1])
    path.write_bytes(keepalive(path.read_bytes(), sys.argv[2:]))
