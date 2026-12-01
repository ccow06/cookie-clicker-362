#ifndef TFT_DISPLAY_H
#define TFT_DISPLAY_H

#include <stdbool.h>

enum { DISPLAY_WIDTH = 320, DISPLAY_HEIGHT = 240, DISPLAY_LINE_COUNT = 4 };

// Implementations live in TFT_display.c.
// Initialize 180-degree-rotated landscape RGB565 output with a black screen and backlight off.
// All drawing APIs below must be called after this function, from one context.
void display_init(void);
void display_set_backlight(bool enabled);

// true: save the visible screen (including option buttons), then clear.
// false: restore the saved screen; do nothing if no snapshot exists.
// Snapshots are reusable until the next save or display_init().
// Call after display_init(); orientation and requested backlight setting persist.
// Backlight is briefly blanked during SPI writes to hide the redraw sweep.
// Calls block until complete, with no animation or added presentation delay.
void display_change(bool save);

// Replace text on line 1..4. true reserves the selector gutter (x=40, 11 chars);
// false starts at x=0 (13 chars) and disables that row's selector.
// Printable ASCII (32..126), 4x font; excess characters are clipped.
// Unsupported bytes render as '?'; empty string clears the text on that line.
// Returns false for NULL or invalid line, without changing the screen.
bool display_write_line(const char *text, unsigned line, bool indent);

// Place two options on the bottom row and highlight the left one. Labels are
// copied and clipped to six characters. NULL labels return false. Writing text
// to the bottom row removes the buttons.
bool create_select(const char *left, const char *right);

// Invert option 1 (left) or 2 (right). Returns false if there are no buttons
// or if the option number is invalid.
bool select_highlight(unsigned option);

// Enable/disable the triangle on line 1..4 independently of other rows.
// Enabling on an unindented row or using an invalid line returns false without
// modifying the display. Call after init.
bool line_set_selector(unsigned line, bool enable);

// Select exactly one row (1..4); line 0 hides all triangles.
// Invalid or unindented target rows return false without changing the screen.
bool display_select_line(unsigned line);

// Convenience demo: draw Clicker, Grandma, Farm, Mine; select line 1.
void display_menu(void);

#endif
