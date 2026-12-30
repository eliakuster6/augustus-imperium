#ifndef GRAPHICS_SCREENSHOT_H
#define GRAPHICS_SCREENSHOT_H

typedef enum {
    SCREENSHOT_FULL_CITY = 0,
    SCREENSHOT_DISPLAY = 1,
    SCREENSHOT_MINIMAP = 2,
    SCREENSHOT_MAX = 3
} screenshot_type;

void graphics_save_screenshot(screenshot_type type);

/**
 * Saves a screenshot to the given file without showing a notice in the game.
 * @return 1 on success, 0 on failure
 */
int graphics_save_screenshot_to_file(screenshot_type type, const char *filename);

#endif // GRAPHICS_SCREENSHOT_H
