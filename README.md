# RustV-SDL

A private downstream port of SDL3 for RustV and LanternEngine. This is an independent project. It contains a complete, unmodified SDL source snapshot alongside the RustV implementation. Changes here are for this fork only.

## Reproduce the baseline

The [upstream tree](upstream) is [SDL 3.4.14](https://github.com/libsdl-org/SDL/tree/147a8ee32dbf9ac02f3794964490687b6bbda1bc), the release in the engine's locked source package. The source license and author credits are in [LICENSE.txt](upstream/LICENSE.txt) and [CREDITS.md](upstream/CREDITS.md). Keep the [upstream contributor policy](upstream/AGENTS.md) with the snapshot. The RustV implementation is maintained separately and stays out of upstream contributions.

```sh
git rev-parse HEAD:upstream
# 727f1804f6c7ca819501f20a402a6e4f821272e9
cmake -S upstream -B build/reference -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DSDL_X11_XTEST=OFF \
  -DSDL_TESTS=ON -DSDL_SHARED=ON -DSDL_EXAMPLES=OFF
cmake --build build/reference --target testautomation
(cd build/reference && SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy \
  ./test/testautomation --filter Rect --seed RVSDL3414)
```

The SDK uses static SDL3 on Linux. For the reference tests a shared build also provides a way to compare two independent implementations from a single test program. No LanternEngine or application sources are needed to build the reference library.
