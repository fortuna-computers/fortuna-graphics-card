# Host client library: builds commands, parses events. No transport.
add_library(fortuna_client STATIC fortuna_client.c)
target_include_directories(fortuna_client PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
fortuna_warnings(fortuna_client)
