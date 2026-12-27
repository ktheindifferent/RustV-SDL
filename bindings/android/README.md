# Android client entry

The [manifest](AndroidManifest.xml) and [native entry point](entry.rv)
connect a RustV client to Android. The [RustV packager](package.rv)
accepts a linked `libmain.so` and its matching SDL build. It stages the
activity, sets the minimum SDK from both native ABI notes, checks alignment
and verifies the signed APK. Keep `.note.android.ident` in both libraries.

Follow the [client steps](../../docs/direct.md#build-a-local-android-app)
for a single RustV source file or directory. Use the [linked game steps](../../docs/direct.md#package-a-linked-android-game)
when the application already exports `SDL_main`. Check [native shell
clients](../../docs/direct.md#run-native-android-tests) separately from
activity-based games. An activity test can use `--test-loopback` with a
separate `.test` application ID for a local HTTP fixture on Android 7 or later.
