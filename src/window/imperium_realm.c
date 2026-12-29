#include "imperium_realm.h"

#include "city/population.h"
#include "core/encoding.h"
#include "core/string.h"
#include "game/campaign/provinces.h"
#include "game/imperium/outpost.h"
#include "game/imperium/realm.h"
#include "game/imperium/terrain_type.h"
#include "game/imperium/war.h"
#include "graphics/button.h"
#include "graphics/generic_button.h"
#include "graphics/graphics.h"
#include "graphics/panel.h"
#include "graphics/text.h"
#include "graphics/window.h"
#include "input/input.h"
#include "sound/music.h"
#include "translation/translation.h"
#include "window/advisors.h"
#include "window/city.h"
#include "window/imperium_regions.h"
#include "window/imperium_war.h"
#include "window/plain_message_dialog.h"

#define ROW_HEIGHT 20
#define TABLE_Y 108
#define COLUMN_NAME 60
#define COLUMN_TERRAIN 200
#define COLUMN_STATUS 300
#define COLUMN_POPULATION 410
#define COLUMN_SWITCH 480
#define SWITCH_WIDTH 96

#define ROWS_PER_PAGE 13

#define BUTTON_FOUND (ROWS_PER_PAGE + 1)
#define BUTTON_WAR (ROWS_PER_PAGE + 2)
#define BUTTON_CLOSE (ROWS_PER_PAGE + 3)
#define BUTTON_PREVIOUS (ROWS_PER_PAGE + 4)
#define BUTTON_NEXT (ROWS_PER_PAGE + 5)
#define NUM_BUTTONS (ROWS_PER_PAGE + 5)

static void button_switch(const generic_button *button);
static void button_found(const generic_button *button);
static void button_war(const generic_button *button);
static void button_close(const generic_button *button);
static void button_page(const generic_button *button);

static generic_button buttons[NUM_BUTTONS];

static struct {
    unsigned int focus_button_id;
    int page;
} data;

static void init_bottom_button(int id, int x, void (*handler)(const generic_button *))
{
    generic_button *b = &buttons[id - 1];
    b->x = x;
    b->y = 392;
    b->width = 168;
    b->height = 20;
    b->left_click_handler = handler;
}

static void init_page_button(int id, int x, int direction)
{
    generic_button *b = &buttons[id - 1];
    b->x = x;
    b->y = 365;
    b->width = 28;
    b->height = 18;
    b->left_click_handler = button_page;
    b->parameter1 = direction;
}

static void init_buttons(void)
{
    for (int i = 0; i < ROWS_PER_PAGE; i++) {
        generic_button *b = &buttons[i];
        b->x = COLUMN_SWITCH;
        b->y = TABLE_Y + i * ROW_HEIGHT - 3;
        b->width = SWITCH_WIDTH;
        b->height = ROW_HEIGHT - 2;
        b->left_click_handler = button_switch;
        b->parameter1 = i;
    }
    init_bottom_button(BUTTON_FOUND, 56, button_found);
    init_bottom_button(BUTTON_WAR, 236, button_war);
    init_bottom_button(BUTTON_CLOSE, 416, button_close);
    init_page_button(BUTTON_PREVIOUS, 516, -1);
    init_page_button(BUTTON_NEXT, 548, 1);
}

static int num_pages(const imperium_realm *realm)
{
    int pages = (realm->num_cities + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE;
    return pages < 1 ? 1 : pages;
}

static void draw_button(int id, translation_key text)
{
    const generic_button *b = &buttons[id - 1];
    button_border_draw(b->x, b->y, b->width, b->height, data.focus_button_id == (unsigned int) id);
    text_draw_centered(translation_for(text), b->x, b->y + 5, b->width, FONT_NORMAL_BLACK, 0);
}

static void draw_page_button(int id, const char *text)
{
    const generic_button *b = &buttons[id - 1];
    button_border_draw(b->x, b->y, b->width, b->height, data.focus_button_id == (unsigned int) id);
    text_draw_centered(string_from_ascii(text), b->x, b->y + 4, b->width, FONT_NORMAL_WHITE, 0);
}

/** Pacification of an outpost, or the waves of a campaign in a war camp. */
static void draw_city_state(void)
{
    if (imperium_war_is_active()) {
        int next = imperium_war_months_to_next_wave();
        int wave = imperium_war_waves_sent() + (next > 0 ? 1 : 0);
        int width = text_draw(translation_for(TR_IMPERIUM_WAR_STATUS), 56, 64, FONT_NORMAL_BLACK, 0);
        width += text_draw_number(wave, '@', "", 56 + width, 64, FONT_NORMAL_BLACK, 0);
        width += text_draw(translation_for(TR_IMPERIUM_WAR_STATUS_OF), 56 + width, 64, FONT_NORMAL_BLACK, 0);
        if (next > 0) {
            width += text_draw(translation_for(TR_IMPERIUM_WAR_STATUS_NEXT), 56 + width, 64, FONT_NORMAL_BLACK, 0);
            width += text_draw_number(next, '@', "", 56 + width, 64, FONT_NORMAL_BLACK, 0);
            text_draw(translation_for(TR_IMPERIUM_WAR_STATUS_MONTHS), 56 + width, 64, FONT_NORMAL_BLACK, 0);
        } else {
            text_draw(translation_for(TR_IMPERIUM_WAR_STATUS_ATTACKING), 56 + width, 64, FONT_NORMAL_BLACK, 0);
        }
        return;
    }
    if (!imperium_outpost_is_unpacified()) {
        return;
    }
    const imperium_city *city = imperium_realm_current_city();
    if (city && city->region >= IMPERIUM_REGION_FREE_MAX) {
        text_draw(translation_for(TR_IMPERIUM_WAR_FAILED_HINT), 56, 64, FONT_NORMAL_BLACK, 0);
        return;
    }
    int width = text_draw(translation_for(TR_IMPERIUM_PACIFICATION), 56, 64, FONT_NORMAL_BLACK, 0);
    width += text_draw_number(imperium_outpost_peace_months(), '@', "", 56 + width, 64, FONT_NORMAL_BLACK, 0);
    width += text_draw(translation_for(TR_IMPERIUM_PACIFICATION_MONTHS), 56 + width, 64, FONT_NORMAL_BLACK, 0);
    text_draw(translation_for(imperium_outpost_has_fort() ? TR_IMPERIUM_FORT_YES : TR_IMPERIUM_FORT_NO),
        56 + width, 64, FONT_NORMAL_BLACK, 0);
}

static void draw_utf8(const char *utf8, int x, int y, font_t font)
{
    uint8_t text[IMPERIUM_NAME_MAX];
    encoding_from_utf8(utf8, text, IMPERIUM_NAME_MAX);
    text_draw(text, x, y, font, 0);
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

static int can_switch(const imperium_realm *realm, int index)
{
    return realm && index < realm->num_cities && realm->cities[index].id != imperium_realm_current_city_id();
}

static void draw_foreground(void)
{
    graphics_in_dialog();

    outer_panel_draw(32, 32, 36, 25);
    const imperium_realm *realm = imperium_realm_get_current();
    if (!realm) {
        graphics_reset_dialog();
        return;
    }
    uint8_t title[IMPERIUM_NAME_MAX];
    encoding_from_utf8(realm->name, title, IMPERIUM_NAME_MAX);
    text_draw_centered(title, 48, 46, 544, FONT_LARGE_BLACK, 0);
    draw_city_state();

    inner_panel_draw(48, 80, 34, 19);
    text_draw(translation_for(TR_IMPERIUM_REALM_CITY), COLUMN_NAME, 88, FONT_NORMAL_WHITE, 0);
    text_draw(translation_for(TR_IMPERIUM_REALM_TERRAIN), COLUMN_TERRAIN, 88, FONT_NORMAL_WHITE, 0);
    text_draw(translation_for(TR_IMPERIUM_REALM_STATUS), COLUMN_STATUS, 88, FONT_NORMAL_WHITE, 0);
    text_draw(translation_for(TR_IMPERIUM_REALM_POPULATION), COLUMN_POPULATION, 88, FONT_NORMAL_WHITE, 0);

    int pages = num_pages(realm);
    if (data.page >= pages) {
        data.page = pages - 1;
    }
    if (pages > 1) {
        int width = text_draw_number(data.page + 1, '@', "/", 452, 370, FONT_NORMAL_WHITE, 0);
        text_draw_number(pages, '@', "", 452 + width, 370, FONT_NORMAL_WHITE, 0);
        draw_page_button(BUTTON_PREVIOUS, "<");
        draw_page_button(BUTTON_NEXT, ">");
    }

    int current_id = imperium_realm_current_city_id();
    int first = data.page * ROWS_PER_PAGE;
    for (int row = 0; row < ROWS_PER_PAGE && first + row < realm->num_cities; row++) {
        int i = first + row;
        const imperium_city *city = &realm->cities[i];
        int y = TABLE_Y + row * ROW_HEIGHT;
        int is_current = city->id == current_id;
        font_t font = is_current ? FONT_NORMAL_GREEN : FONT_NORMAL_WHITE;
        draw_utf8(city->name, COLUMN_NAME, y, font);
        text_draw(translation_for(imperium_terrain_name(city->terrain)), COLUMN_TERRAIN, y, font, 0);
        text_draw(translation_for(status_text(city->status)), COLUMN_STATUS, y, font, 0);
        text_draw_number(is_current ? city_population() : city->population, '@', " ", COLUMN_POPULATION, y, font, 0);
        if (is_current) {
            text_draw(translation_for(TR_IMPERIUM_REALM_CURRENT), COLUMN_SWITCH + 8, y, FONT_NORMAL_GREEN, 0);
        } else {
            const generic_button *b = &buttons[row];
            button_border_draw(b->x, b->y, b->width, b->height, data.focus_button_id == (unsigned int) row + 1);
            text_draw_centered(translation_for(TR_IMPERIUM_REALM_SWITCH), b->x, b->y + 4, b->width,
                FONT_NORMAL_WHITE, 0);
        }
    }

    int tribute = 0;
    for (int i = 0; i < campaign_provinces_count_active(); i++) {
        tribute += campaign_provinces_tribute_per_delivery(campaign_provinces_get_active(i));
    }
    int width = text_draw(translation_for(TR_IMPERIUM_REALM_TRIBUTE), COLUMN_NAME, 370, FONT_NORMAL_WHITE, 0);
    text_draw_number(tribute, '@', " Dn", COLUMN_NAME + width, 370, FONT_NORMAL_WHITE, 0);

    draw_button(BUTTON_FOUND, TR_IMPERIUM_REALM_FOUND);
    draw_button(BUTTON_WAR, TR_IMPERIUM_REALM_WAR);
    draw_button(BUTTON_CLOSE, TR_IMPERIUM_PROVINCES_CLOSE);

    graphics_reset_dialog();
}

static void handle_input(const mouse *m, const hotkeys *h)
{
    const imperium_realm *realm = imperium_realm_get_current();
    int num_buttons = realm && num_pages(realm) > 1 ? NUM_BUTTONS : BUTTON_CLOSE;
    if (generic_buttons_handle_mouse(mouse_in_dialog(m), 0, 0, buttons, num_buttons, &data.focus_button_id)) {
        return;
    }
    if (input_go_back_requested(m, h)) {
        window_advisors_show();
    }
}

static void button_switch(const generic_button *button)
{
    const imperium_realm *realm = imperium_realm_get_current();
    int index = data.page * ROWS_PER_PAGE + button->parameter1;
    if (!can_switch(realm, index)) {
        return;
    }
    if (!imperium_realm_switch_to_city(realm->cities[index].id)) {
        window_city_show();
        window_plain_message_dialog_show(TR_IMPERIUM_MAIN_MENU, TR_IMPERIUM_SWITCH_FAILED, 1);
        return;
    }
    sound_music_update(1);
    window_city_show();
}

static void button_found(const generic_button *button)
{
    window_imperium_regions_show();
}

static void button_war(const generic_button *button)
{
    window_imperium_war_show();
}

static void button_page(const generic_button *button)
{
    const imperium_realm *realm = imperium_realm_get_current();
    if (!realm) {
        return;
    }
    int pages = num_pages(realm);
    data.page = (data.page + button->parameter1 + pages) % pages;
}

static void button_close(const generic_button *button)
{
    window_advisors_show();
}

void window_imperium_realm_show(void)
{
    init_buttons();
    window_type window = {
        WINDOW_IMPERIUM_REALM,
        window_advisors_draw_dialog_background,
        draw_foreground,
        handle_input
    };
    window_show(&window);
}
