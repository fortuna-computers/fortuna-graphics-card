function(fortuna_test name)
    add_executable(${name} ${name}.c)
    target_link_libraries(${name} PRIVATE fortuna_test_emulator fortuna_skeleton)
    fortuna_warnings(${name})
    add_test(NAME ${name} COMMAND ${name} WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endfunction()

fortuna_test(test_skeleton)
