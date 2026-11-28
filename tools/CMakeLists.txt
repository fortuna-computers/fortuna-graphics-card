# PC / host tools.

# The skeleton's test picture as commands; tests/test_skeleton uses it too.
add_library(fortuna_picture STATIC fortuna-host/picture.c)
target_include_directories(fortuna_picture PUBLIC fortuna-host)
target_link_libraries(fortuna_picture PUBLIC fortuna_client)
fortuna_warnings(fortuna_picture)

# fortuna-host: runs the skeleton sequence against the card, over TCP (the
# visual emulator) or SPI (Linux spidev, the bench Pi). POSIX only for now.
if (UNIX)
    add_executable(fortuna-host
        fortuna-host/main.c
        fortuna-host/link_spi.c
        fortuna-host/link_tcp.c
        fortuna-host/skeleton.c)
    target_link_libraries(fortuna-host PRIVATE fortuna_client fortuna_picture)
    fortuna_warnings(fortuna-host)
endif ()
