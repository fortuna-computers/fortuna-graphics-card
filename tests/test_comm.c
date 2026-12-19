// Communication module through the test emulator, with the test as host:
// info query round trip via the client library, event stream, event queue
// overflow, busy threshold, unknown opcodes, resync, and the client parser.
#include "check.h"

#include "comm/comm.h"
#include "comm/comm_core.h"
#include "comm/events.h"
#include "comm/rx_queue.h"
#include "comm_test.h"
#include "fortuna_client.h"
#include "sysinfo/sysinfo.h"

#include <string.h>

enum { INFO_SIZE = 22, ECHO_SIZE = 3 };

static Framebuffer fb;

static void reset_card(void)
{
    CHECK(comm_init(&fb));
}

// Clocks n idle bytes and feeds what comes back to the parser; returns the
// number of events decoded into events[].
static int read_events(size_t n, FcEvent *events, int max)
{
    static uint8_t tx[FORTUNA_EVENT_QUEUE_BYTES];
    static uint8_t rx[FORTUNA_EVENT_QUEUE_BYTES];
    if (n > sizeof tx)
        return -1;
    memset(tx, 0xFF, n);
    comm_test_transfer(tx, rx, n);

    FcParser parser;
    fc_parser_init(&parser);
    int count = 0;
    FcEvent ev;
    for (size_t i = 0; i < n; i++) {
        if (fc_parser_feed(&parser, rx[i], &ev) && count < max)
            events[count++] = ev;
    }
    CHECK(parser.len == 0);   // no event cut off at the end
    return count;
}

static void send_info(int times)
{
    uint8_t cmd[256];
    CHECK(times <= (int)sizeof cmd);
    for (int i = 0; i < times; i++)
        CHECK(fc_info(&cmd[i], 1) == 1);
    comm_test_transfer(cmd, nullptr, (size_t)times);
}

static void test_idle_stream(void)
{
    reset_card();
    uint8_t tx[8] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    uint8_t rx[8] = { 0 };
    comm_test_transfer(tx, rx, sizeof tx);
    for (size_t i = 0; i < sizeof rx; i++)
        CHECK(rx[i] == 0xFF);
    CHECK(!comm_irq());
    CHECK(!comm_busy());
    CHECK(rxq_count() == 0);   // 0xFF is the no-op command
}

static void test_info_round_trip(void)
{
    reset_card();
    uint8_t cmd[4];
    int len = fc_info(cmd, sizeof cmd);
    CHECK(len == 1);
    CHECK(cmd[0] == 0x00);

    uint8_t rx[1] = { 0 };
    comm_test_transfer(cmd, rx, 1);
    CHECK(rx[0] == 0xFF);   // the reply comes in a later transfer
    CHECK(comm_irq());

    FcEvent ev[2];
    CHECK(read_events(40, ev, 2) == 1);
    CHECK(ev[0].type == FC_EV_INFO);
    CHECK(!ev[0].pressed);
    CHECK(ev[0].modifiers == 0);

    SysInfo expected;
    sysinfo_get(&expected);
    const FcInfo *info = &ev[0].info;
    CHECK(info->protocol_version == FC_PROTOCOL_VERSION);
    CHECK(info->mode == 1);         // graphics, single buffer
    CHECK(info->resolution == 0);   // 640x480
    CHECK(info->total_memory == expected.total_memory);
    CHECK(info->available_memory == expected.available_memory);
    CHECK(info->largest_free_block == expected.largest_free_block);
    CHECK(info->resolutions_single == (FC_RES_640X480 | FC_RES_640X240 | FC_RES_320X240));
    CHECK(info->resolutions_double == (FC_RES_640X480 | FC_RES_640X240 | FC_RES_320X240));
    CHECK(!info->keyboard_connected);
    CHECK(!info->mouse_connected);
    CHECK(info->output_type == FC_OUTPUT_EMULATOR);
    CHECK(info->max_spi_clock_khz == 1200);
    CHECK(info->max_windows == 32);   // FORTUNA_GUI_MAX_WINDOWS, root included
    CHECK(ev[0].window == 0 && ev[0].part == FC_PART_CLIENT);
    CHECK(!comm_irq());
}

static void test_info_bytes(void)
{
    // Exact wire layout, independent of the client parser.
    reset_card();
    send_info(1);
    uint8_t tx[INFO_SIZE];
    uint8_t rx[INFO_SIZE];
    memset(tx, 0xFF, sizeof tx);
    comm_test_transfer(tx, rx, sizeof tx);
    CHECK(rx[0] == 3);      // type: info
    CHECK(rx[1] == 0);      // flags
    CHECK(rx[2] == 8);      // protocol version
    CHECK(rx[3] == 0x10);   // graphics single buffer, 640x480
    CHECK(rx[4] == 0x00 && rx[5] == 0x20 && rx[6] == 0x08 && rx[7] == 0x00);   // 520 KiB, little endian
    CHECK(rx[16] == 0x07);   // all three resolutions, single buffer
    CHECK(rx[17] == 0x07);   // and double
    CHECK(rx[18] == (2 << 2 | 1 << 5));   // output type emulator in bits 4..2, window double buffer
    CHECK(rx[19] == 0xB0 && rx[20] == 0x04);   // 1200 kHz, little endian
    CHECK(rx[21] == 32);     // maximum windows, root included
}

static void test_irq_stays_until_event_fully_sent(void)
{
    reset_card();
    send_info(1);
    uint8_t tx[INFO_SIZE - 1];
    memset(tx, 0xFF, sizeof tx);
    comm_test_transfer(tx, nullptr, sizeof tx);
    CHECK(comm_irq());      // one byte still to go
    comm_test_transfer(tx, nullptr, 1);
    CHECK(!comm_irq());
}

static void test_events_back_to_back(void)
{
    reset_card();
    send_info(3);
    FcEvent ev[4];
    CHECK(read_events(3 * INFO_SIZE, ev, 4) == 3);
    for (int i = 0; i < 3; i++)
        CHECK(ev[i].type == FC_EV_INFO);
}

static void test_replies_during_a_command(void)
{
    // A queued event streams out while the host sends its next command.
    reset_card();
    send_info(1);
    uint8_t cmd[INFO_SIZE];
    uint8_t rx[INFO_SIZE];
    memset(cmd, 0x00, sizeof cmd);   // 22 more info queries
    comm_test_transfer(cmd, rx, sizeof cmd);
    CHECK(rx[0] == 3);
    CHECK(rx[19] == 0xB0 && rx[20] == 0x04);   // 1200 kHz, little endian
}

static void test_event_queue_drops_oldest(void)
{
    reset_card();
    // Echo events carry a counter, so the order that survives is visible.
    // Each takes its 3 bytes plus the ring's length byte.
    enum { FIT = FORTUNA_EVENT_QUEUE_BYTES / (ECHO_SIZE + 1) };
    for (int i = 0; i < FIT + 5; i++) {
        uint8_t e[3] = { EVENT_ECHO, event_flags(false, 0), (uint8_t)i };
        CHECK(event_push(e, sizeof e));
    }
    CHECK(events_take_dropped() == 5);

    static FcEvent ev[FIT + 1];
    CHECK(read_events(ECHO_SIZE * (FIT + 1), ev, FIT + 1) == FIT);
    CHECK(ev[0].type == FC_EV_ECHO);
    CHECK(ev[0].echo == 5);   // events 0..4 were dropped
    CHECK(ev[FIT - 1].echo == (uint8_t)(FIT + 4));
}

static void test_event_queue_mixed_sizes(void)
{
    // A big event dropped from a full ring of small ones frees several of
    // them; events of every size come out whole, in order, across the
    // ring's wrap.
    reset_card();
    enum { FIT = FORTUNA_EVENT_QUEUE_BYTES / (ECHO_SIZE + 1) };
    for (int i = 0; i < FIT; i++) {
        uint8_t e[3] = { EVENT_ECHO, event_flags(false, 0), (uint8_t)i };
        CHECK(event_push(e, sizeof e));
    }
    CHECK(events_take_dropped() == 0);
    uint8_t info[INFO_SIZE] = { EVENT_INFO, event_flags(false, 0), FC_PROTOCOL_VERSION };
    CHECK(event_push(info, sizeof info));   // 22 bytes + 1: drops six echoes (6 x 4 = 24)
    CHECK(events_take_dropped() == 6);

    static FcEvent ev[FIT];
    CHECK(read_events(ECHO_SIZE * FIT + INFO_SIZE, ev, FIT) == FIT - 6 + 1);
    CHECK(ev[0].type == FC_EV_ECHO && ev[0].echo == 6);
    CHECK(ev[FIT - 7].type == FC_EV_ECHO && ev[FIT - 7].echo == (uint8_t)(FIT - 1));
    CHECK(ev[FIT - 6].type == FC_EV_INFO && ev[FIT - 6].info.protocol_version == FC_PROTOCOL_VERSION);
    CHECK(!comm_irq());
}

static void test_bad_events_rejected(void)
{
    reset_card();
    uint8_t big[EVENT_MAX_SIZE + 1] = { EVENT_INFO };
    CHECK(!event_push(big, 0));
    CHECK(!event_push(big, 1));   // type and flags at least
    CHECK(!event_push(big, sizeof big));
    CHECK(!comm_irq());
}

static void test_busy_threshold(void)
{
    reset_card();
    // Bytes land in the queue but no command runs (exchange only).
    for (int i = 0; i < RXQ_BUSY_LEVEL - 1; i++)
        comm_spi_exchange(0x00);
    CHECK(!comm_busy());
    comm_spi_exchange(0x00);
    CHECK(comm_busy());

    for (int i = RXQ_BUSY_LEVEL; i < FORTUNA_SPI_QUEUE_SIZE + 3; i++)
        comm_spi_exchange(0x00);
    CHECK(rxq_count() == FORTUNA_SPI_QUEUE_SIZE);
    CHECK(rxq_take_dropped() == 3);

    reset_card();
    CHECK(!comm_busy());
    CHECK(rxq_count() == 0);
}

static void test_unknown_opcode_skipped(void)
{
    reset_card();
    uint8_t cmd[3] = { 0x9E, 0x00, 0xEF };   // reserved, info, reserved
    comm_test_transfer(cmd, nullptr, sizeof cmd);
    CHECK(rxq_count() == 0);
    FcEvent ev[2];
    CHECK(read_events(40, ev, 2) == 1);
    CHECK(ev[0].type == FC_EV_INFO);
}

// A long run of garbage (e.g. a wrong SPI mode) is skipped as a whole, and
// the command after it still runs.
static void test_garbage_run_skipped(void)
{
    reset_card();
    uint8_t cmd[1001];
    memset(cmd, 0xEF, 1000);
    cmd[1000] = 0x00;   // info
    comm_test_transfer(cmd, nullptr, sizeof cmd);
    CHECK(rxq_count() == 0);
    FcEvent ev[2];
    CHECK(read_events(40, ev, 2) == 1);
    CHECK(ev[0].type == FC_EV_INFO);
}

static void test_client_builders(void)
{
    uint8_t buf[1];
    CHECK(fc_info(buf, 0) == -1);
    CHECK(fc_info(nullptr, 10) == -1);
    CHECK(fc_info(buf, 1) == 1);
}

static void test_parser(void)
{
    FcParser p;
    FcEvent ev;
    fc_parser_init(&p);

    CHECK(!fc_parser_feed(&p, 0xFF, &ev));   // idle skipped

    // Echo split across feeds, with modifiers and the pressed bit.
    CHECK(!fc_parser_feed(&p, FC_EV_ECHO, &ev));
    CHECK(!fc_parser_feed(&p, 0x10 | 0x05, &ev));
    CHECK(fc_parser_feed(&p, 0xFF, &ev));    // 0xFF inside an event is data
    CHECK(ev.type == FC_EV_ECHO);
    CHECK(ev.pressed);
    CHECK(ev.modifiers == 0x05);
    CHECK(ev.echo == 0xFF);

    // A type this library doesn't parse (yet): reported, one byte consumed.
    CHECK(fc_parser_feed(&p, 0xA0, &ev));
    CHECK(ev.type == FC_EV_ERROR);
    CHECK(ev.error_byte == 0xA0);
    CHECK(p.len == 0);

    // Mouse coordinates are signed (a grab can go past a window's edge).
    const uint8_t button[] = { FC_EV_MOUSE_BUTTON, 0x10, 0x07, 0x00, FC_PART_FRAME,
                               FC_BUTTON_LEFT, 0xFB, 0xFF, 0x0A, 0x00 };
    bool done = false;
    for (size_t i = 0; i < sizeof button; i++)
        done = fc_parser_feed(&p, button[i], &ev);
    CHECK(done && ev.type == FC_EV_MOUSE_BUTTON && ev.pressed);
    CHECK(ev.window == 7 && ev.part == FC_PART_FRAME);
    CHECK(ev.mouse_button.x == -5 && ev.mouse_button.y == 10);
}

// 0xF3: the byte comes back, after the events queued before it.
static void test_echo(void)
{
    reset_card();
    uint8_t cmd[4];
    CHECK(fc_echo(cmd, sizeof cmd, 0x5A) == 2 && cmd[0] == 0xF3 && cmd[1] == 0x5A);
    CHECK(fc_echo(cmd, 1, 0x5A) == -1);
    int len = fc_info(cmd, sizeof cmd);
    len += fc_echo(cmd + len, sizeof cmd - (size_t)len, 0xFF);   // even the idle byte
    comm_test_transfer(cmd, nullptr, (size_t)len);
    FcEvent ev[3];
    CHECK(read_events(40, ev, 3) == 2);
    CHECK(ev[0].type == FC_EV_INFO);
    CHECK(ev[1].type == FC_EV_ECHO && ev[1].echo == 0xFF);
}

// The host lost sync halfway through a line (0x24 takes 9 parameter bytes):
// after the pulse the next command must start fresh, not be eaten as the
// line's parameters.
static void test_resync_drops_partial_command(void)
{
    reset_card();
    uint8_t partial[4] = { 0x24, 0x10, 0x00, 0x20 };
    comm_test_transfer(partial, nullptr, sizeof partial);
    CHECK(rxq_count() == sizeof partial);   // waiting for the rest
    comm_resync();
    uint8_t cmd[2];
    comm_test_transfer(cmd, nullptr, (size_t)fc_echo(cmd, sizeof cmd, 0x42));
    CHECK(rxq_count() == 0);
    FcEvent ev[2];
    CHECK(read_events(20, ev, 2) == 1);
    CHECK(ev[0].type == FC_EV_ECHO && ev[0].echo == 0x42);
}

// Complete commands received before the pulse but not run yet are dropped
// too; bytes after it are kept, out of the dispatcher's sight until the
// resync is carried out.
static void test_resync_keeps_only_later_bytes(void)
{
    reset_card();
    comm_spi_exchange(0x00);   // info, not run yet
    comm_spi_exchange(0x24);   // the start of a line
    comm_resync();
    comm_spi_exchange(0xF3);   // echo 0x17, after the pulse
    comm_spi_exchange(0x17);
    CHECK(rxq_count() == 2);   // only the bytes before the pulse show
    comm_core_run();
    CHECK(rxq_count() == 0);
    FcEvent ev[2];
    CHECK(read_events(20, ev, 2) == 1);
    CHECK(ev[0].type == FC_EV_ECHO && ev[0].echo == 0x17);
}

// A pulse with nothing queued changes nothing; two pulses before the card
// looks act as one (at the later mark).
static void test_resync_idle_and_twice(void)
{
    reset_card();
    comm_resync();
    comm_core_run();
    comm_spi_exchange(0x24);
    comm_resync();
    comm_spi_exchange(0x24);
    comm_resync();
    comm_spi_exchange(0x00);   // info, after both pulses
    comm_core_run();
    FcEvent ev[2];
    CHECK(read_events(40, ev, 2) == 1);
    CHECK(ev[0].type == FC_EV_INFO);
}

static void test_init_without_framebuffer(void)
{
    CHECK(!comm_init(nullptr));
}

int main(void)
{
    CHECK(fb_init(&fb, 640, 480));
    test_echo();
    test_init_without_framebuffer();
    test_idle_stream();
    test_info_round_trip();
    test_info_bytes();
    test_irq_stays_until_event_fully_sent();
    test_events_back_to_back();
    test_replies_during_a_command();
    test_event_queue_drops_oldest();
    test_event_queue_mixed_sizes();
    test_bad_events_rejected();
    test_busy_threshold();
    test_unknown_opcode_skipped();
    test_resync_drops_partial_command();
    test_resync_keeps_only_later_bytes();
    test_resync_idle_and_twice();
    test_garbage_run_skipped();
    test_client_builders();
    test_parser();
    comm_stop();
    fb_free(&fb);
    return check_exit_code();
}
