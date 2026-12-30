#include "imperium_realm_list.h"

#include "core/encoding.h"
#include "core/image_group.h"
#include "core/string.h"
#include "game/imperium/realm.h"
#include "graphics/button.h"
#include "graphics/generic_button.h"
#include "graphics/graphics.h"
#include "graphics/image.h"
#include "graphics/lang_text.h"
#include "graphics/panel.h"
#include "graphics/text.h"
#include "graphics/window.h"
#include "input/input.h"
#include "translation/translation.h"
#include "window/imperium_menu.h"
#include "window/plain_message_dialog.h"
#include "window/popup_dialog.h"
#include "window/text_input.h"

#define ROW_HEIGHT 20
#define TABLE_Y 108
#define COLUMN_NAME 60
#define NAME_WIDTH 150
#define COLUMN_WHERE 216
#define COLUMN_CITIES 272
#define COLUMN_DATE 320
#define COLUMN_RENAME 394
#define RENAME_WIDTH 80
#define COLUMN_DELETE 478
#define DELETE_WIDTH 58
#define COLUMN_LOAD 540
#define LOAD_WIDTH 48
#define REALM_NAME_LENGTH 30
#define ROWS_PER_PAGE 11
#define BOTTOM_Y 424

#define BUTTON_BACK (ROWS_PER_PAGE + 1)
#define BUTTON_PREVIOUS (ROWS_PER_PAGE + 2)
#define BUTTON_NEXT (ROWS_PER_PAGE + 3)
#define NUM_BUTTONS (ROWS_PER_PAGE + 3)

static void button_load(const generic_button *button);
static void button_rename(const generic_button *button);
static void button_delete(const generic_button *button);
static void button_back(const generic_button *button);
static void button_page(const generic_button *button);

static generic_button buttons[NUM_BUTTONS];
static generic_button rename_buttons[ROWS_PER_PAGE];
static generic_button delete_buttons[ROWS_PER_PAGE];

static struct {
    unsigned int focus_button_id;
    unsigned int rename_focus;
    unsigned int delete_focus;
    int page;
    int renaming;     /**< Index of the realm that gets a new name */
    int deleting;     /**< Index of the realm that is about to be deleted */
    imperium_realm_summary realms[IMPERIUM_MAX_LISTED_REALMS];
    int num_realms;
} data;

static void init_buttons(void)
{
    for (int i = 0; i < ROWS_PER_PAGE; i++) {
        generic_button *b = &buttons[i];
        b->x = COLUMN_LOAD;
        b->y = TABLE_Y + i * ROW_HEIGHT - 3;
        b->width = LOAD_WIDTH;
        b->height = ROW_HEIGHT - 2;
        b->left_click_handler = button_load;
        b->parameter1 = i;
        generic_button *rename = &rename_buttons[i];
        *rename = *b;
        rename->x = COLUMN_RENAME;
        rename->width = RENAME_WIDTH;
        rename->left_click_handler = button_rename;
        generic_button *delete_button = &delete_buttons[i];
        *delete_button = *b;
        delete_button->x = COLUMN_DELETE;
        delete_button->width = DELETE_WIDTH;
        delete_button->left_click_handler = button_delete;
    }
    generic_button *back = &buttons[BUTTON_BACK - 1];
    back->x = 220;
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

static int num_pages(void)
{
    int pages = (data.num_realms + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE;
    return pages < 1 ? 1 : pages;
}

static void draw_background(void)
{
    image_draw_fullscreen_background(image_group(GROUP_INTERMEZZO_BACKGROUND));
}

static void draw_row(const imperium_realm_summary *realm, int row)
{
    int y = TABLE_Y + row * ROW_HEIGHT;
    font_t font = realm->last_played ? FONT_NORMAL_GREEN : FONT_NORMAL_WHITE;
    uint8_t name[IMPERIUM_NAME_MAX];
    encoding_from_utf8(realm->name, name, IMPERIUM_NAME_MAX);
    text_draw_ellipsized(name, COLUMN_NAME, y, NAME_WIDTH, font, 0);
    text_draw(translation_for(realm->shared ? TR_IMPERIUM_LOAD_SHARED : TR_IMPERIUM_LOAD_LOCAL),
        COLUMN_WHERE, y, font, 0);

    const generic_button *rename = &rename_buttons[row];
    button_border_draw(rename->x, rename->y, rename->width, rename->height,
        data.rename_focus == (unsigned int) row + 1);
    text_draw_centered(translation_for(TR_IMPERIUM_LOAD_RENAME), rename->x, rename->y + 4, rename->width,
        realm->reachable ? FONT_NORMAL_WHITE : FONT_NORMAL_PLAIN, realm->reachable ? 0 : COLOR_FONT_LIGHT_GRAY);

    // an unreachable shared realm can still leave the list
    const generic_button *delete_button = &delete_buttons[row];
    button_border_draw(delete_button->x, delete_button->y, delete_button->width, delete_button->height,
        data.delete_focus == (unsigned int) row + 1);
    text_draw_centered(translation_for(TR_IMPERIUM_LOAD_DELETE), delete_button->x, delete_button->y + 4,
        delete_button->width, FONT_NORMAL_WHITE, 0);

    const generic_button *b = &buttons[row];
    button_border_draw(b->x, b->y, b->width, b->height, data.focus_button_id == (unsigned int) row + 1);
    if (!realm->reachable) {
        text_draw(translation_for(TR_IMPERIUM_LOAD_UNREACHABLE), COLUMN_CITIES, y, FONT_NORMAL_PLAIN,
            COLOR_FONT_LIGHT_GRAY);
        text_draw_centered(translation_for(TR_IMPERIUM_LOAD_PLAY), b->x, b->y + 4, b->width,
            FONT_NORMAL_PLAIN, COLOR_FONT_LIGHT_GRAY);
        return;
    }
    text_draw_number(realm->num_cities, '@', " ", COLUMN_CITIES, y, font, 0);
    lang_text_draw_year(realm->year, COLUMN_DATE, y, font);
    text_draw_centered(translation_for(TR_IMPERIUM_LOAD_PLAY), b->x, b->y + 4, b->width, FONT_NORMAL_WHITE, 0);
}

static void draw_foreground(void)
{
    graphics_in_dialog();

    outer_panel_draw(32, 32, 36, 27);
    text_draw_centered(translation_for(TR_IMPERIUM_LOAD_TITLE), 48, 46, 544, FONT_LARGE_BLACK, 0);

    inner_panel_draw(48, 80, 34, 16);
    text_draw(translation_for(TR_IMPERIUM_LOAD_NAME), COLUMN_NAME, 88, FONT_NORMAL_WHITE, 0);
    text_draw(translation_for(TR_IMPERIUM_LOAD_WHERE), COLUMN_WHERE, 88, FONT_NORMAL_WHITE, 0);
    text_draw(translation_for(TR_IMPERIUM_LOAD_CITIES), COLUMN_CITIES, 88, FONT_NORMAL_WHITE, 0);
    text_draw(translation_for(TR_IMPERIUM_LOAD_DATE), COLUMN_DATE, 88, FONT_NORMAL_WHITE, 0);

    if (!data.num_realms) {
        text_draw_centered(translation_for(TR_IMPERIUM_LOAD_EMPTY), 48, TABLE_Y + ROW_HEIGHT, 544,
            FONT_NORMAL_WHITE, 0);
    }

    int pages = num_pages();
    if (data.page >= pages) {
        data.page = pages - 1;
    }
    if (pages > 1) {
        int width = text_draw_number(data.page + 1, '@', "/", 452, 343, FONT_NORMAL_BLACK, 0);
        text_draw_number(pages, '@', "", 452 + width, 343, FONT_NORMAL_BLACK, 0);
        for (int i = 0; i < 2; i++) {
            const generic_button *b = &buttons[BUTTON_PREVIOUS - 1 + i];
            button_border_draw(b->x, b->y, b->width, b->height,
                data.focus_button_id == (unsigned int) (BUTTON_PREVIOUS + i));
            text_draw_centered(string_from_ascii(i ? ">" : "<"), b->x, b->y + 4, b->width, FONT_NORMAL_BLACK, 0);
        }
    }

    int first = data.page * ROWS_PER_PAGE;
    for (int row = 0; row < ROWS_PER_PAGE && first + row < data.num_realms; row++) {
        draw_row(&data.realms[first + row], row);
    }

    const generic_button *back = &buttons[BUTTON_BACK - 1];
    button_border_draw(back->x, back->y, back->width, back->height, data.focus_button_id == BUTTON_BACK);
    text_draw_centered(translation_for(TR_BUTTON_CANCEL), back->x, back->y + 5, back->width,
        FONT_NORMAL_BLACK, 0);

    graphics_reset_dialog();
}

static void handle_input(const mouse *m, const hotkeys *h)
{
    // only the rows that show a realm can be clicked
    int first = data.page * ROWS_PER_PAGE;
    int rows = data.num_realms - first;
    if (rows > ROWS_PER_PAGE) {
        rows = ROWS_PER_PAGE;
    }
    data.focus_button_id = 0;
    const mouse *m_dialog = mouse_in_dialog(m);
    data.rename_focus = 0;
    if (rows > 0 && generic_buttons_handle_mouse(m_dialog, 0, 0, rename_buttons, rows, &data.rename_focus)) {
        return;
    }
    data.delete_focus = 0;
    if (rows > 0 && generic_buttons_handle_mouse(m_dialog, 0, 0, delete_buttons, rows, &data.delete_focus)) {
        return;
    }
    unsigned int row_focus = 0;
    if (rows > 0 && generic_buttons_handle_mouse(m_dialog, 0, 0, buttons, rows, &row_focus)) {
        data.focus_button_id = row_focus;
        return;
    }
    data.focus_button_id = row_focus;
    unsigned int other_focus = 0;
    int num_other = num_pages() > 1 ? 3 : 1;
    int handled = generic_buttons_handle_mouse(m_dialog, 0, 0, &buttons[BUTTON_BACK - 1], num_other, &other_focus);
    if (other_focus) {
        data.focus_button_id = BUTTON_BACK - 1 + other_focus;
    }
    if (handled) {
        return;
    }
    if (input_go_back_requested(m, h)) {
        window_imperium_menu_show();
    }
}

static void button_load(const generic_button *button)
{
    int index = data.page * ROWS_PER_PAGE + button->parameter1;
    if (index >= data.num_realms) {
        return;
    }
    const imperium_realm_summary *realm = &data.realms[index];
    if (!realm->reachable) {
        window_plain_message_dialog_show(TR_IMPERIUM_LOAD_TITLE, TR_IMPERIUM_LOAD_UNREACHABLE_TEXT, 1);
        return;
    }
    imperium_realm_select(realm->id);
    window_imperium_menu_play_last();
}

static void name_entered(const uint8_t *name)
{
    if (data.renaming < 0 || data.renaming >= data.num_realms || !string_length(name)) {
        return;
    }
    char name_utf8[IMPERIUM_NAME_MAX];
    encoding_to_utf8(name, name_utf8, IMPERIUM_NAME_MAX, 0);
    int ok = imperium_realm_rename(data.realms[data.renaming].id, name_utf8);
    data.renaming = -1;
    data.num_realms = imperium_realm_list(data.realms, IMPERIUM_MAX_LISTED_REALMS);
    if (!ok) {
        window_plain_message_dialog_show(TR_IMPERIUM_LOAD_TITLE, TR_IMPERIUM_RENAME_FAILED, 1);
    }
}

static void button_rename(const generic_button *button)
{
    int index = data.page * ROWS_PER_PAGE + button->parameter1;
    if (index >= data.num_realms) {
        return;
    }
    if (!data.realms[index].reachable) {
        window_plain_message_dialog_show(TR_IMPERIUM_LOAD_TITLE, TR_IMPERIUM_LOAD_UNREACHABLE_TEXT, 1);
        return;
    }
    data.renaming = index;
    static uint8_t current[IMPERIUM_NAME_MAX];
    encoding_from_utf8(data.realms[index].name, current, IMPERIUM_NAME_MAX);
    window_text_input_show(translation_for(TR_IMPERIUM_RENAME_TITLE), 0, current, REALM_NAME_LENGTH, name_entered);
}

static void delete_confirmed(int accepted, int checked)
{
    (void) checked;
    int index = data.deleting;
    data.deleting = -1;
    if (!accepted || index < 0 || index >= data.num_realms) {
        return;
    }
    int ok = imperium_realm_delete(data.realms[index].id);
    data.num_realms = imperium_realm_list(data.realms, IMPERIUM_MAX_LISTED_REALMS);
    if (!ok) {
        window_plain_message_dialog_show(TR_IMPERIUM_LOAD_TITLE, TR_IMPERIUM_DELETE_FAILED, 1);
    }
}

static void button_delete(const generic_button *button)
{
    int index = data.page * ROWS_PER_PAGE + button->parameter1;
    if (index >= data.num_realms) {
        return;
    }
    data.deleting = index;
    static uint8_t title[IMPERIUM_NAME_MAX];
    encoding_from_utf8(data.realms[index].name, title, IMPERIUM_NAME_MAX);
    window_popup_dialog_show_confirmation(title, translation_for(data.realms[index].shared ?
        TR_IMPERIUM_DELETE_SHARED_CONFIRM : TR_IMPERIUM_DELETE_LOCAL_CONFIRM), 0, delete_confirmed);
}

static void button_back(const generic_button *button)
{
    window_imperium_menu_show();
}

static void button_page(const generic_button *button)
{
    int pages = num_pages();
    data.page = (data.page + button->parameter1 + pages) % pages;
}

void window_imperium_realm_list_show(void)
{
    init_buttons();
    data.page = 0;
    data.focus_button_id = 0;
    data.rename_focus = 0;
    data.delete_focus = 0;
    data.renaming = -1;
    data.deleting = -1;
    data.num_realms = imperium_realm_list(data.realms, IMPERIUM_MAX_LISTED_REALMS);
    window_type window = {
        WINDOW_IMPERIUM_REALM_LIST,
        draw_background,
        draw_foreground,
        handle_input
    };
    window_show(&window);
}
