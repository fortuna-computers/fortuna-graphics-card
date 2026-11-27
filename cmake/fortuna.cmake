# Settings shared by the top-level (PC/wasm) project and the Pico 2 project.

set(CMAKE_C_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Warnings for our own code only (not the SDKs or vendored headers).
set(FORTUNA_WARNINGS -Wall -Wextra -Wpedantic -Werror)
function(fortuna_warnings target)
    target_compile_options(${target} PRIVATE ${FORTUNA_WARNINGS})
endfunction()
