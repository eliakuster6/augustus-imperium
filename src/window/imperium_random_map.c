#include "imperium_random_map.h"

#include "core/image_group.h"
#include "core/string.h"
#include "game/imperium/random_map.h"
#include "game/imperium/terrain_type.h"
#include "graphics/button.h"
#include "graphics/generic_button.h"
#include "graphics/graphics.h"
#include "graphics/image.h"
#include "graphics/panel.h"
#include "graphics/text.h"
#include "graphics/window.h"
#include "input/input.h"
#include "sound/music.h"
#include "translation/translation.h"
#include "window/city.h"
#include "window/imperium_menu.h"
#include "window/main_menu.h"
#include "window/plain_message_dialog.h"

#include <time.h>

#define BUTTON_WIDTH 192
#define BUTTON_HEIGHT 25
#define COLUMN_LEFT 120
#define COLUMN_RIGHT 328
#define FIRST_ROW_Y 104
#define ROW_SPACING 36
#define SIZE_BUTTON_Y 260
#define BACK_BUTTON_Y 380

#define BUTTON_SIZE (IMPERIUM_TERRAIN_MAX + 1)
#define BUTTON_BACK (IMPERIUM_TERRAIN_MAX + 2)

static void button_terrain(const generic_button *button);
static void button_size(const generic_button *button);
static void button_back(const generic_button *button);

static generic_button buttons[] = {
    {COLUMN_LEFT, FIRST_ROW_Y + 0 * ROW_SPACING, BUTTON_WIDTH, BUTTON_HEIGHT, button_terrain, 0, IMPERIUM_TERRAIN_PLAIN},
    {COLUMN_RIGHT, FIRST_ROW_Y + 0 * ROW_SPACING, BUTTON_WIDTH, BUTTON_HEIGHT, button_terrain, 0, IMPERIUM_TERRAIN_RIVER},
    {COLUMN_LEFT, FIRST_ROW_Y + 1 * ROW_SPACING, BUTTON_WIDTH, BUTTON_HEIGHT, button_terrain, 0, IMPERIUM_TERRAIN_COAST},
    {COLUMN_RIGHT, FIRST_ROW_Y + 1 * ROW_SPACING, BUTTON_WIDTH, BUTTON_HEIGHT, button_terrain, 0, IMPERIUM_TERRAIN_ISLAND},
    {COLUMN_LEFT, FIRST_ROW_Y + 2 * ROW_SPACING, BUTTON_WIDTH, BUTTON_HEIGHT, button_terrain, 0, IMPERIUM_TERRAIN_FOREST},
    {COLUMN_RIGHT, FIRST_ROW_Y + 2 * ROW_SPACING, BUTTON_WIDTH, BUTTON_HEIGHT, button_terrain, 0, IMPERIUM_TERRAIN_MOUNTAIN},
    {COLUMN_LEFT, FIRST_ROW_Y + 3 * ROW_SPACING, BUTTON_WIDTH, BUTTON_HEIGHT, button_terrain, 0, IMPERIUM_TERRAIN_DESERT},
    {COLUMN_RIGHT, FIRST_ROW_Y + 3 * ROW_SPACING, BUTTON_WIDTH, BUTTON_HEIGHT, button_terrain, 0, IMPERIUM_TERRAIN_STEPPE},
    {COLUMN_LEFT, SIZE_BUTTON_Y, COLUMN_RIGHT + BUTTON_WIDTH - COLUMN_LEFT, BUTTON_HEIGHT, button_size},
    {COLUMN_LEFT + 104, BACK_BUTTON_Y, BUTTON_WIDTH, BUTTON_HEIGHT, button_back},
};

#define NUM_BUTTONS (sizeof(buttons) / sizeof(generic_button))

static struct {
    unsigned int focus_button_id;
    imperium_map_size size;
} data;

static void draw_background(void)
{
    image_draw_fullscreen_background(image_group(GROUP_INTERMEZZO_BACKGROUND));
}

static void draw_button(unsigned int index, const uint8_t *text)
{
    const generic_button *b = &buttons[index];
    button_border_draw(b->x, b->y, b->width, b->height, data.focus_button_id == index + 1);
    text_draw_centered(text, b->x, b->y + 7, b->width, FONT_NORMAL_BLACK, 0);
}

static void draw_foreground(void)
{
    graphics_in_dialog();

    outer_panel_draw(96, 40, 28, 24);
    text_draw_centered(translation_for(TR_IMPERIUM_RANDOM_MAP_TITLE), 96, 60, 448, FONT_LARGE_BLACK, 0);

    for (unsigned int i = 0; i < IMPERIUM_TERRAIN_MAX; i++) {
        draw_button(i, translation_for(imperium_terrain_name(buttons[i].parameter1)));
    }

    uint8_t size_text[100];
    int length = (int) (string_copy(translation_for(TR_IMPERIUM_RANDOM_MAP_SIZE), size_text, 80) - size_text);
    const char *dimensions = data.size == IMPERIUM_MAP_SIZE_CAPITAL ? " 160 x 160" : " 100 x 100";
    string_copy(string_from_ascii(dimensions), size_text + length, 100 - length);
    draw_button(BUTTON_SIZE - 1, size_text);

    draw_button(BUTTON_BACK - 1, translation_for(TR_BUTTON_CANCEL));

    graphics_reset_dialog();
}

static void handle_input(const mouse *m, const hotkeys *h)
{
    if (generic_buttons_handle_mouse(mouse_in_dialog(m), 0, 0, buttons, NUM_BUTTONS, &data.focus_button_id)) {
        return;
    }
    if (input_go_back_requested(m, h)) {
        window_imperium_menu_show();
    }
}

static void button_terrain(const generic_button *button)
{
    uint32_t seed = (uint32_t) time(0);
    if (!imperium_random_map_start(button->parameter1, data.size, seed, -1, IMPERIUM_START_YEAR,
        ENEMY_0_BARBARIAN)) {
        window_main_menu_show(1);
        window_plain_message_dialog_show(TR_IMPERIUM_RANDOM_MAP_TITLE, TR_IMPERIUM_RANDOM_MAP_FAILED, 0);
        return;
    }
    sound_music_update(1);
    window_city_show();
}

static void button_size(const generic_button *button)
{
    data.size = data.size == IMPERIUM_MAP_SIZE_CAPITAL ? IMPERIUM_MAP_SIZE_OUTPOST : IMPERIUM_MAP_SIZE_CAPITAL;
    window_invalidate();
}

static void button_back(const generic_button *button)
{
    window_imperium_menu_show();
}

void window_imperium_random_map_show(void)
{
    window_type window = {
        WINDOW_IMPERIUM_RANDOM_MAP,
        draw_background,
        draw_foreground,
        handle_input
    };
    window_show(&window);
}
