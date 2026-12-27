# Build and source tools

[client.py](client.py) compiles a native client against a configured
RustV-SDL build. [android_apk.py](android_apk.py) connects that client to
the [RustV Android packager](../bindings/android/package.rv). [cargo.sh](cargo.sh) and [cross.sh](cross.sh) support the SDK
and cross-build workflows in the [direct guide](../docs/direct.md).

[bindings.py](bindings.py) prepares client declarations. The case-folding,
GPU shader and Wayland generators accept `--check` to compare the checked-in
files with their source tables.
