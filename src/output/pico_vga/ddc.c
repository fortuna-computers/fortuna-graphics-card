// The monitor's EDID over DDC: I2C1 on GP14 (SDA, VGA pin 12) and GP15
// (SCL, VGA pin 15), 4.7 kOhm pull-ups to 3.3 V on the board, read once at
// power-on.
//
// On the bench (A1703-T monitor) the monitor sometimes holds SDA low when no
// transfer is going on, which makes the first transfer time out. So the bus
// is freed first, the standard way: clock SCL until SDA is let go, then send
// a stop.
#include "output/output.h"
#include "ddc.h"

#include <hardware/gpio.h>
#include <hardware/i2c.h>
#include <hardware/sync.h>
#include <pico/stdlib.h>
#include <stdio.h>
#include <string.h>

enum {
    SDA_PIN = 14,
    SCL_PIN = 15,
    EDID_ADDRESS = 0x50,
    I2C_HZ = 100 * 1000,
    WRITE_TIMEOUT_US = 20 * 1000,
    READ_TIMEOUT_US = 50 * 1000,     // 128 bytes take ~12 ms at 100 kHz
    HALF_CLOCK_US = 5,
};

static uint8_t edid[EDID_SIZE];
static bool edid_ok;

// Open drain by hand: a pin is either driven low or let go (pulled up).
static void line_low(unsigned pin)
{
    gpio_set_dir(pin, GPIO_OUT);
    sleep_us(HALF_CLOCK_US);
}

static void line_release(unsigned pin)
{
    gpio_set_dir(pin, GPIO_IN);
    sleep_us(HALF_CLOCK_US);
}

// Up to 9 clocks (one byte and its ack) let a device stuck mid-byte finish
// and let go of SDA; then a stop (SDA rising while SCL is high).
static void free_bus(void)
{
    static const unsigned pins[] = { SDA_PIN, SCL_PIN };
    for (int i = 0; i < 2; i++) {
        unsigned pin = pins[i];
        gpio_init(pin);
        gpio_pull_up(pin);     // on top of the board's, harmless
        gpio_put(pin, false);  // driven low whenever it is an output
    }
    sleep_us(HALF_CLOCK_US);
    for (int i = 0; i < 9 && !gpio_get(SDA_PIN); i++) {
        line_low(SCL_PIN);
        line_release(SCL_PIN);
    }
    line_low(SDA_PIN);
    line_release(SDA_PIN);
    if (!gpio_get(SDA_PIN) || !gpio_get(SCL_PIN))
        printf("ddc: bus still held after 9 clocks (SDA %d, SCL %d)\n", gpio_get(SDA_PIN),
               gpio_get(SCL_PIN));
}

static const char *read_block(void)
{
    uint8_t offset = 0;
    int n = i2c_write_timeout_us(i2c1, EDID_ADDRESS, &offset, 1, true, WRITE_TIMEOUT_US);
    if (n == PICO_ERROR_GENERIC)
        return "no answer at 0x50";
    if (n != 1)
        return "timeout sending the offset";
    n = i2c_read_timeout_us(i2c1, EDID_ADDRESS, edid, EDID_SIZE, false, READ_TIMEOUT_US);
    if (n != EDID_SIZE)
        return n == PICO_ERROR_GENERIC ? "read refused" : "timeout reading 128 bytes";
    return edid_problem(edid);
}

void ddc_read_edid(void)
{
    free_bus();
    i2c_init(i2c1, I2C_HZ);
    gpio_set_function(SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(SCL_PIN, GPIO_FUNC_I2C);
    const char *problem = read_block();
    i2c_deinit(i2c1);
    edid_ok = problem == nullptr;
    __dmb();   // core 0 reads edid after output_start returns
    if (edid_ok) {
        Edid e;
        edid_parse(edid, &e);
        printf("ddc: EDID %u.%u, %s \"%s\", preferred %ux%u@%u, %ux%u cm\n", e.version,
               e.revision, e.maker, e.name, e.preferred.width, e.preferred.height,
               e.preferred.refresh_hz, e.width_cm, e.height_cm);
    } else {
        printf("ddc: no EDID: %s\n", problem);
    }
}

bool output_edid(uint8_t out[EDID_SIZE])
{
    __dmb();
    if (edid_ok)
        memcpy(out, edid, EDID_SIZE);
    return edid_ok;
}
