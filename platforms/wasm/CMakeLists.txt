add_executable(fortuna main.c ${FORTUNA_SRC}/output/wasm/output_wasm.c)
target_include_directories(fortuna PRIVATE ${FORTUNA_SRC})
target_link_libraries(fortuna PRIVATE fortuna_skeleton fortuna_framebuffer)
fortuna_warnings(fortuna)
set_target_properties(fortuna PROPERTIES SUFFIX ".html")
target_link_options(fortuna PRIVATE
    --shell-file ${CMAKE_CURRENT_SOURCE_DIR}/shell.html
    -sALLOW_MEMORY_GROWTH=1)
set_property(TARGET fortuna APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/shell.html)
