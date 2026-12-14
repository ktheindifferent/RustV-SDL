# Supply Cargo's target-specific SDL3 links override for a static archive.
# Make the contents part of Cargo's fingerprint, even if the path is reused.
get_filename_component(directory "${ARCHIVE}" DIRECTORY)
if(directory MATCHES "[\n\r\t]")
    message(FATAL_ERROR "Use a single-line build path for the Cargo binding.")
endif()
string(REPLACE "\\" "\\\\" directory "${directory}")
string(REPLACE "\"" "\\\"" directory "${directory}")
file(SHA256 "${ARCHIVE}" digest)
file(WRITE "${CONFIG}.tmp"
    "# Generated for SDL 3.4.14. Rebuild if the archive moves.\n"
    "[target.${TRIPLE}.SDL3]\n"
    "rustc-link-search = [\"native=${directory}\"]\n"
    "rustc-link-lib = [\"static=SDL3\"]\n"
    "rustc-env = { RUSTV_SDL_ARCHIVE_SHA256 = \"${digest}\" }\n")
file(RENAME "${CONFIG}.tmp" "${CONFIG}")
