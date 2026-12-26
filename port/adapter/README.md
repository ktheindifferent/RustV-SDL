# Native SDL adapters

[abi.rv](abi.rv) connects exported SDL entry points to the native
implementation. Files here use the RustV native profile for ABI types,
pointers, callbacks and platform calls. Arithmetic and buffer operations
that are also useful to the SDK belong in [the portable sources](../src/README.md).

Check [the CMake source lists](../cmake/README.md) to see which implementation
a platform uses. [The implementation notes](../../docs/implementation.md)
describe subsystem behavior. The [ABI tests](../../tests/native_abi.py)
check the native entry points.
