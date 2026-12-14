# Supply Cargo's target-specific SDL3 links override for the selected target.
# Make the contents part of Cargo's fingerprint, even if the path is reused.
get_filename_component(directory "${LIBRARY}" DIRECTORY)
if(directory MATCHES "[\n\r\t]")
    message(FATAL_ERROR "Use a single-line build path for the Cargo binding.")
endif()
string(REPLACE "\\" "\\\\" directory "${directory}")
string(REPLACE "\"" "\\\"" directory "${directory}")
file(SHA256 "${LIBRARY}" digest)
function(binding triple import)
    set(env "RUSTV_SDL_LIBRARY_SHA256 = \"${digest}\"")
    if(import)
        file(SHA256 "${import}" implib_digest)
        string(APPEND env ", RUSTV_SDL_IMPORT_SHA256 = \"${implib_digest}\"")
    endif()
    file(APPEND "${CONFIG}.tmp"
        "[target.${triple}.SDL3]\n"
        "rustc-link-search = [\"native=${directory}\"]\n"
        "rustc-link-lib = [\"${KIND}=SDL3\"]\n"
        "rustc-env = { ${env} }\n")
endfunction()

file(WRITE "${CONFIG}.tmp" "# Generated for SDL 3.4.14. Rebuild if the library moves.\n")
binding("${TRIPLE}" "${IMPORT_GNU}")
if(IMPORT_MSVC)
    binding(x86_64-pc-windows-msvc "${IMPORT_MSVC}")
endif()
file(RENAME "${CONFIG}.tmp" "${CONFIG}")
