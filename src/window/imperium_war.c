#include "imperium_war.h"

#include "core/string.h"
#include "game/imperium/realm.h"
#include "game/imperium/region.h"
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
#include "window/imperium_realm.h"
#include "window/plain_message_dialog.h"
#include "window/popup_dialog.h"

#define NUM_PROVINCES (IMPERIUM_REGION_MAX - IMPERIUM_REGION_FREE_MAX)
#define ROW_HEIGHT 20
#define TABLE_Y 136
#define ROW_X 52
#define ROW_WIDTH 536
#define COLUMN_EMPIRE 60
#define COLUMN_PROVINCE 206
#define COLUMN_TERRAIN 336
#define COLUMN_STATUS 430
#define CONFIRM_TEXT_MAX 300

#define BUTTON_BACK (NUM_PROVINCES + 1)

static void button_province(const generic_button *button);
static void button_back(const generic_button *button);

static generic_button buttons[NUM_PROVINCES + 1];

static struct {
    unsigned int focus_button_id;
    imperium_region selected;
    uint8_t confirm_text[CONFIRM_TEXT_MAX];
} data;

static void init_buttons(void)
{
    for (int i = 0; i < NUM_PROVINCES; i++) {
        generic_button *b = &buttons[i];
        b->x = ROW_X;
        b->y = TABLE_Y + i * ROW_HEIGHT - 4;
        b->width = ROW_WIDTH;
        b->height = ROW_HEIGHT - 2;
        b->left_click_handler = button_province;
        b->parameter1 = IMPERIUM_REGION_FREE_MAX + i;
    }
    generic_button *back = &buttons[BUTTON_BACK - 1];
    back->x = 256;
    back->y = 436;
    back->width = 128;
    back->height = 20;
    back->left_click_handler = button_back;
}

static translation_key status_text(imperium_war_province_status status)
{
    switch (status) {
        case IMPERIUM_WAR_PROVINCE_OPEN: return TR_IMPERIUM_WAR_OPEN;
        case IMPERIUM_WAR_PROVINCE_CAMP: return TR_IMPERIUM_WAR_RUNNING;
        case IMPERIUM_WAR_PROVINCE_FAILED: return TR_IMPERIUM_WAR_FAILED;
        case IMPERIUM_WAR_PROVINCE_CONQUERED: return TR_IMPERIUM_WAR_CONQUERED;
        case IMPERIUM_WAR_PROVINCE_LOCKED:
        default:
            return TR_IMPERIUM_WAR_LOCKED;
    }
}

static int can_be_attacked(imperium_war_province_status status)
{
    return status == IMPERIUM_WAR_PROVINCE_OPEN || status == IMPERIUM_WAR_PROVINCE_FAILED;
}

static void draw_foreground(void)
{
    graphics_in_dialog();

    outer_panel_draw(32, 16, 36, 28);
    text_draw_centered(translation_for(TR_IMPERIUM_WAR_TITLE), 48, 30, 544, FONT_LARGE_BLACK, 0);
    text_draw_multiline(translation_for(TR_IMPERIUM_WAR_REQUIREMENTS), 56, 58, 528, 0, FONT_NORMAL_BLACK, 0);

    inner_panel_draw(48, 110, 34, 17);
    text_draw(translation_for(TR_IMPERIUM_WAR_EMPIRE), COLUMN_EMPIRE, 118, FONT_NORMAL_WHITE, 0);
    text_draw(translation_for(TR_IMPERIUM_WAR_PROVINCE), COLUMN_PROVINCE, 118, FONT_NORMAL_WHITE, 0);
    text_draw(translation_for(TR_IMPERIUM_REALM_TERRAIN), COLUMN_TERRAIN, 118, FONT_NORMAL_WHITE, 0);
    text_draw(translation_for(TR_IMPERIUM_REALM_STATUS), COLUMN_STATUS, 118, FONT_NORMAL_WHITE, 0);

    for (int i = 0; i < NUM_PROVINCES; i++) {
        imperium_region region = IMPERIUM_REGION_FREE_MAX + i;
        imperium_war_province_status status = imperium_war_province_status_get(region);
        int y = TABLE_Y + i * ROW_HEIGHT;
        int active = can_be_attacked(status) || status == IMPERIUM_WAR_PROVINCE_CAMP;
        font_t font = status == IMPERIUM_WAR_PROVINCE_CONQUERED ? FONT_NORMAL_GREEN :
            active ? FONT_NORMAL_WHITE : FONT_NORMAL_PLAIN;
        color_t color = font == FONT_NORMAL_PLAIN ? COLOR_FONT_LIGHT_GRAY : 0;
        if (can_be_attacked(status) && data.focus_button_id == (unsigned int) i + 1) {
            button_border_draw(ROW_X, y - 4, ROW_WIDTH, ROW_HEIGHT - 2, 1);
        }
        if (imperium_region_stage(region) == 0) {
            text_draw(translation_for(imperium_empire_name(imperium_region_empire(region))), COLUMN_EMPIRE, y,
                FONT_NORMAL_WHITE, 0);
        }
        text_draw(translation_for(imperium_region_name(region)), COLUMN_PROVINCE, y, font, color);
        text_draw(translation_for(imperium_terrain_name(imperium_region_terrain(region))), COLUMN_TERRAIN, y,
            font, color);
        text_draw(translation_for(status_text(status)), COLUMN_STATUS, y, font, color);
    }

    // advantages and disadvantages of the province under the mouse
    unsigned int focus = data.focus_button_id;
    if (focus >= 1 && focus <= NUM_PROVINCES) {
        imperium_terrain_type terrain = imperium_region_terrain(IMPERIUM_REGION_FREE_MAX + focus - 1);
        text_draw_multiline(translation_for(imperium_terrain_description(terrain)), 56, 392, 528, 0,
            FONT_NORMAL_BLACK, 0);
    } else {
        text_draw_multiline(translation_for(TR_IMPERIUM_WAR_HINT), 56, 392, 528, 0, FONT_NORMAL_BLACK, 0);
    }

    const generic_button *back = &buttons[BUTTON_BACK - 1];
    button_border_draw(back->x, back->y, back->width, back->height, data.focus_button_id == BUTTON_BACK);
    text_draw_centered(translation_for(TR_BUTTON_CANCEL), back->x, back->y + 5, back->width, FONT_NORMAL_BLACK, 0);

    graphics_reset_dialog();
}

static void handle_input(const mouse *m, const hotkeys *h)
{
    if (generic_buttons_handle_mouse(mouse_in_dialog(m), 0, 0, buttons, NUM_PROVINCES + 1,
        &data.focus_button_id)) {
        return;
    }
    if (input_go_back_requested(m, h)) {
        window_imperium_realm_show();
    }
}

static translation_key reason_text(imperium_war_start_result result)
{
    switch (result) {
        case IMPERIUM_WAR_START_CAMP_ACTIVE: return TR_IMPERIUM_WAR_CAMP_ACTIVE;
        case IMPERIUM_WAR_START_NO_PACIFIED_CITY: return TR_IMPERIUM_WAR_NO_PACIFIED_CITY;
        case IMPERIUM_WAR_START_MAX_CITIES: return TR_IMPERIUM_FOUND_MAX_CITIES;
        case IMPERIUM_WAR_START_NO_MONEY: return TR_IMPERIUM_WAR_NO_MONEY;
        case IMPERIUM_WAR_START_NO_PEOPLE: return TR_IMPERIUM_WAR_NO_PEOPLE;
        default: return TR_IMPERIUM_WAR_START_FAILED;
    }
}

static void confirm_start(int accepted, int checked)
{
    if (!accepted) {
        return;
    }
    imperium_war_start_result result = imperium_war_can_start(data.selected);
    if (result != IMPERIUM_WAR_START_OK) {
        window_plain_message_dialog_show(TR_IMPERIUM_REALM_WAR, reason_text(result), 1);
        return;
    }
    if (!imperium_realm_start_war(data.selected)) {
        window_city_show();
        window_plain_message_dialog_show(TR_IMPERIUM_REALM_WAR, TR_IMPERIUM_WAR_START_FAILED, 1);
        return;
    }
    sound_music_update(1);
    window_city_show();
}

static void button_province(const generic_button *button)
{
    imperium_region region = button->parameter1;
    if (!can_be_attacked(imperium_war_province_status_get(region))) {
        return;
    }
    imperium_war_start_result result = imperium_war_can_start(region);
    if (result != IMPERIUM_WAR_START_OK) {
        window_plain_message_dialog_show(TR_IMPERIUM_REALM_WAR, reason_text(result), 1);
        return;
    }
    data.selected = region;
    uint8_t *cursor = string_copy(translation_for(TR_IMPERIUM_WAR_CONFIRM), data.confirm_text, CONFIRM_TEXT_MAX);
    cursor = string_copy(translation_for(imperium_region_name(region)), cursor,
        CONFIRM_TEXT_MAX - (cursor - data.confirm_text));
    string_copy(translation_for(TR_IMPERIUM_WAR_CONFIRM_END), cursor,
        CONFIRM_TEXT_MAX - (cursor - data.confirm_text));
    window_popup_dialog_show_confirmation(translation_for(TR_IMPERIUM_REALM_WAR), data.confirm_text, 0,
        confirm_start);
}

static void button_back(const generic_button *button)
{
    window_imperium_realm_show();
}

void window_imperium_war_show(void)
{
    init_buttons();
    window_type window = {
        WINDOW_IMPERIUM_WAR,
        window_advisors_draw_dialog_background,
        draw_foreground,
        handle_input
    };
    window_show(&window);
}
