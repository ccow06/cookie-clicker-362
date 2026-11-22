#include <stddef.h>
#include <stdint.h>
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "TFT_display.h"
#include "TFT_font.h"

extern const int Backlight_CTRL, RESET_gpio, DCRS_gpio;
extern const int SPI_DISP_SCK, SPI_DISP_CSn, SPI_DISP_TX, SPI_DISP_RX;

// Landscape layout: four equal rows, with a dedicated selection gutter.
enum {
    WIDTH = DISPLAY_WIDTH, HEIGHT = DISPLAY_HEIGHT,
    LINE_HEIGHT = HEIGHT / DISPLAY_LINE_COUNT,
    SCALE = 4, CHAR_W = 6 * SCALE, CHAR_H = 8 * SCALE,
    TEXT_X = 40, TEXT_RIGHT_MARGIN = 8,
    TRIANGLE_X = 8, TRIANGLE_BASE = 24, TRIANGLE_WIDTH = 16
};
static bool line_selectors[DISPLAY_LINE_COUNT];

static void command(uint8_t cmd, const uint8_t *data, size_t count) {
    gpio_put(SPI_DISP_CSn, 0);
    gpio_put(DCRS_gpio, 0);
    spi_write_blocking(spi0, &cmd, 1);
    if (count) {
        gpio_put(DCRS_gpio, 1);
        spi_write_blocking(spi0, data, count);
    }
    gpio_put(SPI_DISP_CSn, 1);
}

// Start a pixel stream into an inclusive rectangle. Caller releases CS.
static void begin_pixels(uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
    uint16_t right = x + w - 1, bottom = y + h - 1;
    uint8_t columns[] = {x >> 8, x & 255, right >> 8, right & 255};
    uint8_t rows[] = {y >> 8, y & 255, bottom >> 8, bottom & 255};
    command(0x2A, columns, sizeof columns); // Column address
    command(0x2B, rows, sizeof rows);       // Page address
    gpio_put(SPI_DISP_CSn, 0);
    gpio_put(DCRS_gpio, 0);
    uint8_t write_memory = 0x2C;
    spi_write_blocking(spi0, &write_memory, 1);
    gpio_put(DCRS_gpio, 1);
}

// All callers supply in-bounds rectangles. RGB565 bytes are sent MSB first.
static void fill_rectangle(unsigned x, unsigned y, unsigned w, unsigned h,
                           uint16_t color) {
    uint8_t pixels[WIDTH * 2];
    for (unsigned i = 0; i < w; ++i) {
        pixels[2 * i] = color >> 8;
        pixels[2 * i + 1] = color & 0xff;
    }
    begin_pixels(x, y, w, h);
    for (unsigned row = 0; row < h; ++row) {
        spi_write_blocking(spi0, pixels, w * 2);
    }
    gpio_put(SPI_DISP_CSn, 1);
}

static void clear_screen(void) {
    fill_rectangle(0, 0, WIDTH, HEIGHT, 0x0000);
    for (unsigned i = 0; i < DISPLAY_LINE_COUNT; ++i) line_selectors[i] = false;
}

static void draw_character(unsigned x, unsigned y, unsigned char ch) {
    if (ch < 32 || ch > 126) ch = '?';
    const uint8_t *bitmap = &tft_font[ch * 5];
    uint8_t pixels[CHAR_W * CHAR_H * 2];
    size_t index = 0;
    for (unsigned py = 0; py < CHAR_H; ++py) {
        for (unsigned px = 0; px < CHAR_W; ++px) {
            unsigned row = py / SCALE, col = px / SCALE;
            bool ink = col < 5 && (bitmap[col] & (1u << row));
            pixels[index++] = ink ? 0xff : 0;
            pixels[index++] = ink ? 0xff : 0;
        }
    }
    begin_pixels(x, y, CHAR_W, CHAR_H);
    spi_write_blocking(spi0, pixels, sizeof pixels);
    gpio_put(SPI_DISP_CSn, 1);
}

static void draw_selection(unsigned line) {
    unsigned top = (line - 1) * LINE_HEIGHT + (LINE_HEIGHT - TRIANGLE_BASE) / 2;
    for (unsigned row = 0; row < TRIANGLE_BASE; ++row) {
        unsigned distance = row < TRIANGLE_BASE / 2 ? row : TRIANGLE_BASE - 1 - row;
        unsigned width = 1 + distance * (TRIANGLE_WIDTH - 1) / (TRIANGLE_BASE / 2 - 1);
        fill_rectangle(TRIANGLE_X, top + row, width, 1, 0xffff);
    }
}

bool display_write_line(const char *text, unsigned line) {
    if (!text || line < 1 || line > DISPLAY_LINE_COUNT) return false;
    unsigned top = (line - 1) * LINE_HEIGHT;
    // Clear the complete text area, preserving the selection triangle.
    fill_rectangle(TEXT_X, top, WIDTH - TEXT_X, LINE_HEIGHT, 0x0000);
    unsigned y = top + (LINE_HEIGHT - CHAR_H) / 2;
    unsigned x = TEXT_X;
    for (const unsigned char *p = (const unsigned char *)text;
         *p && x + CHAR_W <= WIDTH - TEXT_RIGHT_MARGIN; ++p, x += CHAR_W) {
        draw_character(x, y, *p);
    }
    return true;
}

// Toggle only the requested row; other selectors and all text are preserved.
bool line_set_selector(unsigned line, bool enable) {
    if (line < 1 || line > DISPLAY_LINE_COUNT) return false;
    if (line_selectors[line - 1] == enable) return true;
    if (enable) {
        draw_selection(line);
    } else {
        fill_rectangle(0, (line - 1) * LINE_HEIGHT, TEXT_X, LINE_HEIGHT, 0x0000);
    }
    line_selectors[line - 1] = enable;
    return true;
}

// Compatibility helper: select exactly one row, or hide every selector with 0.
bool display_select_line(unsigned line) {
    if (line > DISPLAY_LINE_COUNT) return false;
    for (unsigned row = 1; row <= DISPLAY_LINE_COUNT; ++row) {
        line_set_selector(row, row == line);
    }
    return true;
}

void display_set_backlight(bool enabled) {
    gpio_put(Backlight_CTRL, enabled);
}

void display_init(void) {
    // Keep the active-high backlight off until the application finishes drawing.
    gpio_init(Backlight_CTRL);
    gpio_put(Backlight_CTRL, 0);
    gpio_set_dir(Backlight_CTRL, GPIO_OUT);

    // GPIO 0..3 use SPI0, not SPI1. CS remains a software-controlled GPIO.
    const int controls[] = {SPI_DISP_CSn, DCRS_gpio, RESET_gpio};
    for (unsigned i = 0; i < sizeof controls / sizeof controls[0]; ++i) {
        gpio_init(controls[i]);
        gpio_put(controls[i], 1);
        gpio_set_dir(controls[i], GPIO_OUT);
    }
    spi_init(spi0, 1000000); // Conservative 1 MHz for initial wiring test.
    spi_set_format(spi0, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    gpio_set_function(SPI_DISP_SCK, GPIO_FUNC_SPI);
    gpio_set_function(SPI_DISP_TX, GPIO_FUNC_SPI);
    gpio_set_function(SPI_DISP_RX, GPIO_FUNC_SPI);

    sleep_ms(10);
    gpio_put(RESET_gpio, 0);
    sleep_ms(20);
    gpio_put(RESET_gpio, 1);
    sleep_ms(150);
    command(0x01, NULL, 0); // Software reset
    sleep_ms(150);
    command(0x28, NULL, 0); // Display off during configuration

    // Standard ILI9341 power, timing, and RGB565 setup.
    // Register reference: ILI9341 datasheet; compare Adafruit_ILI9341 initcmd.
    static const uint8_t setup[] = {
        0xEF,3,0x03,0x80,0x02,
        0xCF,3,0x00,0xC1,0x30,
        0xED,4,0x64,0x03,0x12,0x81,
        0xE8,3,0x85,0x00,0x78,
        0xCB,5,0x39,0x2C,0x00,0x34,0x02,
        0xF7,1,0x20,
        0xEA,2,0x00,0x00,
        0xC0,1,0x23,
        0xC1,1,0x10,
        0xC5,2,0x3E,0x28,
        0xC7,1,0x86,
        0x36,1,0xE8, // MADCTL: MX | MY | MV | BGR; landscape rotated 180 degrees
        0x3A,1,0x55, // 16-bit RGB565 pixels
        0xB1,2,0x00,0x18,
        0xB6,3,0x08,0x82,0x27,
        0xF2,1,0x00,
        0x26,1,0x01,
    };
    for (size_t i = 0; i < sizeof setup;) {
        uint8_t cmd = setup[i++];
        uint8_t count = setup[i++];
        command(cmd, &setup[i], count);
        i += count;
    }
    command(0x11, NULL, 0); // Sleep out
    sleep_ms(150);
    clear_screen();
    command(0x29, NULL, 0); // Display on
    sleep_ms(150);
}

void display_menu(void) {
    static const char *const lines[DISPLAY_LINE_COUNT] = {
        "Clicker", "Grandma", "Farm", "Mine"
    };
    clear_screen();
    for (unsigned i = 0; i < DISPLAY_LINE_COUNT; ++i) {
        display_write_line(lines[i], i + 1);
    }
    line_set_selector(1, true);
}
