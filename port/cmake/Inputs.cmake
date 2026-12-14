# rustc records the exact lowered modules it used, including conditional
# drivers. Track the staged RustV inputs passed to project emit. An edit
# between configuration and compilation can predate the object compiled
# from the previous copy. configure_file updates just the changed inputs.
# RustV recreates its output tree on every emit, so depending on the .rs
# timestamps would unnecessarily recompile unrelated drivers.
file(STRINGS "${INFO}" first LIMIT_COUNT 1)
string(REGEX REPLACE "^.*: " "" names "${first}")
string(REPLACE " " ";" names "${names}")
set(inputs)
foreach(name IN LISTS names)
    if(NOT name MATCHES "^([a-zA-Z0-9_.-]+)\\.rs$")
        message(FATAL_ERROR "Unexpected RustV-SDL module path: ${name}")
    endif()
    set(input "${SOURCE}/${CMAKE_MATCH_1}.rv")
    if(NOT EXISTS "${input}")
        message(FATAL_ERROR "Missing RustV source: ${input}")
    endif()
    list(APPEND inputs "${input}")
endforeach()
if(NOT inputs)
    message(FATAL_ERROR "No RustV sources in ${INFO}")
endif()

function(quote_depfile output path)
    string(REPLACE "$" "$$" path "${path}")
    string(REPLACE "#" "\\#" path "${path}")
    string(REPLACE " " "\\ " path "${path}")
    set(${output} "${path}" PARENT_SCOPE)
endfunction()
quote_depfile(target "${OBJECT}")
set(line "${target}:")
foreach(file IN LISTS inputs)
    quote_depfile(name "${file}")
    string(APPEND line " ${name}")
endforeach()
file(WRITE "${DEPFILE}" "${line}\n")
