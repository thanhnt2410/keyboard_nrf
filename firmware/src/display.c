#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/sys/util.h>
#include <stdint.h>
#include <stddef.h>
#include <errno.h>

#define USER DT_PATH(zephyr_user)
#define PIN(name, prop) static const struct gpio_dt_spec name = GPIO_DT_SPEC_GET(USER, prop)
PIN(mosi, mosi_gpios);
PIN(sck, sck_gpios);
PIN(cs, cs_gpios);
PIN(dc, dc_gpios);
PIN(reset, reset_gpios);
PIN(backlight, backlight_gpios);
PIN(sr_oe, sr_oe_gpios);
PIN(sr_latch, sr_latch_gpios);

/* Landscape, connector above the display: swap panel axes and offsets. */
#define WIDTH 160
#define HEIGHT 80
#define X_OFFSET 0
#define Y_OFFSET 24

/* Remember GPIO errors, including during pixel transfers. */
static int io_error;

static void pin_set(const struct gpio_dt_spec *pin, int value)
{
    if (io_error == 0) {
        int err = gpio_pin_set_dt(pin, value);
        if (err < 0) {
            io_error = err;
        }
    }
}

static void write_byte(uint8_t value)
{
    for (int bit = 7; bit >= 0; --bit) {
        pin_set(&mosi, (value >> bit) & 1);
        k_busy_wait(1);
        pin_set(&sck, 1);
        k_busy_wait(1);
        pin_set(&sck, 0);
    }
}

/* Only the main thread uses this bus. TFT ignores clocks with CS inactive.
 * Subsequent TFT writes shift data but leave the latched outputs intact. */
int key_leds_write(uint8_t mask)
{
    pin_set(&cs, 0);
    write_byte(mask);
    pin_set(&sr_latch, 1);
    pin_set(&sr_latch, 0);
    if (io_error || !mask) {
        int err = gpio_pin_set_dt(&sr_oe, 0);
        return io_error ? io_error : err;
    }
    pin_set(&sr_oe, 1);
    return io_error;
}

static void command(uint8_t cmd, const uint8_t *data, size_t count)
{
    pin_set(&cs, 1); /* Logical 1 asserts the ACTIVE_LOW chip select. */
    pin_set(&dc, 0);
    write_byte(cmd);
    pin_set(&dc, 1);
    for (size_t i = 0; i < count; ++i) {
        write_byte(data[i]);
    }
    pin_set(&cs, 0);
}

/* Send one command with inline data, including commands with no parameters. */
#define CMD(cmd, ...) do { \
    const uint8_t bytes[] = {0, ##__VA_ARGS__}; \
    command(cmd, bytes + 1, sizeof(bytes) - 1); \
} while (0)

static void display_init(void)
{
    pin_set(&reset, 1);
    k_msleep(20);
    pin_set(&reset, 0);
    k_msleep(120);
    CMD(0x01); /* Software reset */
    k_msleep(150);
    CMD(0x11); /* Sleep out */
    k_msleep(150);
    CMD(0xB1, 0x01, 0x2C, 0x2D); /* Normal frame rate */
    CMD(0xB2, 0x01, 0x2C, 0x2D);
    CMD(0xB3, 0x01, 0x2C, 0x2D, 0x01, 0x2C, 0x2D);
    CMD(0xB4, 0x07);
    CMD(0xC0, 0xA2, 0x02, 0x84); /* Power control */
    CMD(0xC1, 0xC5);
    CMD(0xC2, 0x0A, 0x00);
    CMD(0xC3, 0x8A, 0x2A);
    CMD(0xC4, 0x8A, 0xEE);
    CMD(0xC5, 0x0E);
    CMD(0x3A, 0x05); /* RGB565 */
    CMD(0x36, 0x68); /* Landscape, opposite direction: MX | MV | BGR */
    CMD(0x20);       /* This panel showed inverted black/white with INVON. */
    CMD(0x13);       /* Normal display mode */
    k_msleep(10);
    CMD(0x29);       /* Display on; backlight stays off until drawing ends */
    k_msleep(100);
}

#include "protocol.h"
#include "font.h"

static uint16_t pixel_color(const struct pad_state *s, enum pad_effect mode, int x, int y)
{
    if (mode == PAD_EFFECT_FRAME) {
        const uint8_t *p = s->frame + 2 * (y * WIDTH + x);
        return (p[0] << 8) | p[1];
    }
    if (mode == PAD_EFFECT_FILL) return s->background;
    int count = strlen(s->text);
    int lines = count > 20 ? 2 : 1;
    int scale = count <= 10 ? 2 : 1;
    y -= (HEIGHT - lines * 14 * scale) / 2;
    if (y < 0 || y >= lines * 14 * scale) return s->background;
    int line = y / (14 * scale);
    int chars = MIN(20, count - line * 20);
    x -= (WIDTH - chars * 8 * scale) / 2;
    if (x < 0 || x >= chars * 8 * scale) return s->background;
    int c = s->text[line * 20 + x / (8 * scale)];
    return font[c - 32][y / scale % 14] & BIT(x / scale % 8)
        ? s->foreground : s->background;
}

int display_draw(const struct pad_state *s, enum pad_effect mode)
{
    if (mode == PAD_EFFECT_BACKLIGHT) return gpio_pin_set_dt(&backlight, s->backlight);
    const uint16_t x_end = X_OFFSET + WIDTH - 1;
    for (int y = 0; y < HEIGHT; ++y) {
        /* Start each scanline explicitly: do not depend on RAM auto-wrap
         * across the panel's hidden rows/columns in landscape mode.
         */
        const uint16_t row = Y_OFFSET + y;
        CMD(0x2A, X_OFFSET >> 8, X_OFFSET & 0xFF, x_end >> 8, x_end & 0xFF);
        CMD(0x2B, row >> 8, row & 0xFF, row >> 8, row & 0xFF);
        pin_set(&cs, 1);
        pin_set(&dc, 0);
        write_byte(0x2C); /* Memory write */
        pin_set(&dc, 1);
        for (int x = 0; x < WIDTH; ++x) {
            uint16_t color = pixel_color(s, mode, x, y);
            write_byte(color >> 8);
            write_byte(color & 0xFF);
        }
        pin_set(&cs, 0);
        /* Allow other threads to run during this deliberately slow demo. */
        k_yield();
    }
    return io_error;
}

/* Run before BLE starts, while the frame buffer is still unused. */
int display_edge_test(struct pad_state *s)
{
    for (int y = 0; y < HEIGHT; ++y) {
        for (int x = 0; x < WIDTH; ++x) {
            bool edge = !x || !y || x == WIDTH-1 || y == HEIGHT-1;
            memset(s->frame + 2*(y*WIDTH+x), edge ? 0xff : 0, 2);
        }
    }
    display_draw(s, PAD_EFFECT_FRAME);
    k_msleep(10000);
    memset(s->frame, 0, sizeof(s->frame));
    display_draw(s, PAD_EFFECT_FRAME);
    k_msleep(10000);
    return display_draw(s, PAD_EFFECT_TEXT);
}

int display_start(const struct pad_state *s)
{
    /* Disable the 595 outputs before clocking its shared bus. */
    const struct gpio_dt_spec *pins[] = {
        &sr_oe, &sr_latch, &backlight, &cs, &reset, &dc, &sck, &mosi,
    };
    for (size_t i = 0; i < ARRAY_SIZE(pins); ++i) {
        if (!gpio_is_ready_dt(pins[i])) {
            return -ENODEV;
        }
        int err = gpio_pin_configure_dt(pins[i], GPIO_OUTPUT_INACTIVE);
        if (err < 0) {
            return err;
        }
    }
    k_msleep(100);
    display_init();
    display_draw(s, PAD_EFFECT_TEXT);
    if (io_error < 0) {
        return io_error;
    }
    pin_set(&backlight, 1);
    if (io_error < 0) {
        return io_error;
    }
    return 0;
}
