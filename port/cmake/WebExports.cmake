# SDL entry points that must survive WebAssembly dead-code elimination.
set(rv_web_flags)
set(rustv_web_runtime_keepalive
    CallSDLEmscriptenMainFunction Emscripten_HandleLockKeysCheck
    Emscripten_HandleMouseButtonUpGlobal Emscripten_HandlePointerEnter
    Emscripten_HandlePointerGeneric Emscripten_HandlePointerLeave
    Emscripten_SendDragCompleteEvent Emscripten_SendDragEvent
    Emscripten_SendDragFileEvent Emscripten_SendDragTextEvent
    Emscripten_SendSystemThemeChangedEvent SDL_calloc SDL_free SDL_malloc
    SDL_realloc requestFullscreenThroughSDL)
if(rv_web_devices)
    list(APPEND rv_web_flags --cfg rv_web_devices)
    list(APPEND rustv_web_runtime_keepalive SDLEmscriptenCameraPermissionOutcome
        SDLEmscriptenThreadIterate)
endif()
list(JOIN rustv_web_runtime_keepalive "," rustv_web_runtime_keepalive)
