#ifndef TFT_DISPLAY_H
#define TFT_DISPLAY_H

#include <stdbool.h>

enum { DISPLAY_WIDTH = 320, DISPLAY_HEIGHT = 240, DISPLAY_LINE_COUNT = 4 };

// Implementations live in display.c.
// Initialize 180-degree-rotated landscape RGB565 output with a black screen and backlight off.
// All drawing APIs below must be called after this function, from one context.
void display_init(void);
void display_set_backlight(bool enabled);

// Replace text on line 1..4, preserving the selection gutter and other lines.
// Printable ASCII (32..126), 4x font, 11 characters per line; excess is clipped.
// Unsupported bytes render as '?'; empty string clears the text on that line.
// Returns false for NULL or invalid line, without changing the screen.
bool display_write_line(const char *text, unsigned line);

// Enable/disable the triangle on line 1..4 independently of other rows.
// Invalid lines return false without modifying the display. Call after init.
bool line_set_selector(unsigned line, bool enable);

// Select exactly one row (1..4); line 0 hides all triangles.
// Returns false for invalid line, without changing the screen.
bool display_select_line(unsigned line);

// Convenience demo: draw Clicker, Grandma, Farm, Mine; select line 1.
void display_menu(void);

#endif
