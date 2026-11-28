# Vendored code is compiled without our warning flags.
add_library(stb_image STATIC stb_image.c)
target_include_directories(stb_image PUBLIC ${CMAKE_SOURCE_DIR}/third_party/stb)

# Reference-image comparison (task 10.2).
add_library(fortuna_reference STATIC reference.c)
target_include_directories(fortuna_reference PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(fortuna_reference PRIVATE
    FORTUNA_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/reference")
target_link_libraries(fortuna_reference PUBLIC fortuna_framebuffer stb_image stb_image_write)
fortuna_warnings(fortuna_reference)

function(fortuna_test name)
    add_executable(${name} ${name}.c)
    target_link_libraries(${name} PRIVATE fortuna_test_emulator fortuna_reference)
    fortuna_warnings(${name})
    add_test(NAME ${name} COMMAND ${name} WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endfunction()

fortuna_test(test_skeleton)
fortuna_test(test_framebuffer)
fortuna_test(test_reference)
fortuna_test(test_primitives)
target_link_libraries(test_skeleton PRIVATE fortuna_picture)
fortuna_test(test_comm)
target_link_libraries(test_comm PRIVATE fortuna_client)
fortuna_test(test_draw_commands)
target_link_libraries(test_draw_commands PRIVATE fortuna_client)
fortuna_test(test_fvb)
target_link_libraries(test_fvb PRIVATE fvb_convert)
target_compile_definitions(test_fvb PRIVATE
    FORTUNA_PALETTE_FILE="${CMAKE_SOURCE_DIR}/tools/fvb-convert/fortuna.pal")
fortuna_test(test_fvf)
target_link_libraries(test_fvf PRIVATE fvf_convert)
fortuna_test(test_modes)
target_link_libraries(test_modes PRIVATE fortuna_client)
fortuna_test(test_scroll)
fortuna_test(test_output)
target_link_libraries(test_output PRIVATE fortuna_client)
