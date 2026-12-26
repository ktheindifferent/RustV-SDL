# SDL client bindings

[The native declarations](native/README.md) describe the SDL ABI used by
RustV clients. [Direct.cmake](Direct.cmake) connects those declarations to
a configured SDL library. See [the sdl3-sys license](License.sdl3-sys.md)
for the source of the declarations.

Start with the [example clients](examples/README.md), then choose the
[Android entry point](android/README.md) or [browser shell](web/README.md)
for a packaged application. The [direct build guide](../docs/direct.md)
lists the commands for each target.
