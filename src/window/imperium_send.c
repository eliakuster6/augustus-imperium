#include "imperium_send.h"

#include "building/warehouse.h"
#include "city/finance.h"
#include "core/encoding.h"
#include "core/string.h"
#include "game/imperium/realm.h"
#include "game/resource.h"
#include "graphics/button.h"
#include "graphics/generic_button.h"
#include "graphics/graphics.h"
#include "graphics/panel.h"
#include "graphics/text.h"
#include "graphics/window.h"
#include "input/input.h"
#include "translation/translation.h"
#include "window/advisors.h"
#include "window/imperium_realm.h"
#include "window/plain_message_dialog.h"
#include "window/text_input.h"

#include <string.h>

#define MAX_PLAYERS 16
#define LABEL_X 64
#define VALUE_X 236
#define VALUE_WIDTH 200
#define ROW_Y 92
#define ROW_STEP 28
#define MONEY_STEP 100

enum {
    ROW_TARGET = 0,
    ROW_MONEY,
    ROW_GOODS_1,
    ROW_GOODS_2,
    ROW_GOODS_3,
    ROW_SOLDIERS,
    ROW_PLAYER,
    ROW_TEXT,
    NUM_ROWS
};

static void button_arrow(const generic_button *button);
static void button_amount(const generic_button *button);
static void button_text(const generic_button *button);
static void button_send(const generic_button *button);
static void button_back(const generic_button *button);

/* per row: < > on the value, and for goods - + on the loads */
#define NUM_ROW_BUTTONS (NUM_ROWS * 4)
#define BUTTON_SEND (NUM_ROW_BUTTONS + 1)
#define BUTTON_BACK (NUM_ROW_BUTTONS + 2)
#define NUM_BUTTONS (NUM_ROW_BUTTONS + 2)

static generic_button buttons[NUM_BUTTONS];

static struct {
    unsigned int focus_button_id;
    int target_index;      /**< Index into the realm's cities */
    imperium_shipment shipment;
    char players[MAX_PLAYERS][IMPERIUM_PLAYER_NAME_MAX];
    int num_players;
    int player_index;
    uint8_t message[IMPERIUM_MESSAGE_MAX];
} data;

static void init_button(int index, int x, int y, int width, void (*handler)(const generic_button *), int p1, int p2)
{
    generic_button *b = &buttons[index];
    b->x = x;
    b->y = y;
    b->width = width;
    b->height = 20;
    b->left_click_handler = handler;
    b->parameter1 = p1;
    b->parameter2 = p2;
}

static void init_buttons(void)
{
    memset(buttons, 0, sizeof(buttons));
    for (int row = 0; row < NUM_ROWS; row++) {
        int y = ROW_Y + row * ROW_STEP - 4;
        int base = row * 4;
        if (row == ROW_TEXT) {
            init_button(base, VALUE_X - 28, y, VALUE_WIDTH + 56, button_text, row, 0);
            continue;
        }
        if (row == ROW_MONEY || row == ROW_SOLDIERS) {
            init_button(base, VALUE_X - 28, y, 24, button_amount, row, -1);
            init_button(base + 1, VALUE_X + VALUE_WIDTH + 4, y, 24, button_amount, row, 1);
            continue;
        }
        init_button(base, VALUE_X - 28, y, 24, button_arrow, row, -1);
        init_button(base + 1, VALUE_X + VALUE_WIDTH + 4, y, 24, button_arrow, row, 1);
        if (row >= ROW_GOODS_1 && row <= ROW_GOODS_3) {
            init_button(base + 2, 500, y, 24, button_amount, row, -1);
            init_button(base + 3, 556, y, 24, button_amount, row, 1);
        }
    }
    init_button(BUTTON_SEND - 1, 96, 424, 200, button_send, 0, 0);
    init_button(BUTTON_BACK - 1, 344, 424, 200, button_back, 0, 0);
}

static const imperium_city *target_city(void)
{
    const imperium_realm *realm = imperium_realm_get_current();
    if (!realm || data.target_index < 0 || data.target_index >= realm->num_cities) {
        return 0;
    }
    return &realm->cities[data.target_index];
}

/** Moves to the next city that is not the current one. */
static void step_target(int direction)
{
    const imperium_realm *realm = imperium_realm_get_current();
    if (!realm || realm->num_cities < 2) {
        data.target_index = -1;
        return;
    }
    int current = imperium_realm_current_city_id();
    int index = data.target_index;
    for (int i = 0; i < realm->num_cities; i++) {
        index = (index + direction + realm->num_cities) % realm->num_cities;
        if (realm->cities[index].id != current) {
            data.target_index = index;
            return;
        }
    }
}

static int available_loads(int resource)
{
    return resource > RESOURCE_NONE ? building_warehouses_count_available_resource(resource, 0, 0) : 0;
}

static int is_chosen_elsewhere(int resource, int row)
{
    for (int i = 0; i < IMPERIUM_SHIPMENT_GOODS; i++) {
        if (i != row && data.shipment.resource[i] == resource) {
            return 1;
        }
    }
    return 0;
}

/** Steps through the goods in the warehouses, and "none". */
static void step_resource(int slot, int direction)
{
    int resource = data.shipment.resource[slot];
    for (int i = 0; i < RESOURCE_MAX + 1; i++) {
        resource += direction;
        if (resource >= RESOURCE_MAX) {
            resource = RESOURCE_NONE;
        } else if (resource < RESOURCE_NONE) {
            resource = RESOURCE_MAX - 1;
        }
        if (resource == RESOURCE_NONE ||
            (resource >= RESOURCE_MIN && resource_get_data(resource)->xml_attr_name &&
            available_loads(resource) > 0 && !is_chosen_elsewhere(resource, slot))) {
            break;
        }
    }
    data.shipment.resource[slot] = resource;
    int available = available_loads(resource);
    data.shipment.loads[slot] = resource == RESOURCE_NONE ? 0 : (available < 1 ? 0 : 1);
}

static void draw_arrows(int row, int with_amount)
{
    int base = row * 4;
    for (int i = 0; i < (with_amount ? 4 : 2); i++) {
        const generic_button *b = &buttons[base + i];
        const char *label = (i == 0) ? "<" : (i == 1) ? ">" : (i == 2) ? "-" : "+";
        if (row == ROW_MONEY || row == ROW_SOLDIERS) {
            label = i == 0 ? "-" : "+";
        }
        button_border_draw(b->x, b->y, b->width, b->height, data.focus_button_id == (unsigned int) (base + i + 1));
        text_draw_centered(string_from_ascii(label), b->x, b->y + 5, b->width, FONT_NORMAL_BLACK, 0);
    }
}

static void draw_utf8_centered(const char *utf8, int x, int y, int width, font_t font)
{
    uint8_t text[IMPERIUM_NOTICE_TEXT_MAX];
    encoding_from_utf8(utf8, text, sizeof(text));
    text_draw_centered(text, x, y, width, font, 0);
}

static void draw_label(int row, translation_key label)
{
    text_draw(translation_for(label), LABEL_X, ROW_Y + row * ROW_STEP, FONT_NORMAL_BLACK, 0);
}

static void draw_foreground(void)
{
    graphics_in_dialog();
    outer_panel_draw(32, 32, 36, 27);
    text_draw_centered(translation_for(TR_IMPERIUM_SEND_TITLE), 48, 46, 544, FONT_LARGE_BLACK, 0);

    // delivery
    draw_label(ROW_TARGET, TR_IMPERIUM_SEND_TO_CITY);
    const imperium_city *target = target_city();
    if (target) {
        draw_utf8_centered(target->name, VALUE_X, ROW_Y, VALUE_WIDTH, FONT_NORMAL_BLACK);
        draw_arrows(ROW_TARGET, 0);
    } else {
        text_draw_centered(translation_for(TR_IMPERIUM_SEND_NO_CITY), VALUE_X, ROW_Y, VALUE_WIDTH,
            FONT_NORMAL_BLACK, 0);
    }

    draw_label(ROW_MONEY, TR_IMPERIUM_SEND_MONEY);
    text_draw_number_centered(data.shipment.money, VALUE_X, ROW_Y + ROW_MONEY * ROW_STEP, VALUE_WIDTH,
        FONT_NORMAL_BLACK);
    draw_arrows(ROW_MONEY, 0);

    for (int slot = 0; slot < IMPERIUM_SHIPMENT_GOODS; slot++) {
        int row = ROW_GOODS_1 + slot;
        int y = ROW_Y + row * ROW_STEP;
        draw_label(row, TR_IMPERIUM_SEND_GOODS);
        int resource = data.shipment.resource[slot];
        if (resource > RESOURCE_NONE) {
            text_draw_centered(resource_get_data(resource)->text, VALUE_X, y, VALUE_WIDTH, FONT_NORMAL_BLACK, 0);
            text_draw_number_centered(data.shipment.loads[slot], 524, y, 32, FONT_NORMAL_BLACK);
            draw_arrows(row, 1);
        } else {
            text_draw_centered(translation_for(TR_IMPERIUM_SEND_NOTHING), VALUE_X, y, VALUE_WIDTH,
                FONT_NORMAL_BLACK, 0);
            draw_arrows(row, 0);
        }
    }

    draw_label(ROW_SOLDIERS, TR_IMPERIUM_SEND_SOLDIERS);
    text_draw_number_centered(data.shipment.soldiers, VALUE_X, ROW_Y + ROW_SOLDIERS * ROW_STEP, VALUE_WIDTH,
        FONT_NORMAL_BLACK);
    draw_arrows(ROW_SOLDIERS, 0);

    // message
    draw_label(ROW_PLAYER, TR_IMPERIUM_SEND_TO_PLAYER);
    if (data.num_players) {
        draw_utf8_centered(data.players[data.player_index], VALUE_X, ROW_Y + ROW_PLAYER * ROW_STEP, VALUE_WIDTH,
            FONT_NORMAL_BLACK);
        draw_arrows(ROW_PLAYER, 0);
    } else {
        text_draw_centered(translation_for(TR_IMPERIUM_SEND_NO_PLAYER), VALUE_X, ROW_Y + ROW_PLAYER * ROW_STEP,
            VALUE_WIDTH, FONT_NORMAL_BLACK, 0);
    }
    draw_label(ROW_TEXT, TR_IMPERIUM_SEND_MESSAGE);
    const generic_button *text_button = &buttons[ROW_TEXT * 4];
    button_border_draw(text_button->x, text_button->y, text_button->width, text_button->height,
        data.focus_button_id == (unsigned int) (ROW_TEXT * 4 + 1));
    text_draw_ellipsized(data.message[0] ? data.message : translation_for(TR_IMPERIUM_SEND_WRITE),
        text_button->x + 6, text_button->y + 5, text_button->width - 12, FONT_NORMAL_BLACK, 0);

    text_draw_multiline(translation_for(TR_IMPERIUM_SEND_HINT), 56, 318, 528, 0, FONT_NORMAL_BLACK, 0);

    const generic_button *send = &buttons[BUTTON_SEND - 1];
    button_border_draw(send->x, send->y, send->width, send->height, data.focus_button_id == BUTTON_SEND);
    text_draw_centered(translation_for(TR_IMPERIUM_SEND_BUTTON), send->x, send->y + 5, send->width,
        FONT_NORMAL_BLACK, 0);
    const generic_button *back = &buttons[BUTTON_BACK - 1];
    button_border_draw(back->x, back->y, back->width, back->height, data.focus_button_id == BUTTON_BACK);
    text_draw_centered(translation_for(TR_BUTTON_CANCEL), back->x, back->y + 5, back->width, FONT_NORMAL_BLACK, 0);

    graphics_reset_dialog();
}

static void handle_input(const mouse *m, const hotkeys *h)
{
    if (generic_buttons_handle_mouse(mouse_in_dialog(m), 0, 0, buttons, NUM_BUTTONS, &data.focus_button_id)) {
        return;
    }
    if (input_go_back_requested(m, h)) {
        window_imperium_realm_show();
    }
}

static void button_arrow(const generic_button *button)
{
    int row = button->parameter1;
    int direction = button->parameter2;
    if (row == ROW_TARGET) {
        step_target(direction);
    } else if (row >= ROW_GOODS_1 && row <= ROW_GOODS_3) {
        step_resource(row - ROW_GOODS_1, direction);
    } else if (row == ROW_PLAYER && data.num_players) {
        data.player_index = (data.player_index + direction + data.num_players) % data.num_players;
    }
}

static void button_amount(const generic_button *button)
{
    int row = button->parameter1;
    int direction = button->parameter2;
    if (row == ROW_MONEY) {
        int money = data.shipment.money + direction * MONEY_STEP;
        int treasury = city_finance_treasury();
        if (money > treasury) {
            money = treasury - treasury % MONEY_STEP;
        }
        data.shipment.money = money < 0 ? 0 : money;
        return;
    }
    if (row == ROW_SOLDIERS) {
        int soldiers = data.shipment.soldiers + direction;
        int available = imperium_realm_available_soldiers();
        if (soldiers > available) {
            soldiers = available;
        }
        data.shipment.soldiers = soldiers < 0 ? 0 : soldiers;
        return;
    }
    int slot = row - ROW_GOODS_1;
    if (slot < 0 || slot >= IMPERIUM_SHIPMENT_GOODS || data.shipment.resource[slot] <= RESOURCE_NONE) {
        return;
    }
    int loads = data.shipment.loads[slot] + direction;
    int available = available_loads(data.shipment.resource[slot]);
    if (loads > available) {
        loads = available;
    }
    data.shipment.loads[slot] = loads < 0 ? 0 : loads;
}

static void message_entered(const uint8_t *text)
{
    string_copy(text, data.message, IMPERIUM_MESSAGE_MAX);
}

static void button_text(const generic_button *button)
{
    window_text_input_show(translation_for(TR_IMPERIUM_SEND_MESSAGE), 0, data.message, IMPERIUM_MESSAGE_MAX / 2,
        message_entered);
}

static int shipment_has_content(void)
{
    if (data.shipment.money > 0 || data.shipment.soldiers > 0) {
        return 1;
    }
    for (int i = 0; i < IMPERIUM_SHIPMENT_GOODS; i++) {
        if (data.shipment.resource[i] > RESOURCE_NONE && data.shipment.loads[i] > 0) {
            return 1;
        }
    }
    return 0;
}

static void button_send(const generic_button *button)
{
    int sent_delivery = 0;
    int sent_message = 0;
    int failed = 0;
    const imperium_city *target = target_city();
    if (target && shipment_has_content()) {
        if (imperium_realm_send_shipment(target->id, &data.shipment)) {
            sent_delivery = 1;
            memset(&data.shipment, 0, sizeof(data.shipment));
        } else {
            failed = 1;
        }
    }
    if (data.num_players && data.message[0]) {
        char text[IMPERIUM_NOTICE_TEXT_MAX];
        encoding_to_utf8(data.message, text, sizeof(text), 0);
        if (imperium_realm_send_message(data.players[data.player_index], text)) {
            sent_message = 1;
            data.message[0] = 0;
        } else {
            failed = 1;
        }
    }
    if (failed) {
        window_plain_message_dialog_show(TR_IMPERIUM_SEND_TITLE, TR_IMPERIUM_SEND_FAILED, 1);
    } else if (sent_delivery || sent_message) {
        window_plain_message_dialog_show(TR_IMPERIUM_SEND_TITLE, TR_IMPERIUM_SEND_DONE, 1);
    }
}

static void button_back(const generic_button *button)
{
    window_imperium_realm_show();
}

void window_imperium_send_show(void)
{
    init_buttons();
    memset(&data.shipment, 0, sizeof(data.shipment));
    for (int i = 0; i < IMPERIUM_SHIPMENT_GOODS; i++) {
        data.shipment.resource[i] = RESOURCE_NONE;
    }
    data.message[0] = 0;
    data.target_index = -1;
    step_target(1);
    imperium_realm_refresh();
    data.num_players = imperium_realm_other_players(data.players, MAX_PLAYERS);
    data.player_index = 0;
    window_type window = {
        WINDOW_IMPERIUM_SEND,
        window_advisors_draw_dialog_background,
        draw_foreground,
        handle_input
    };
    window_show(&window);
}
