# PC / host tools.

# Talks to the card over Linux spidev (the bench Raspberry Pi).
if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(fortuna-host fortuna-host/main.c)
    target_link_libraries(fortuna-host PRIVATE fortuna_client)
    fortuna_warnings(fortuna-host)
endif ()
