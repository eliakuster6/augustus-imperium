#include "imperium_regions.h"

#include "core/string.h"
#include "game/imperium/realm.h"
#include "game/imperium/region.h"
#include "game/imperium/terrain_type.h"
#include "game/resource.h"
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
#include "window/advisors.h"
#include "window/city.h"
#include "window/imperium_realm.h"
#include "window/plain_message_dialog.h"
#include "window/popup_dialog.h"

#define ROW_HEIGHT 22
#define TABLE_Y 110
#define ROW_X 52
#define ROW_WIDTH 536
#define COLUMN_NAME 60
#define COLUMN_TERRAIN 190
#define COLUMN_RESOURCES 290
#define CONFIRM_TEXT_MAX 300
#define LACKING_TEXT_MAX 300

#define BUTTON_BACK (IMPERIUM_REGION_FREE_MAX + 1)

static void button_region(const generic_button *button);
static void button_back(const generic_button *button);

static generic_button buttons[IMPERIUM_REGION_FREE_MAX + 1];

static struct {
    unsigned int focus_button_id;
    imperium_region selected;
    uint8_t confirm_text[CONFIRM_TEXT_MAX];
} data;

static void init_buttons(void)
{
    for (int i = 0; i < IMPERIUM_REGION_FREE_MAX; i++) {
        generic_button *b = &buttons[i];
        b->x = ROW_X;
        b->y = TABLE_Y + i * ROW_HEIGHT - 4;
        b->width = ROW_WIDTH;
        b->height = ROW_HEIGHT - 2;
        b->left_click_handler = button_region;
        b->parameter1 = i;
    }
    generic_button *back = &buttons[BUTTON_BACK - 1];
    back->x = 256;
    back->y = 442;
    back->width = 128;
    back->height = 20;
    back->left_click_handler = button_back;
}

static int is_taken(imperium_region region)
{
    return imperium_realm_can_found_outpost(region) == IMPERIUM_FOUND_REGION_TAKEN;
}

static void draw_resources(imperium_region region, int x, int y)
{
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (imperium_region_can_produce(region, r)) {
            image_draw(resource_get_data(r)->image.icon, x, y - 4, COLOR_MASK_NONE, SCALE_NONE);
            x += 24;
        }
    }
}

void window_imperium_regions_draw_description(imperium_region region, int x, int y, int width)
{
    y += text_draw_multiline(translation_for(imperium_terrain_description(imperium_region_terrain(region))), x, y,
        width, 0, FONT_NORMAL_BLACK, 0);

    uint8_t text[LACKING_TEXT_MAX];
    uint8_t *cursor = string_copy(translation_for(TR_IMPERIUM_REGIONS_LACKING), text, LACKING_TEXT_MAX);
    int count = 0;
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (imperium_region_lacks_resource(region, r)) {
            cursor = string_copy(string_from_ascii(count ? ", " : " "), cursor, LACKING_TEXT_MAX - (cursor - text));
            cursor = string_copy(resource_get_data(r)->text, cursor, LACKING_TEXT_MAX - (cursor - text));
            count++;
        }
    }
    if (count) {
        text_draw(text, x, y, FONT_NORMAL_BLACK, 0);
    }
}

static void draw_foreground(void)
{
    graphics_in_dialog();

    outer_panel_draw(32, 16, 36, 29);
    text_draw_centered(translation_for(TR_IMPERIUM_REGIONS_TITLE), 48, 30, 544, FONT_LARGE_BLACK, 0);
    text_draw_multiline(translation_for(TR_IMPERIUM_REGIONS_COST), 56, 62, 528, 0, FONT_NORMAL_BLACK, 0);

    inner_panel_draw(48, 98, 34, 18);
    for (int i = 0; i < IMPERIUM_REGION_FREE_MAX; i++) {
        imperium_region region = i;
        imperium_terrain_type terrain = imperium_region_terrain(region);
        int y = TABLE_Y + i * ROW_HEIGHT;
        int taken = is_taken(region);
        font_t font = taken ? FONT_NORMAL_PLAIN : FONT_NORMAL_WHITE;
        color_t color = taken ? COLOR_FONT_LIGHT_GRAY : 0;
        if (!taken && data.focus_button_id == (unsigned int) i + 1) {
            button_border_draw(ROW_X, y - 4, ROW_WIDTH, ROW_HEIGHT - 2, 1);
        }
        text_draw(translation_for(imperium_region_name(region)), COLUMN_NAME, y, font, color);
        text_draw(translation_for(imperium_terrain_name(terrain)), COLUMN_TERRAIN, y, font, color);
        if (taken) {
            text_draw(translation_for(TR_IMPERIUM_REGIONS_SETTLED), COLUMN_RESOURCES, y, font, color);
        } else {
            draw_resources(region, COLUMN_RESOURCES, y);
        }
    }

    // advantages and disadvantages of the region under the mouse
    unsigned int focus = data.focus_button_id;
    if (focus >= 1 && focus <= IMPERIUM_REGION_FREE_MAX) {
        window_imperium_regions_draw_description(focus - 1, 56, 390, 528);
    } else {
        text_draw_multiline(translation_for(TR_IMPERIUM_REGIONS_HINT), 56, 396, 528, 0, FONT_NORMAL_BLACK, 0);
    }

    const generic_button *back = &buttons[BUTTON_BACK - 1];
    button_border_draw(back->x, back->y, back->width, back->height, data.focus_button_id == BUTTON_BACK);
    text_draw_centered(translation_for(TR_BUTTON_CANCEL), back->x, back->y + 5, back->width, FONT_NORMAL_BLACK, 0);

    graphics_reset_dialog();
}

static void handle_input(const mouse *m, const hotkeys *h)
{
    if (generic_buttons_handle_mouse(mouse_in_dialog(m), 0, 0, buttons, IMPERIUM_REGION_FREE_MAX + 1,
        &data.focus_button_id)) {
        return;
    }
    if (input_go_back_requested(m, h)) {
        window_imperium_realm_show();
    }
}

static translation_key reason_text(imperium_found_result result)
{
    switch (result) {
        case IMPERIUM_FOUND_NO_MONEY: return TR_IMPERIUM_FOUND_NO_MONEY;
        case IMPERIUM_FOUND_NO_PEOPLE: return TR_IMPERIUM_FOUND_NO_PEOPLE;
        case IMPERIUM_FOUND_MAX_CITIES: return TR_IMPERIUM_FOUND_MAX_CITIES;
        default: return TR_IMPERIUM_FOUND_FAILED;
    }
}

static void confirm_found(int accepted, int checked)
{
    if (!accepted) {
        return;
    }
    imperium_found_result result = imperium_realm_can_found_outpost(data.selected);
    if (result != IMPERIUM_FOUND_OK) {
        window_plain_message_dialog_show(TR_IMPERIUM_REALM_FOUND, reason_text(result), 1);
        return;
    }
    if (!imperium_realm_found_outpost(data.selected)) {
        window_city_show();
        window_plain_message_dialog_show(TR_IMPERIUM_REALM_FOUND, TR_IMPERIUM_FOUND_FAILED, 1);
        return;
    }
    sound_music_update(1);
    window_city_show();
}

static void button_region(const generic_button *button)
{
    imperium_region region = button->parameter1;
    imperium_found_result result = imperium_realm_can_found_outpost(region);
    if (result == IMPERIUM_FOUND_REGION_TAKEN) {
        return;
    }
    if (result != IMPERIUM_FOUND_OK) {
        window_plain_message_dialog_show(TR_IMPERIUM_REALM_FOUND, reason_text(result), 1);
        return;
    }
    data.selected = region;
    uint8_t *cursor = string_copy(translation_for(TR_IMPERIUM_REGIONS_CONFIRM), data.confirm_text, CONFIRM_TEXT_MAX);
    cursor = string_copy(translation_for(imperium_region_name(region)), cursor,
        CONFIRM_TEXT_MAX - (cursor - data.confirm_text));
    string_copy(string_from_ascii("?"), cursor, CONFIRM_TEXT_MAX - (cursor - data.confirm_text));
    window_popup_dialog_show_confirmation(translation_for(TR_IMPERIUM_REALM_FOUND), data.confirm_text, 0,
        confirm_found);
}

static void button_back(const generic_button *button)
{
    window_imperium_realm_show();
}

void window_imperium_regions_show(void)
{
    init_buttons();
    window_type window = {
        WINDOW_IMPERIUM_REGIONS,
        window_advisors_draw_dialog_background,
        draw_foreground,
        handle_input
    };
    window_show(&window);
}
