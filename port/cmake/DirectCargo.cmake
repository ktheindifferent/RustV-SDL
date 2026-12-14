# Supply Cargo's target-specific SDL3 links override for the selected target.
# Make the contents part of Cargo's fingerprint, even if the path is reused.
get_filename_component(directory "${LIBRARY}" DIRECTORY)
if(directory MATCHES "[\n\r\t]")
    message(FATAL_ERROR "Use a single-line build path for the Cargo binding.")
endif()
string(REPLACE "\\" "\\\\" directory "${directory}")
string(REPLACE "\"" "\\\"" directory "${directory}")
file(SHA256 "${LIBRARY}" digest)
file(WRITE "${CONFIG}.tmp"
    "# Generated for SDL 3.4.14. Rebuild if the library moves.\n"
    "[target.${TRIPLE}.SDL3]\n"
    "rustc-link-search = [\"native=${directory}\"]\n"
    "rustc-link-lib = [\"${KIND}=SDL3\"]\n"
    "rustc-env = { RUSTV_SDL_LIBRARY_SHA256 = \"${digest}\" }\n")
file(RENAME "${CONFIG}.tmp" "${CONFIG}")
