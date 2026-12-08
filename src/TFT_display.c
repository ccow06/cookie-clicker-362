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
    LINE_CAPACITY = (WIDTH - TEXT_RIGHT_MARGIN) / CHAR_W,
    TRIANGLE_X = 8, TRIANGLE_BASE = 24, TRIANGLE_WIDTH = 16,
    SELECT_ROW = DISPLAY_LINE_COUNT - 1,
    BUTTON_WIDTH = WIDTH / 2 - 8, BUTTON_HEIGHT = CHAR_H + 12,
    BUTTON_CAPACITY = (BUTTON_WIDTH - 8) / CHAR_W
};
// Own copies of rendered text: callers may reuse or change their input buffers.
// Only the visible characters are needed to reconstruct this text-only display.
typedef struct {
    char text[DISPLAY_LINE_COUNT][LINE_CAPACITY + 1];
    bool selectors[DISPLAY_LINE_COUNT];
    bool indented[DISPLAY_LINE_COUNT];
    char options[2][BUTTON_CAPACITY + 1];
    unsigned highlighted; // 0 = no buttons, 1 = left, 2 = right.
} DisplayState;

static DisplayState current_state;
static DisplayState saved_state;
static bool saved_state_valid;
static bool backlight_enabled;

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

// Internal clearing must not replace the saved snapshot.
static void clear_screen(void) {
    fill_rectangle(0, 0, WIDTH, HEIGHT, 0x0000);
    current_state = (DisplayState){0};
    // Empty rows initially reserve the gutter, allowing selection before text.
    for (unsigned row = 0; row < DISPLAY_LINE_COUNT; ++row) {
        current_state.indented[row] = true;
    }
}

static void draw_character(unsigned x, unsigned y, unsigned char ch, bool inverted) {
    if (ch < 32 || ch > 126) ch = '?';
    const uint8_t *bitmap = &tft_font[ch * 5];
    uint8_t pixels[CHAR_W * CHAR_H * 2];
    size_t index = 0;
    for (unsigned py = 0; py < CHAR_H; ++py) {
        for (unsigned px = 0; px < CHAR_W; ++px) {
            unsigned row = py / SCALE, col = px / SCALE;
            bool ink = col < 5 && (bitmap[col] & (1u << row));
            uint8_t pixel = ink != inverted ? 0xff : 0;
            pixels[index++] = pixel;
            pixels[index++] = pixel;
        }
    }
    begin_pixels(x, y, CHAR_W, CHAR_H);
    spi_write_blocking(spi0, pixels, sizeof pixels);
    gpio_put(SPI_DISP_CSn, 1);
}

static void draw_option(const DisplayState *state, unsigned option) {
    const char *label = state->options[option - 1];
    unsigned length = 0;
    while (label[length]) ++length;

    unsigned x = (option - 1) * (WIDTH / 2) + (WIDTH / 2 - BUTTON_WIDTH) / 2;
    unsigned y = SELECT_ROW * LINE_HEIGHT + (LINE_HEIGHT - BUTTON_HEIGHT) / 2;
    bool inverted = option == state->highlighted;
    fill_rectangle(x, y, BUTTON_WIDTH, BUTTON_HEIGHT, inverted ? 0xffff : 0x0000);

    unsigned text_x = x + (BUTTON_WIDTH - length * CHAR_W) / 2;
    unsigned text_y = y + (BUTTON_HEIGHT - CHAR_H) / 2;
    for (unsigned i = 0; i < length; ++i) {
        draw_character(text_x + i * CHAR_W, text_y, (unsigned char)label[i], inverted);
    }
}

bool create_select(const char *left, const char *right) {
    if (!left || !right) return false;

    const char *labels[] = {left, right};
    for (unsigned option = 0; option < 2; ++option) {
        unsigned i = 0;
        for (; i < BUTTON_CAPACITY && labels[option][i]; ++i) {
            current_state.options[option][i] = labels[option][i];
        }
        current_state.options[option][i] = '\0';
    }

    current_state.text[SELECT_ROW][0] = '\0';
    current_state.selectors[SELECT_ROW] = false;
    current_state.indented[SELECT_ROW] = false;
    current_state.highlighted = 1;
    fill_rectangle(0, SELECT_ROW * LINE_HEIGHT, WIDTH, LINE_HEIGHT, 0x0000);
    draw_option(&current_state, 1);
    draw_option(&current_state, 2);
    return true;
}

bool select_highlight(unsigned option) {
    unsigned previous = current_state.highlighted;
    if (option < 1 || option > 2 || !previous) return false;
    if (option == previous) return true;

    current_state.highlighted = option;
    draw_option(&current_state, previous);
    draw_option(&current_state, option);
    return true;
}

static void draw_selection(unsigned line) {
    unsigned top = (line - 1) * LINE_HEIGHT + (LINE_HEIGHT - TRIANGLE_BASE) / 2;
    for (unsigned row = 0; row < TRIANGLE_BASE; ++row) {
        unsigned distance = row < TRIANGLE_BASE / 2 ? row : TRIANGLE_BASE - 1 - row;
        unsigned width = 1 + distance * (TRIANGLE_WIDTH - 1) / (TRIANGLE_BASE / 2 - 1);
        fill_rectangle(TRIANGLE_X, top + row, width, 1, 0xffff);
    }
}

bool display_write_line(const char *text, unsigned line, bool indent) {
    if (!text || line < 1 || line > DISPLAY_LINE_COUNT) return false;
    if (line - 1 == SELECT_ROW) current_state.highlighted = 0;

    unsigned text_x = indent ? TEXT_X : 0;
    unsigned capacity = (WIDTH - text_x - TEXT_RIGHT_MARGIN) / CHAR_W;
    // Copy and normalize exactly the characters that fit on the screen.
    char visible[LINE_CAPACITY + 1] = {0};
    for (unsigned i = 0; i < capacity && text[i]; ++i) {
        unsigned char ch = (unsigned char)text[i];
        visible[i] = (ch >= 32 && ch <= 126) ? (char)ch : '?';
    }
    for (unsigned i = 0; i <= LINE_CAPACITY; ++i) {
        current_state.text[line - 1][i] = visible[i];
    }

    current_state.indented[line - 1] = indent;
    if (!indent) current_state.selectors[line - 1] = false;

    unsigned top = (line - 1) * LINE_HEIGHT;
    // Clear the entire row so switching indentation leaves no old glyphs.
    fill_rectangle(0, top, WIDTH, LINE_HEIGHT, 0x0000);
    unsigned y = top + (LINE_HEIGHT - CHAR_H) / 2;
    for (unsigned i = 0; visible[i]; ++i) {
        draw_character(text_x + i * CHAR_W, y, (unsigned char)visible[i], false);
    }
    if (current_state.selectors[line - 1]) draw_selection(line);
    return true;
}

// Toggle only the requested row; other selectors and all text are preserved.
bool line_set_selector(unsigned line, bool enable) {
    if (line < 1 || line > DISPLAY_LINE_COUNT) return false;
    if (enable && !current_state.indented[line - 1]) return false;
    if (current_state.selectors[line - 1] == enable) return true;
    if (enable) {
        draw_selection(line);
    } else {
        fill_rectangle(0, (line - 1) * LINE_HEIGHT, TEXT_X, LINE_HEIGHT, 0x0000);
    }
    current_state.selectors[line - 1] = enable;
    return true;
}

// Compatibility helper: select exactly one row, or hide every selector with 0.
bool display_select_line(unsigned line) {
    if (line > DISPLAY_LINE_COUNT) return false;
    if (line && !current_state.indented[line - 1]) return false;
    for (unsigned row = 1; row <= DISPLAY_LINE_COUNT; ++row) {
        line_set_selector(row, row == line);
    }
    return true;
}

// Hide SPI writes so a full-screen update is revealed in one visible step.
void display_change(bool save) {
    if (!save && !saved_state_valid) return;

    gpio_put(Backlight_CTRL, 0);
    if (save) {
        saved_state = current_state;
        saved_state_valid = true;
        clear_screen();
    } else {
        // A save already left a black screen. Only clear again if the caller
        // drew temporary content since then, avoiding a needless full frame.
        bool has_content = current_state.highlighted != 0;
        for (unsigned row = 0; row < DISPLAY_LINE_COUNT; ++row) {
            has_content |= current_state.text[row][0] != '\0' || current_state.selectors[row];
        }
        if (has_content) clear_screen();
        // The screen is already black: draw the saved glyphs directly instead
        // of clearing each text row a second time via display_write_line().
        for (unsigned row = 0; row < DISPLAY_LINE_COUNT; ++row) {
            unsigned y = row * LINE_HEIGHT + (LINE_HEIGHT - CHAR_H) / 2;
            unsigned text_x = saved_state.indented[row] ? TEXT_X : 0;
            for (unsigned i = 0; saved_state.text[row][i]; ++i) {
                draw_character(text_x + i * CHAR_W, y,
                               (unsigned char)saved_state.text[row][i], false);
            }
            if (saved_state.selectors[row]) draw_selection(row + 1);
        }
        if (saved_state.highlighted) {
            draw_option(&saved_state, 1);
            draw_option(&saved_state, 2);
        }
        current_state = saved_state;
    }
    // Restore the requested setting, including when the caller left it off.
    gpio_put(Backlight_CTRL, backlight_enabled);
}

void display_set_backlight(bool enabled) {
    backlight_enabled = enabled;
    gpio_put(Backlight_CTRL, enabled);
}

void display_init(void) {
    saved_state_valid = false;
    backlight_enabled = false;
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
    // ILI9341 specifies a minimum write clock period of 100 ns (10 MHz).
    // Reference: https://cdn-shop.adafruit.com/datasheets/ILI9341.pdf
    spi_init(spi0, 10000000);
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
        display_write_line(lines[i], i + 1, true);
    }
    line_set_selector(1, true);
}
