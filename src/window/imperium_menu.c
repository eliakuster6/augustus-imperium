#include "imperium_menu.h"

#include "core/encoding.h"
#include "core/image_group.h"
#include "core/string.h"
#include "game/imperium/realm.h"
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
#include "window/imperium_random_map.h"
#include "window/imperium_realm_list.h"
#include "window/imperium_shared.h"
#include "window/main_menu.h"
#include "window/plain_message_dialog.h"
#include "window/text_input.h"

#define PANEL_X 96
#define PANEL_WIDTH 448
#define BUTTON_X 160
#define BUTTON_WIDTH 320
#define BUTTON_HEIGHT 25
#define BUTTON_Y 196
#define BUTTON_STEP 34
#define REALM_NAME_LENGTH 30

static void button_new_realm(const generic_button *button);
static void button_continue(const generic_button *button);
static void button_load(const generic_button *button);
static void button_open_shared(const generic_button *button);
static void button_random_map(const generic_button *button);
static void button_back(const generic_button *button);

static generic_button buttons[] = {
    {BUTTON_X, BUTTON_Y, BUTTON_WIDTH, BUTTON_HEIGHT, button_new_realm},
    {BUTTON_X, BUTTON_Y + BUTTON_STEP, BUTTON_WIDTH, BUTTON_HEIGHT, button_continue},
    {BUTTON_X, BUTTON_Y + 2 * BUTTON_STEP, BUTTON_WIDTH, BUTTON_HEIGHT, button_load},
    {BUTTON_X, BUTTON_Y + 3 * BUTTON_STEP, BUTTON_WIDTH, BUTTON_HEIGHT, button_open_shared},
    {BUTTON_X, BUTTON_Y + 4 * BUTTON_STEP, BUTTON_WIDTH, BUTTON_HEIGHT, button_random_map},
    {BUTTON_X, BUTTON_Y + 5 * BUTTON_STEP, BUTTON_WIDTH, BUTTON_HEIGHT, button_back},
};

#define NUM_BUTTONS (sizeof(buttons) / sizeof(generic_button))

static struct {
    unsigned int focus_button_id;
    int can_continue;
    int can_load;
} data;

static void draw_background(void)
{
    image_draw_fullscreen_background(image_group(GROUP_INTERMEZZO_BACKGROUND));
}

static void draw_button(unsigned int index, translation_key text, int enabled)
{
    const generic_button *b = &buttons[index];
    button_border_draw(b->x, b->y, b->width, b->height, enabled && data.focus_button_id == index + 1);
    text_draw_centered(translation_for(text), b->x, b->y + 7, b->width,
        enabled ? FONT_NORMAL_BLACK : FONT_NORMAL_PLAIN, enabled ? 0 : COLOR_FONT_LIGHT_GRAY);
}

static void draw_foreground(void)
{
    graphics_in_dialog();

    outer_panel_draw(PANEL_X, 40, PANEL_WIDTH / BLOCK_SIZE, 24);
    text_draw_centered(translation_for(TR_IMPERIUM_MAIN_MENU), PANEL_X, 60, PANEL_WIDTH, FONT_LARGE_BLACK, 0);
    text_draw_multiline(translation_for(TR_IMPERIUM_MENU_DESCRIPTION), PANEL_X + 32, 100, PANEL_WIDTH - 64,
        0, FONT_NORMAL_BLACK, 0);

    draw_button(0, TR_IMPERIUM_MENU_NEW_REALM, 1);
    draw_button(1, TR_IMPERIUM_MENU_CONTINUE, data.can_continue);
    draw_button(2, TR_IMPERIUM_MENU_LOAD, data.can_load);
    draw_button(3, TR_IMPERIUM_MENU_OPEN_SHARED, 1);
    draw_button(4, TR_IMPERIUM_RANDOM_MAP_TITLE, 1);
    draw_button(5, TR_BUTTON_CANCEL, 1);

    graphics_reset_dialog();
}

static void handle_input(const mouse *m, const hotkeys *h)
{
    if (generic_buttons_handle_mouse(mouse_in_dialog(m), 0, 0, buttons, NUM_BUTTONS, &data.focus_button_id)) {
        return;
    }
    if (input_go_back_requested(m, h)) {
        window_main_menu_show(0);
    }
}

static void show_city(void)
{
    sound_music_update(1);
    window_city_show();
}

static void realm_name_entered(const uint8_t *name)
{
    char name_utf8[IMPERIUM_NAME_MAX];
    encoding_to_utf8(name, name_utf8, IMPERIUM_NAME_MAX, 0);
    // without a name the realm gets the default name
    if (!imperium_realm_start_new(string_length(name) ? name_utf8 : 0)) {
        window_main_menu_show(1);
        window_plain_message_dialog_show(TR_IMPERIUM_MAIN_MENU, TR_IMPERIUM_MENU_NEW_REALM_FAILED, 0);
        return;
    }
    show_city();
}

static void button_new_realm(const generic_button *button)
{
    window_text_input_show(translation_for(TR_IMPERIUM_NEW_REALM_NAME), 0,
        translation_for(TR_IMPERIUM_REALM_DEFAULT_NAME), REALM_NAME_LENGTH, realm_name_entered);
}

static void button_continue(const generic_button *button)
{
    if (data.can_continue) {
        window_imperium_menu_play_last();
    }
}

static void button_load(const generic_button *button)
{
    if (data.can_load) {
        window_imperium_realm_list_show();
    }
}

void window_imperium_menu_play_last(void)
{
    if (imperium_realm_last_is_shared()) {
        if (!imperium_realm_open_last_shared()) {
            window_plain_message_dialog_show(TR_IMPERIUM_MAIN_MENU, TR_IMPERIUM_SHARED_NO_REALM, 1);
            return;
        }
        window_imperium_shared_show();
        return;
    }
    if (!imperium_realm_continue()) {
        window_main_menu_show(1);
        window_plain_message_dialog_show(TR_IMPERIUM_MAIN_MENU, TR_IMPERIUM_MENU_CONTINUE_FAILED, 0);
        return;
    }
    show_city();
}

static void open_shared_realm(void)
{
    const char *folder = window_imperium_shared_select_folder(TR_IMPERIUM_SHARED_SELECT_FOLDER);
    if (!folder) {
        return;
    }
    imperium_open_result result = imperium_realm_open_shared(folder);
    if (result == IMPERIUM_OPEN_NO_REALM || result == IMPERIUM_OPEN_SEVERAL_REALMS) {
        window_plain_message_dialog_show(TR_IMPERIUM_MAIN_MENU, result == IMPERIUM_OPEN_NO_REALM ?
            TR_IMPERIUM_SHARED_NO_REALM : TR_IMPERIUM_SHARED_SEVERAL, 1);
        return;
    }
    window_imperium_shared_show();
    if (result == IMPERIUM_OPEN_OTHER_VERSION) {
        window_plain_message_dialog_show(TR_IMPERIUM_SHARED_TITLE, TR_IMPERIUM_SHARED_OTHER_VERSION, 1);
    }
}

static void button_open_shared(const generic_button *button)
{
    window_imperium_shared_with_player_name(open_shared_realm);
}

static void button_random_map(const generic_button *button)
{
    window_imperium_random_map_show();
}

static void button_back(const generic_button *button)
{
    window_main_menu_show(0);
}

void window_imperium_menu_show(void)
{
    data.can_continue = imperium_realm_can_continue();
    static imperium_realm_summary realms[IMPERIUM_MAX_LISTED_REALMS];
    data.can_load = imperium_realm_list(realms, IMPERIUM_MAX_LISTED_REALMS) > 0;
    window_type window = {
        WINDOW_IMPERIUM_MENU,
        draw_background,
        draw_foreground,
        handle_input
    };
    window_show(&window);
}
