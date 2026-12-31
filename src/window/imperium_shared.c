#include "imperium_shared.h"

#include "core/encoding.h"
#include "core/image_group.h"
#include "core/string.h"
#include "game/imperium/realm.h"
#include "game/imperium/terrain_type.h"
#include "game/system.h"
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
#include "window/popup_dialog.h"
#include "window/text_input.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#define ROW_HEIGHT 20
#define TABLE_Y 108
#define COLUMN_NAME 60
#define COLUMN_TERRAIN 190
#define COLUMN_STATUS 280
#define COLUMN_POPULATION 370
#define COLUMN_PLAY 430
#define PLAY_WIDTH 146
#define ROWS_PER_PAGE 11
#define BOTTOM_Y 424
#define REFRESH_SECONDS 5

#define BUTTON_REFRESH (ROWS_PER_PAGE + 1)
#define BUTTON_BACK (ROWS_PER_PAGE + 2)
#define BUTTON_PREVIOUS (ROWS_PER_PAGE + 3)
#define BUTTON_NEXT (ROWS_PER_PAGE + 4)
#define NUM_BUTTONS (ROWS_PER_PAGE + 4)

static void button_play(const generic_button *button);
static void button_refresh(const generic_button *button);
static void button_back(const generic_button *button);
static void button_page(const generic_button *button);

static generic_button buttons[NUM_BUTTONS];

static struct {
    unsigned int focus_button_id;
    int page;
    time_t last_refresh;
    int break_city_id;
    void (*after_name)(void);
    uint8_t message_extra[IMPERIUM_PLAYER_NAME_MAX * 2];
} data;

static void init_buttons(void)
{
    for (int i = 0; i < ROWS_PER_PAGE; i++) {
        generic_button *b = &buttons[i];
        b->x = COLUMN_PLAY;
        b->y = TABLE_Y + i * ROW_HEIGHT - 3;
        b->width = PLAY_WIDTH;
        b->height = ROW_HEIGHT - 2;
        b->left_click_handler = button_play;
        b->parameter1 = i;
    }
    generic_button *refresh = &buttons[BUTTON_REFRESH - 1];
    refresh->x = 56;
    refresh->y = BOTTOM_Y;
    refresh->width = 200;
    refresh->height = 20;
    refresh->left_click_handler = button_refresh;
    generic_button *back = &buttons[BUTTON_BACK - 1];
    back->x = 384;
    back->y = BOTTOM_Y;
    back->width = 200;
    back->height = 20;
    back->left_click_handler = button_back;
    for (int i = 0; i < 2; i++) {
        generic_button *b = &buttons[BUTTON_PREVIOUS - 1 + i];
        b->x = 516 + i * 32;
        b->y = 338;
        b->width = 28;
        b->height = 18;
        b->left_click_handler = button_page;
        b->parameter1 = i ? 1 : -1;
    }
}

static int num_pages(const imperium_realm *realm)
{
    int pages = (realm->num_cities + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE;
    return pages < 1 ? 1 : pages;
}

static int draw_utf8(const char *utf8, int x, int y, font_t font)
{
    uint8_t text[IMPERIUM_NAME_MAX];
    encoding_from_utf8(utf8, text, IMPERIUM_NAME_MAX);
    return text_draw(text, x, y, font, 0);
}

static translation_key status_text(imperium_city_status status)
{
    switch (status) {
        case IMPERIUM_CITY_CAPITAL: return TR_IMPERIUM_STATUS_CAPITAL;
        case IMPERIUM_CITY_PACIFIED: return TR_IMPERIUM_STATUS_PACIFIED;
        case IMPERIUM_CITY_WAR_CAMP: return TR_IMPERIUM_STATUS_WAR_CAMP;
        case IMPERIUM_CITY_OUTPOST:
        default:
            return TR_IMPERIUM_STATUS_OUTPOST;
    }
}

static void draw_background(void)
{
    image_draw_fullscreen_background(image_group(GROUP_INTERMEZZO_BACKGROUND));
}

static void draw_button(int id, translation_key text)
{
    const generic_button *b = &buttons[id - 1];
    button_border_draw(b->x, b->y, b->width, b->height, data.focus_button_id == (unsigned int) id);
    text_draw_centered(translation_for(text), b->x, b->y + 5, b->width, FONT_NORMAL_BLACK, 0);
}

static void draw_foreground(void)
{
    if (time(0) - data.last_refresh >= REFRESH_SECONDS) {
        imperium_realm_refresh();
        data.last_refresh = time(0);
    }
    graphics_in_dialog();

    outer_panel_draw(32, 32, 36, 27);
    const imperium_realm *realm = imperium_realm_get_shared();
    if (!realm) {
        graphics_reset_dialog();
        return;
    }
    uint8_t title[IMPERIUM_NAME_MAX];
    encoding_from_utf8(realm->name, title, IMPERIUM_NAME_MAX);
    text_draw_centered(title, 48, 46, 544, FONT_LARGE_BLACK, 0);
    int width = text_draw(translation_for(TR_IMPERIUM_SHARED_PLAYER), 56, 64, FONT_NORMAL_BLACK, 0);
    draw_utf8(imperium_realm_player_name(), 56 + width, 64, FONT_NORMAL_BLACK);

    inner_panel_draw(48, 80, 34, 16);
    text_draw(translation_for(TR_IMPERIUM_REALM_CITY), COLUMN_NAME, 88, FONT_NORMAL_WHITE, 0);
    text_draw(translation_for(TR_IMPERIUM_REALM_TERRAIN), COLUMN_TERRAIN, 88, FONT_NORMAL_WHITE, 0);
    text_draw(translation_for(TR_IMPERIUM_REALM_STATUS), COLUMN_STATUS, 88, FONT_NORMAL_WHITE, 0);
    text_draw(translation_for(TR_IMPERIUM_REALM_POPULATION), COLUMN_POPULATION, 88, FONT_NORMAL_WHITE, 0);

    int pages = num_pages(realm);
    if (data.page >= pages) {
        data.page = pages - 1;
    }
    if (pages > 1) {
        int page_width = text_draw_number(data.page + 1, '@', "/", 452, 343, FONT_NORMAL_BLACK, 0);
        text_draw_number(pages, '@', "", 452 + page_width, 343, FONT_NORMAL_BLACK, 0);
        for (int i = 0; i < 2; i++) {
            const generic_button *b = &buttons[BUTTON_PREVIOUS - 1 + i];
            button_border_draw(b->x, b->y, b->width, b->height,
                data.focus_button_id == (unsigned int) (BUTTON_PREVIOUS + i));
            text_draw_centered(string_from_ascii(i ? ">" : "<"), b->x, b->y + 4, b->width, FONT_NORMAL_BLACK, 0);
        }
    }

    int first = data.page * ROWS_PER_PAGE;
    for (int row = 0; row < ROWS_PER_PAGE && first + row < realm->num_cities; row++) {
        const imperium_city *city = &realm->cities[first + row];
        int y = TABLE_Y + row * ROW_HEIGHT;
        int is_last = city->id == realm->current_city;
        font_t font = is_last ? FONT_NORMAL_GREEN : FONT_NORMAL_WHITE;
        draw_utf8(city->name, COLUMN_NAME, y, font);
        text_draw(translation_for(imperium_terrain_name(city->terrain)), COLUMN_TERRAIN, y, font, 0);
        text_draw(translation_for(status_text(city->status)), COLUMN_STATUS, y, font, 0);
        text_draw_number(city->population, '@', " ", COLUMN_POPULATION, y, font, 0);

        const generic_button *b = &buttons[row];
        button_border_draw(b->x, b->y, b->width, b->height, data.focus_button_id == (unsigned int) row + 1);
        if (city->played_by[0]) {
            int taken_width = text_draw(translation_for(TR_IMPERIUM_SHARED_TAKEN), b->x + 6, b->y + 4,
                FONT_NORMAL_PLAIN, COLOR_FONT_LIGHT_GRAY);
            uint8_t name[IMPERIUM_PLAYER_NAME_MAX * 2];
            encoding_from_utf8(city->played_by, name, sizeof(name));
            text_draw(name, b->x + 6 + taken_width, b->y + 4, FONT_NORMAL_PLAIN, COLOR_FONT_LIGHT_GRAY);
        } else {
            text_draw_centered(translation_for(TR_IMPERIUM_SHARED_PLAY), b->x, b->y + 4, b->width,
                FONT_NORMAL_WHITE, 0);
        }
    }

    text_draw_multiline(translation_for(TR_IMPERIUM_SHARED_HINT), 56, 362, 528, 0, FONT_NORMAL_BLACK, 0);

    draw_button(BUTTON_REFRESH, TR_IMPERIUM_SHARED_REFRESH);
    draw_button(BUTTON_BACK, TR_BUTTON_CANCEL);

    graphics_reset_dialog();
}

static void handle_input(const mouse *m, const hotkeys *h)
{
    const imperium_realm *realm = imperium_realm_get_shared();
    int num_buttons = realm && num_pages(realm) > 1 ? NUM_BUTTONS : BUTTON_BACK;
    if (generic_buttons_handle_mouse(mouse_in_dialog(m), 0, 0, buttons, num_buttons, &data.focus_button_id)) {
        return;
    }
    if (input_go_back_requested(m, h)) {
        window_imperium_menu_show();
    }
}

static void show_taken_message(const char *player)
{
    encoding_from_utf8(player, data.message_extra, sizeof(data.message_extra));
    window_plain_message_dialog_show_with_extra(TR_IMPERIUM_SHARED_TITLE, TR_IMPERIUM_SHARED_CITY_TAKEN,
        data.message_extra, 0);
}

static void confirm_break_lock(int accepted, int checked)
{
    if (accepted && data.break_city_id) {
        imperium_realm_break_lock(data.break_city_id);
    }
    data.break_city_id = 0;
}

static void button_play(const generic_button *button)
{
    const imperium_realm *realm = imperium_realm_get_shared();
    int index = data.page * ROWS_PER_PAGE + button->parameter1;
    if (!realm || index >= realm->num_cities) {
        return;
    }
    const imperium_city *city = &realm->cities[index];
    if (city->played_by[0]) {
        data.break_city_id = city->id;
        window_popup_dialog_show_confirmation(translation_for(TR_IMPERIUM_SHARED_BREAK_TITLE),
            translation_for(TR_IMPERIUM_SHARED_BREAK_TEXT), 0, confirm_break_lock);
        return;
    }
    char played_by[IMPERIUM_PLAYER_NAME_MAX] = { 0 };
    int city_id = city->id;
    imperium_switch_result result = imperium_realm_play_shared_city(city_id);
    if (result == IMPERIUM_SWITCH_OK) {
        sound_music_update(1);
        window_city_show();
        return;
    }
    if (result == IMPERIUM_SWITCH_TAKEN) {
        realm = imperium_realm_get_shared();
        for (int i = 0; realm && i < realm->num_cities; i++) {
            if (realm->cities[i].id == city_id) {
                memcpy(played_by, realm->cities[i].played_by, sizeof(played_by));
            }
        }
        show_taken_message(played_by);
        return;
    }
    window_plain_message_dialog_show(TR_IMPERIUM_SHARED_TITLE, TR_IMPERIUM_SWITCH_FAILED, 1);
}

static void button_refresh(const generic_button *button)
{
    imperium_realm_refresh();
    data.last_refresh = time(0);
}

static void button_back(const generic_button *button)
{
    window_imperium_menu_show();
}

static void button_page(const generic_button *button)
{
    const imperium_realm *realm = imperium_realm_get_shared();
    if (!realm) {
        return;
    }
    int pages = num_pages(realm);
    data.page = (data.page + button->parameter1 + pages) % pages;
}

void window_imperium_shared_show(void)
{
    init_buttons();
    data.page = 0;
    data.last_refresh = 0;
    window_type window = {
        WINDOW_IMPERIUM_SHARED,
        draw_background,
        draw_foreground,
        handle_input
    };
    window_show(&window);
}

void window_imperium_shared_city_lost_show(void)
{
    window_main_menu_show(1);
    encoding_from_utf8(imperium_realm_lost_to(), data.message_extra, sizeof(data.message_extra));
    window_plain_message_dialog_show_with_extra(TR_IMPERIUM_SHARED_TITLE, TR_IMPERIUM_SHARED_CITY_LOST,
        data.message_extra, 0);
}

// --- notice: a delivery or message from another player ---

static struct {
    imperium_notice notice;
    unsigned int focus;
} notice_data;

static void button_notice_ok(const generic_button *button)
{
    window_go_back();
}

static generic_button notice_buttons[] = {
    {272, 376, 96, 24, button_notice_ok},
};

static void draw_notice_background(void)
{
    window_draw_underlying_window();
}

static void draw_notice_foreground(void)
{
    graphics_in_dialog();
    outer_panel_draw(80, 96, 30, 20);
    const imperium_notice *n = &notice_data.notice;
    text_draw_centered(translation_for(n->type == IMPERIUM_NOTICE_MESSAGE ?
        TR_IMPERIUM_NOTICE_MESSAGE : TR_IMPERIUM_NOTICE_DELIVERY), 80, 112, 480, FONT_LARGE_BLACK, 0);
    int width = text_draw(translation_for(TR_IMPERIUM_NOTICE_FROM), 112, 152, FONT_NORMAL_BLACK, 0);
    char from[IMPERIUM_PLAYER_NAME_MAX + IMPERIUM_NAME_MAX + 8];
    if (n->from_city[0] && !n->from[0]) {
        // goods sold to us by another city of a realm on this computer
        snprintf(from, sizeof(from), "%s", n->from_city);
    } else if (n->from_city[0]) {
        snprintf(from, sizeof(from), "%s (%s)", n->from, n->from_city);
    } else {
        snprintf(from, sizeof(from), "%s", n->from);
    }
    uint8_t text[IMPERIUM_NOTICE_TEXT_MAX * 2];
    encoding_from_utf8(from, text, sizeof(text));
    text_draw(text, 112 + width, 152, FONT_NORMAL_BLACK, 0);
    encoding_from_utf8(n->text, text, sizeof(text));
    text_draw_multiline(text, 112, 180, 416, 0, FONT_NORMAL_BLACK, 0);
    const generic_button *ok = &notice_buttons[0];
    button_border_draw(ok->x, ok->y, ok->width, ok->height, notice_data.focus == 1);
    text_draw_centered(translation_for(TR_BUTTON_OK), ok->x, ok->y + 6, ok->width, FONT_NORMAL_BLACK, 0);
    graphics_reset_dialog();
}

static void handle_notice_input(const mouse *m, const hotkeys *h)
{
    if (generic_buttons_handle_mouse(mouse_in_dialog(m), 0, 0, notice_buttons, 1, &notice_data.focus)) {
        return;
    }
    if (input_go_back_requested(m, h) || h->enter_pressed) {
        window_go_back();
    }
}

void window_imperium_shared_notice_show(const imperium_notice *notice)
{
    notice_data.notice = *notice;
    notice_data.focus = 0;
    window_type window = {
        WINDOW_IMPERIUM_NOTICE,
        draw_notice_background,
        draw_notice_foreground,
        handle_notice_input
    };
    window_show(&window);
}

static void player_name_entered(const uint8_t *name)
{
    char name_utf8[IMPERIUM_PLAYER_NAME_MAX];
    encoding_to_utf8(name, name_utf8, IMPERIUM_PLAYER_NAME_MAX, 0);
    if (!name_utf8[0]) {
        return;
    }
    imperium_realm_set_player_name(name_utf8);
    if (data.after_name) {
        data.after_name();
    }
}

void window_imperium_shared_with_player_name(void (*then)(void))
{
    if (imperium_realm_player_name()[0]) {
        then();
        return;
    }
    data.after_name = then;
    window_text_input_show(translation_for(TR_IMPERIUM_SHARED_PLAYER_NAME), 0, 0, IMPERIUM_PLAYER_NAME_MAX / 2,
        player_name_entered);
}

const char *window_imperium_shared_select_folder(translation_key title_key)
{
    if (!system_supports_select_folder_dialog()) {
        window_plain_message_dialog_show(TR_IMPERIUM_SHARED_TITLE, TR_IMPERIUM_SHARED_NO_DIALOG, 1);
        return 0;
    }
    char title[256];
    encoding_to_utf8(translation_for(title_key), title, sizeof(title), 0);
    const char *folder = system_show_select_folder_dialog(title, 0);
    return folder && *folder ? folder : 0;
}
