#include "platform/agent_api.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET agent_socket;
#define AGENT_NO_SOCKET INVALID_SOCKET
#define agent_close_socket closesocket
#define AGENT_SEND_FLAGS 0
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int agent_socket;
#define AGENT_NO_SOCKET (-1)
#define agent_close_socket close
#ifdef MSG_NOSIGNAL
#define AGENT_SEND_FLAGS MSG_NOSIGNAL
#else
#define AGENT_SEND_FLAGS 0
#endif
#endif

#include "SDL.h"

#include "building/building.h"
#include "building/construction.h"
#include "building/count.h"
#include "building/house_evolution.h"
#include "building/industry.h"
#include "building/menu.h"
#include "building/storage.h"
#include "building/type.h"
#include "city/constants.h"
#include "city/emperor.h"
#include "city/festival.h"
#include "city/finance.h"
#include "city/games.h"
#include "city/labor.h"
#include "city/map.h"
#include "city/message.h"
#include "city/population.h"
#include "city/ratings.h"
#include "city/resource.h"
#include "city/view.h"
#include "city/warning.h"
#include "core/config.h"
#include "core/encoding.h"
#include "core/lang.h"
#include "core/log.h"
#include "empire/city.h"
#include "empire/empire.h"
#include "empire/object.h"
#include "empire/trade_route.h"
#include "figure/figure.h"
#include "figure/type.h"
#include "game/file.h"
#include "game/imperium/random_map.h"
#include "game/imperium/realm.h"
#include "game/resource.h"
#include "game/settings.h"
#include "game/state.h"
#include "game/tick.h"
#include "game/time.h"
#include "graphics/screen.h"
#include "graphics/screenshot.h"
#include "graphics/window.h"
#include "input/mouse.h"
#include "map/building.h"
#include "map/desirability.h"
#include "map/grid.h"
#include "map/terrain.h"
#include "platform/keyboard_input.h"
#include "platform/screen.h"
#include "scenario/property.h"
#include "translation/translation.h"
#include "scenario/request.h"
#include "translation/translation.h"
#include "window/city.h"
#include "window/message_dialog.h"
#include "widget/minimap.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DEFAULT_PORT 47800
#define LINE_MAX_LENGTH 4096
#define MAX_TICKS_PER_REQUEST 100000
#define MAX_AGENT_MESSAGES 1000
#define TICKS_PER_DAY 50

typedef enum {
    PENDING_NONE = 0,
    PENDING_CLICK,
    PENDING_KEY,
    PENDING_WAIT
} pending_type;

typedef struct {
    char *text;
    size_t length;
    size_t capacity;
} json_buffer;

static struct {
    int initialized;
    agent_socket listener;
    agent_socket client;
    char input[LINE_MAX_LENGTH];
    size_t input_length;
    struct {
        pending_type type;
        int step;
        int frames_left;
        int x;
        int y;
        int button;
        SDL_Keycode key;
        SDL_Keymod modifiers;
    } pending;
    json_buffer out;
} data = { 0, AGENT_NO_SOCKET, AGENT_NO_SOCKET };

// ---------------------------------------------------------------------------------------------------------------
// JSON output

static void json_reserve(size_t extra)
{
    if (data.out.length + extra + 1 <= data.out.capacity) {
        return;
    }
    size_t capacity = data.out.capacity ? data.out.capacity : 4096;
    while (capacity < data.out.length + extra + 1) {
        capacity *= 2;
    }
    char *text = realloc(data.out.text, capacity);
    if (!text) {
        return;
    }
    data.out.text = text;
    data.out.capacity = capacity;
}

static void json_raw(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    va_list copy;
    va_copy(copy, args);
    int needed = vsnprintf(0, 0, format, copy);
    va_end(copy);
    if (needed > 0) {
        json_reserve((size_t) needed);
        if (data.out.length + needed + 1 <= data.out.capacity) {
            vsnprintf(data.out.text + data.out.length, (size_t) needed + 1, format, args);
            data.out.length += needed;
        }
    }
    va_end(args);
}

static void json_string(const char *value)
{
    json_raw("\"");
    for (const unsigned char *c = (const unsigned char *) (value ? value : ""); *c; c++) {
        switch (*c) {
            case '"': json_raw("\\\""); break;
            case '\\': json_raw("\\\\"); break;
            case '\n': json_raw("\\n"); break;
            case '\r': json_raw("\\r"); break;
            case '\t': json_raw("\\t"); break;
            default:
                if (*c < 0x20) {
                    json_raw("\\u%04x", *c);
                } else {
                    json_raw("%c", *c);
                }
                break;
        }
    }
    json_raw("\"");
}

static void json_game_string(const uint8_t *value)
{
    char utf8[512];
    utf8[0] = 0;
    if (value) {
        encoding_to_utf8(value, utf8, sizeof(utf8), 0);
    }
    json_string(utf8);
}

static void json_begin_ok(void)
{
    data.out.length = 0;
    json_raw("{\"ok\":true");
}

static void reply_error(const char *format, ...)
{
    char message[512];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    data.out.length = 0;
    json_raw("{\"ok\":false,\"error\":");
    json_string(message);
    json_raw("}");
}

static void json_end(void)
{
    json_raw("}");
}

// ---------------------------------------------------------------------------------------------------------------
// Sockets

static int set_non_blocking(agent_socket socket)
{
#ifdef _WIN32
    u_long mode = 1;
    return ioctlsocket(socket, FIONBIO, &mode) == 0;
#else
    int flags = fcntl(socket, F_GETFL, 0);
    return flags >= 0 && fcntl(socket, F_SETFL, flags | O_NONBLOCK) == 0;
#endif
}

static int last_error_is_would_block(void)
{
#ifdef _WIN32
    return WSAGetLastError() == WSAEWOULDBLOCK;
#else
    return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
#endif
}

static void close_client(void)
{
    if (data.client != AGENT_NO_SOCKET) {
        agent_close_socket(data.client);
        data.client = AGENT_NO_SOCKET;
    }
    data.input_length = 0;
    data.pending.type = PENDING_NONE;
}

static void send_reply(void)
{
    if (data.client == AGENT_NO_SOCKET || !data.out.text) {
        return;
    }
    json_raw("\n");
    size_t sent = 0;
    while (sent < data.out.length) {
        int result = (int) send(data.client, data.out.text + sent, (int) (data.out.length - sent), AGENT_SEND_FLAGS);
        if (result > 0) {
            sent += (size_t) result;
        } else if (result < 0 && last_error_is_would_block()) {
            SDL_Delay(1);
        } else {
            close_client();
            return;
        }
    }
}

void agent_api_init(void)
{
    if (data.initialized) {
        return;
    }
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        log_error("Agent API: WSAStartup failed", 0, 0);
        return;
    }
#endif
    int port = DEFAULT_PORT;
    const char *port_env = getenv("AUGUSTUS_AGENT_PORT");
    if (port_env && atoi(port_env) > 0) {
        port = atoi(port_env);
    }
    agent_socket listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener == AGENT_NO_SOCKET) {
        log_error("Agent API: unable to create socket", 0, 0);
        return;
    }
    int reuse = 1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, (const char *) &reuse, sizeof(reuse));
    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons((unsigned short) port);
    if (bind(listener, (struct sockaddr *) &address, sizeof(address)) != 0 || listen(listener, 1) != 0 ||
        !set_non_blocking(listener)) {
        log_error("Agent API: unable to listen on port", 0, port);
        agent_close_socket(listener);
        return;
    }
    data.listener = listener;
    data.initialized = 1;
    log_info("Agent API listening on 127.0.0.1 port", 0, port);
}

void agent_api_shutdown(void)
{
    if (!data.initialized) {
        return;
    }
    close_client();
    agent_close_socket(data.listener);
    data.listener = AGENT_NO_SOCKET;
    data.initialized = 0;
    free(data.out.text);
    data.out.text = 0;
    data.out.length = data.out.capacity = 0;
#ifdef _WIN32
    WSACleanup();
#endif
}

// ---------------------------------------------------------------------------------------------------------------
// Input injection

static void push_mouse_motion(int x, int y)
{
    SDL_Event event;
    memset(&event, 0, sizeof(event));
    event.type = SDL_MOUSEMOTION;
    event.motion.x = x;
    event.motion.y = y;
    SDL_PushEvent(&event);
}

static void push_mouse_button(int x, int y, int button, int down)
{
    SDL_Event event;
    memset(&event, 0, sizeof(event));
    event.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
    event.button.button = (Uint8) button;
    event.button.state = down ? SDL_PRESSED : SDL_RELEASED;
    event.button.clicks = 1;
    event.button.x = x;
    event.button.y = y;
    SDL_PushEvent(&event);
}

static void push_key(SDL_Keycode key, SDL_Keymod modifiers, int down)
{
    SDL_Event event;
    memset(&event, 0, sizeof(event));
    event.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    event.key.state = down ? SDL_PRESSED : SDL_RELEASED;
    event.key.keysym.sym = key;
    event.key.keysym.scancode = SDL_GetScancodeFromKey(key);
    event.key.keysym.mod = (Uint16) modifiers;
    SDL_PushEvent(&event);
}

static void push_text(const char *text)
{
    SDL_Event event;
    memset(&event, 0, sizeof(event));
    event.type = SDL_TEXTINPUT;
    size_t length = strlen(text);
    if (length >= sizeof(event.text.text)) {
        length = sizeof(event.text.text) - 1;
    }
    memcpy(event.text.text, text, length);
    event.text.text[length] = 0;
    // not through the event queue: SDL_PushEvent crashes on text events with sdl2-compat
    platform_handle_text(&event.text);
}

// ---------------------------------------------------------------------------------------------------------------
// State reports

static const char *window_name(window_id id)
{
    switch (id) {
        case WINDOW_LOGO: return "logo";
        case WINDOW_MAIN_MENU: return "main_menu";
        case WINDOW_CONFIG: return "config";
        case WINDOW_FILE_DIALOG: return "file_dialog";
        case WINDOW_POPUP_DIALOG: return "popup_dialog";
        case WINDOW_PLAIN_MESSAGE_DIALOG: return "plain_message_dialog";
        case WINDOW_MISSION_BRIEFING: return "mission_briefing";
        case WINDOW_VICTORY_DIALOG: return "victory_dialog";
        case WINDOW_MISSION_END: return "mission_end";
        case WINDOW_CITY: return "city";
        case WINDOW_CITY_MILITARY: return "city_military";
        case WINDOW_TOP_MENU: return "top_menu";
        case WINDOW_OVERLAY_MENU: return "overlay_menu";
        case WINDOW_MILITARY_MENU: return "military_menu";
        case WINDOW_BUILD_MENU: return "build_menu";
        case WINDOW_SLIDING_SIDEBAR: return "sliding_sidebar";
        case WINDOW_MESSAGE_DIALOG: return "message_dialog";
        case WINDOW_MESSAGE_LIST: return "message_list";
        case WINDOW_BUILDING_INFO: return "building_info";
        case WINDOW_CITY_MAIN_MENU: return "city_main_menu";
        case WINDOW_ADVISORS: return "advisors";
        case WINDOW_EMPIRE: return "empire";
        case WINDOW_TEXT_INPUT: return "text_input";
        case WINDOW_IMPERIUM_PROVINCES: return "imperium_provinces";
        case WINDOW_IMPERIUM_RANDOM_MAP: return "imperium_random_map";
        case WINDOW_IMPERIUM_MENU: return "imperium_menu";
        case WINDOW_IMPERIUM_REALM: return "imperium_realm";
        case WINDOW_IMPERIUM_REGIONS: return "imperium_regions";
        case WINDOW_IMPERIUM_WAR: return "imperium_war";
        case WINDOW_IMPERIUM_SHARED: return "imperium_shared";
        case WINDOW_IMPERIUM_SEND: return "imperium_send";
        case WINDOW_IMPERIUM_NOTICE: return "imperium_notice";
        default: return "other";
    }
}

static int city_is_loaded(void)
{
    return map_grid_width() > 0;
}

static void json_finance_overview(const char *name, const finance_overview *overview)
{
    json_raw(",\"%s\":{\"income\":%d,\"taxes\":%d,\"exports\":%d,\"expenses\":%d,\"wages\":%d"
        ",\"construction\":%d,\"imports\":%d,\"net\":%d}", name, overview->income.total, overview->income.taxes,
        overview->income.exports, overview->expenses.total, overview->expenses.wages,
        overview->expenses.construction, overview->expenses.imports, overview->net_in_out);
}

static void json_finance(void)
{
    // the game refreshes these totals only when the player opens the advisors (window/advisors.c): do the same
    city_finance_estimate_taxes();
    city_finance_estimate_wages();
    city_finance_calculate_totals();
    json_raw(",\"finance\":{\"tax_rate\":%d,\"taxed_people_percent\":%d,\"estimated_tax_income\":%d"
        ",\"estimated_wages\":%d", city_finance_tax_percentage(), city_finance_percentage_taxed_people(),
        city_finance_estimated_tax_income(), city_finance_estimated_wages());
    json_finance_overview("this_year", city_finance_overview_this_year());
    json_finance_overview("last_year", city_finance_overview_last_year());
    json_raw("}");
}

static void reply_state(void)
{
    window_id id = window_get_id();
    json_begin_ok();
    json_raw(",\"window\":{\"id\":%d,\"name\":", (int) id);
    json_string(window_name(id));
    json_raw("},\"screen\":{\"width\":%d,\"height\":%d}", screen_width(), screen_height());
    json_raw(",\"paused\":%s,\"speed\":%d", game_state_is_paused() ? "true" : "false", setting_game_speed());
    json_raw(",\"date\":{\"year\":%d,\"month\":%d,\"day\":%d,\"tick\":%d}",
        game_time_year(), game_time_month(), game_time_day(), game_time_tick());
    if (city_is_loaded()) {
        const map_tile *entry = city_map_entry_point();
        const map_tile *exit = city_map_exit_point();
        const map_tile *entry_flag = city_map_entry_flag();
        const map_tile *exit_flag = city_map_exit_flag();
        json_raw(",\"map\":{\"width\":%d,\"height\":%d,\"entry\":{\"x\":%d,\"y\":%d},\"exit\":{\"x\":%d,\"y\":%d}"
            ",\"entry_flag\":{\"x\":%d,\"y\":%d},\"exit_flag\":{\"x\":%d,\"y\":%d}}",
            map_grid_width(), map_grid_height(), entry->x, entry->y, exit->x, exit->y,
            entry_flag->x, entry_flag->y, exit_flag->x, exit_flag->y);
        json_raw(",\"treasury\":%d,\"population\":%d", city_finance_treasury(), city_population());
        json_raw(",\"labor\":{\"workers_employed\":%d,\"workers_needed\":%d,\"unemployed\":%d,"
            "\"unemployment_percent\":%d,\"wages\":%d}",
            city_labor_workers_employed(), city_labor_workers_needed(), city_labor_workers_unemployed(),
            city_labor_unemployment_percentage(), city_labor_wages());
        json_raw(",\"ratings\":{\"culture\":%d,\"prosperity\":%d,\"peace\":%d,\"favor\":%d}",
            city_rating_culture(), city_rating_prosperity(), city_rating_peace(), city_rating_favor());
        int in_use = 0;
        for (unsigned int id = 1; id < (unsigned int) building_count(); id++) {
            if (building_get(id)->state == BUILDING_STATE_IN_USE) {
                in_use++;
            }
        }
        json_raw(",\"buildings\":%d", in_use);
    }
    if (city_is_loaded()) {
        json_finance();
    }
    json_raw(",\"rome_supplies_wheat\":%d,\"wheat_stockpiled\":%d", scenario_property_rome_supplies_wheat(),
        city_resource_is_stockpiled(RESOURCE_WHEAT));
    json_raw(",\"imperium\":{\"active\":%s,\"city_id\":%d}",
        imperium_realm_is_active() ? "true" : "false", imperium_realm_is_active() ? imperium_realm_current_city_id() : 0);
    json_raw(",\"warnings\":[");
    int first = 1;
    for (int i = 0; i < 5; i++) {
        const uint8_t *text = city_warning_get(i);
        if (text && *text) {
            json_raw(first ? "" : ",");
            json_game_string(text);
            first = 0;
        }
    }
    json_raw("]");
    json_end();
}

/** The game only works out why a house does not evolve when the player opens its info window: do the same. */
static void json_house_evolve_status(building *house)
{
    building_type worst = building_house_determine_worst_desirability_building_type(house);
    building_house_determine_evolve_text(house, worst);
    int text_id = house->data.house.evolve_text_id;
    json_raw(",\"evolve_text_id\":%d,\"evolve\":", text_id);
    json_game_string(text_id > 106 ? lang_get_string(CUSTOM_TRANSLATION, text_id) : lang_get_string(127, 40 + text_id));
    if (text_id == 62 && worst) {
        json_raw(",\"worst_desirability\":");
        json_game_string(lang_get_building_type_string(worst));
    }
}

static void json_building(const building *b)
{
    int x = map_grid_offset_to_x(b->grid_offset);
    int y = map_grid_offset_to_y(b->grid_offset);
    json_raw("{\"id\":%u,\"type\":%d,\"name\":", b->id, (int) b->type);
    json_game_string(lang_get_building_type_string(b->type));
    json_raw(",\"x\":%d,\"y\":%d,\"size\":%d,\"state\":%d,\"workers\":%d", x, y, b->size, b->state, b->num_workers);
    json_raw(",\"required_workers\":%d,\"fire_risk\":%d,\"damage_risk\":%d", building_get_required_workers(b),
        b->fire_risk, b->damage_risk);
    if (b->fire_proof) {
        json_raw(",\"fire_proof\":1");
    }
    if (b->type == BUILDING_RESERVOIR || b->type == BUILDING_FOUNTAIN) {
        json_raw(",\"water\":%d", b->has_water_access);
    }
    json_raw(",\"houses_covered\":%d,\"percentage_houses_covered\":%d,\"road_network\":%d,\"distance_from_entry\":%d",
        b->houses_covered, b->percentage_houses_covered, b->road_network_id, b->distance_from_entry);
    if (building_is_house(b->type)) {
        json_raw(",\"house_level\":%d,\"population\":%d,\"room\":%d",
            b->subtype.house_level, b->house_population, b->house_population_room);
        json_raw(",\"water\":%d,\"well\":%d,\"foods\":%d,\"days_without_food\":%d"
            ",\"desirability\":%d,\"happiness\":%d,\"entertainment\":%d,\"gods\":%d",
            b->has_water_access, b->has_well_access, b->data.house.num_foods, b->house_days_without_food,
            b->desirability, b->sentiment.house_happiness, b->data.house.entertainment, b->data.house.num_gods);
        json_raw(",\"tax_coverage\":%d", b->house_tax_coverage);
        json_house_evolve_status(building_get(b->id));
    }
    if (building_is_farm(b->type) || building_is_raw_resource_producer(b->type) || building_is_workshop(b->type)) {
        json_raw(",\"progress\":%d,\"output\":%d", b->data.industry.progress, b->output_resource_id);
    }
    if (b->figure_id) {
        const figure *f = figure_get(b->figure_id);
        json_raw(",\"figure\":{\"id\":%u,\"type\":%d,\"state\":%d,\"action\":%d,\"x\":%d,\"y\":%d"
            ",\"destination\":%u,\"resource\":%d,\"wait\":%d}",
            f->id, f->type, f->state, f->action_state, f->x, f->y, f->destination_building_id, f->resource_id,
            f->wait_ticks);
    }
    if (b->storage_id && (b->type == BUILDING_GRANARY || b->type == BUILDING_WAREHOUSE)) {
        const building_storage *storage = building_storage_get(b->storage_id);
        json_raw(",\"storage\":{\"empty_all\":%d,\"not_accepting\":[", building_storage_get_empty_all(b->id));
        int first_resource = 1;
        for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
            if (storage->resource_state[r].state == BUILDING_STORAGE_STATE_NOT_ACCEPTING) {
                json_raw("%s\"%s\"", first_resource ? "" : ",", resource_get_data(r)->xml_attr_name);
                first_resource = 0;
            }
        }
        json_raw("]}");
    }
    json_raw(",\"resources\":{");
    int first = 1;
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (b->resources[r] > 0) {
            json_raw("%s\"%s\":%d", first ? "" : ",", resource_get_data(r)->xml_attr_name, b->resources[r]);
            first = 0;
        }
    }
    json_raw("}}");
}

static void reply_buildings(int type_filter)
{
    json_begin_ok();
    json_raw(",\"buildings\":[");
    int first = 1;
    for (unsigned int id = 1; id < (unsigned int) building_count(); id++) {
        building *b = building_get(id);
        if (b->state == BUILDING_STATE_UNUSED) {
            continue;
        }
        if (type_filter > 0 && (int) b->type != type_filter) {
            continue;
        }
        json_raw(first ? "" : ",");
        json_building(b);
        first = 0;
    }
    json_raw("]");
    json_end();
}

static void reply_building(unsigned int id)
{
    if (!id || id >= (unsigned int) building_count() || building_get(id)->state == BUILDING_STATE_UNUSED) {
        reply_error("no building with id %u", id);
        return;
    }
    json_begin_ok();
    json_raw(",\"building\":");
    json_building(building_get(id));
    json_end();
}

static const struct {
    int flag;
    const char *name;
} TERRAIN_NAMES[] = {
    { TERRAIN_TREE, "tree" }, { TERRAIN_ROCK, "rock" }, { TERRAIN_WATER, "water" },
    { TERRAIN_BUILDING, "building" }, { TERRAIN_SHRUB, "shrub" }, { TERRAIN_GARDEN, "garden" },
    { TERRAIN_ROAD, "road" }, { TERRAIN_AQUEDUCT, "aqueduct" }, { TERRAIN_ELEVATION, "elevation" },
    { TERRAIN_ACCESS_RAMP, "access_ramp" }, { TERRAIN_MEADOW, "meadow" }, { TERRAIN_RUBBLE, "rubble" },
    { TERRAIN_WALL, "wall" }, { TERRAIN_GATEHOUSE, "gatehouse" }, { TERRAIN_HIGHWAY, "highway" },
    { TERRAIN_SHALLOW_WATER, "shallow_water" }, { TERRAIN_MARSHLAND, "marshland" }, { TERRAIN_BEACH, "beach" },
    { TERRAIN_RESERVOIR_RANGE, "reservoir_range" }, { TERRAIN_FOUNTAIN_RANGE, "fountain_range" }
};

static void json_tile(int x, int y)
{
    int grid_offset = map_grid_offset(x, y);
    int terrain = map_terrain_get(grid_offset);
    json_raw("{\"x\":%d,\"y\":%d,\"terrain\":[", x, y);
    int first = 1;
    for (size_t i = 0; i < sizeof(TERRAIN_NAMES) / sizeof(TERRAIN_NAMES[0]); i++) {
        if (terrain & TERRAIN_NAMES[i].flag) {
            json_raw(first ? "\"%s\"" : ",\"%s\"", TERRAIN_NAMES[i].name);
            first = 0;
        }
    }
    json_raw("],\"desirability\":%d", map_desirability_get(grid_offset));
    unsigned int building_id = map_building_at(grid_offset);
    if (building_id) {
        building *b = building_get(building_id);
        json_raw(",\"building\":{\"id\":%u,\"type\":%d,\"name\":", building_id, (int) b->type);
        json_game_string(lang_get_building_type_string(b->type));
        json_raw("}");
    }
    json_raw("}");
}

static void reply_tiles(int x, int y, int width, int height)
{
    if (!city_is_loaded()) {
        reply_error("no city loaded");
        return;
    }
    if (width < 1) {
        width = 1;
    }
    if (height < 1) {
        height = 1;
    }
    json_begin_ok();
    json_raw(",\"tiles\":[");
    int first = 1;
    for (int ty = y; ty < y + height; ty++) {
        for (int tx = x; tx < x + width; tx++) {
            if (!map_grid_is_inside(tx, ty, 1)) {
                continue;
            }
            json_raw(first ? "" : ",");
            json_tile(tx, ty);
            first = 0;
        }
    }
    json_raw("]");
    json_end();
}

/**
 * One character per tile: '.' clear, 'T' tree, 'R' rock, '~' water, 'm' meadow, '=' road,
 * 'B' building, 'a' aqueduct, 'W' wall, 's' shrub, 'g' garden, 'r' rubble, '^' elevation.
 */
static char tile_symbol(int grid_offset)
{
    int terrain = map_terrain_get(grid_offset);
    if (terrain & TERRAIN_ROAD) return '=';
    if (terrain & TERRAIN_BUILDING) return 'B';
    if (terrain & TERRAIN_AQUEDUCT) return 'a';
    if (terrain & (TERRAIN_WALL | TERRAIN_GATEHOUSE)) return 'W';
    if (terrain & TERRAIN_WATER) return '~';
    if (terrain & TERRAIN_TREE) return 'T';
    if (terrain & TERRAIN_ROCK) return 'R';
    if (terrain & TERRAIN_RUBBLE) return 'r';
    if (terrain & TERRAIN_GARDEN) return 'g';
    if (terrain & TERRAIN_SHRUB) return 's';
    if (terrain & TERRAIN_ELEVATION) return '^';
    if (terrain & TERRAIN_MEADOW) return 'm';
    return '.';
}

static void reply_map(int x, int y, int width, int height)
{
    if (!city_is_loaded()) {
        reply_error("no city loaded");
        return;
    }
    if (width <= 0) {
        width = map_grid_width();
    }
    if (height <= 0) {
        height = map_grid_height();
    }
    json_begin_ok();
    json_raw(",\"x\":%d,\"y\":%d,\"legend\":", x, y);
    json_string(". clear, T tree, R rock, ~ water, m meadow, = road, B building, a aqueduct, W wall, "
        "s shrub, g garden, r rubble, ^ elevation");
    json_raw(",\"rows\":[");
    char row[512];
    for (int ty = y; ty < y + height; ty++) {
        int length = 0;
        for (int tx = x; tx < x + width && length < (int) sizeof(row) - 1; tx++) {
            row[length++] = map_grid_is_inside(tx, ty, 1) ? tile_symbol(map_grid_offset(tx, ty)) : ' ';
        }
        row[length] = 0;
        json_raw(ty == y ? "" : ",");
        json_string(row);
    }
    json_raw("]");
    json_end();
}

static int latest_message_sequence(void)
{
    int latest = 0;
    for (int i = 0; i < MAX_AGENT_MESSAGES; i++) {
        const city_message *msg = city_message_get(i);
        if (msg->message_type && msg->sequence > latest) {
            latest = msg->sequence;
        }
    }
    return latest;
}

static void json_messages_since(int sequence)
{
    json_raw("[");
    int first = 1;
    for (int i = 0; i < MAX_AGENT_MESSAGES; i++) {
        const city_message *msg = city_message_get(i);
        if (!msg->message_type || msg->sequence <= sequence) {
            continue;
        }
        json_raw("%s{\"sequence\":%d,\"type\":%d,\"year\":%d,\"month\":%d,\"param1\":%d,\"param2\":%d"
            ",\"read\":%d,\"title\":", first ? "" : ",", msg->sequence, msg->message_type, msg->year,
            msg->month, msg->param1, msg->param2, msg->is_read);
        if (msg->message_type == MESSAGE_CUSTOM_MESSAGE) {
            json_string("(scenario message)");
        } else {
            json_game_string(lang_get_message(city_message_get_text_id(msg->message_type))->title.text);
        }
        json_raw("}");
        first = 0;
    }
    json_raw("]");
}


/** Names of the figure types that lang group 64 does not know, starting at FIGURE_WORK_CAMP_WORKER */
static const translation_key NEW_FIGURE_TYPE_NAMES[] = {
    TR_FIGURE_TYPE_WORK_CAMP_WORKER, TR_FIGURE_TYPE_WORK_CAMP_SLAVE, TR_FIGURE_TYPE_WORK_CAMP_ARCHITECT,
    TR_FIGURE_TYPE_MESS_HALL_SUPPLIER, TR_FIGURE_TYPE_MESS_HALL_COLLECTOR, TR_FIGURE_TYPE_PRIEST_SUPPLIER,
    TR_FIGURE_TYPE_BARKEEP, TR_FIGURE_TYPE_BARKEEP_SUPPLIER, TR_FIGURE_TYPE_TOURIST, TR_FIGURE_TYPE_WATCHMAN,
    0, 0, TR_FIGURE_TYPE_CARAVANSERAI_SUPPLIER, TR_FIGURE_TYPE_ROBBER, TR_FIGURE_TYPE_LOOTER,
    TR_FIGURE_TYPE_CARAVANSERAI_COLLECTOR, TR_FIGURE_TYPE_LIGHTHOUSE_SUPPLIER, TR_FIGURE_TYPE_MESS_HALL_COLLECTOR,
    0, TR_BUILDING_FORT_AUXILIA_INFANTRY, TR_FIGURE_TYPE_BEGGAR, TR_BUILDING_FORT_ARCHERS, TR_FIGURE_ENEMY_CATAPULT,
    0, TR_FIGURE_TYPE_PLEBIAN, TR_FIGURE_TYPE_DOG, 0,
    TR_FIGURE_ENEMY_SHIELD_WALL, TR_FIGURE_ENEMY_CATAPHRACT, TR_FIGURE_ENEMY_SLINGER,
    TR_FIGURE_TYPE_CATTLE, TR_FIGURE_TYPE_DEER, TR_FIGURE_TYPE_WILD_BOAR, TR_FIGURE_TYPE_HERDER
};

static void reply_figures(int type_filter)
{
    json_begin_ok();
    json_raw(",\"figures\":[");
    int first = 1;
    for (unsigned int id = 1; id < figure_count(); id++) {
        const figure *f = figure_get(id);
        if (f->state != FIGURE_STATE_ALIVE || (type_filter > 0 && f->type != type_filter)) {
            continue;
        }
        json_raw("%s{\"id\":%u,\"type\":%d,\"name\":", first ? "" : ",", f->id, f->type);
        int new_index = f->type - FIGURE_WORK_CAMP_WORKER;
        if (f->type < FIGURE_WORK_CAMP_WORKER) {
            json_game_string(lang_get_string(64, f->type));
        } else if (new_index < (int) (sizeof(NEW_FIGURE_TYPE_NAMES) / sizeof(NEW_FIGURE_TYPE_NAMES[0])) &&
            NEW_FIGURE_TYPE_NAMES[new_index]) {
            json_game_string(translation_for(NEW_FIGURE_TYPE_NAMES[new_index]));
        } else {
            // lang group 64 only names the original figure types, newer ones would get a random citizen name
            json_raw("\"figure type %d\"", f->type);
        }
        if ((f->type == FIGURE_TRADE_CARAVAN || f->type == FIGURE_TRADE_CARAVAN_DONKEY ||
            f->type == FIGURE_TRADE_SHIP) && f->empire_city_id) {
            json_raw(",\"city\":");
            json_game_string(empire_city_get_name(empire_city_get(f->empire_city_id)));
        }
        json_raw(",\"x\":%d,\"y\":%d,\"action\":%d,\"building\":%u,\"destination\":%u"
            ",\"resource\":%d,\"loads\":%d,\"wait\":%d}", f->x, f->y, f->action_state, f->building_id,
            f->destination_building_id, f->resource_id, f->loads_sold_or_carrying, f->wait_ticks);
        first = 0;
    }
    json_raw("]");
    json_end();
}

static void reply_messages(int since_sequence)
{
    json_begin_ok();
    json_raw(",\"messages\":");
    json_messages_since(since_sequence);
    json_end();
}

static void reply_building_types(void)
{
    json_begin_ok();
    json_raw(",\"types\":[");
    int first = 1;
    for (int type = 1; type < BUILDING_TYPE_MAX; type++) {
        const uint8_t *name = lang_get_building_type_string(type);
        if (!name || !*name || building_menu_get_submenu_for_type(type)) {
            // menu groups such as "Gardens" or "Small temples" are not buildings
            continue;
        }
        json_raw(first ? "{\"id\":%d,\"name\":" : ",{\"id\":%d,\"name\":", type);
        json_game_string(name);
        json_raw(",\"enabled\":%d}", building_menu_is_enabled(type));
        first = 0;
    }
    json_raw("]");
    json_end();
}

static resource_type resource_from_name(const char *name)
{
    if (!name) {
        return RESOURCE_NONE;
    }
    if (atoi(name) > 0) {
        int r = atoi(name);
        return r < RESOURCE_MAX ? (resource_type) r : RESOURCE_NONE;
    }
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        const char *attr = resource_get_data(r)->xml_attr_name;
        size_t length = strcspn(attr, "|");
        if (strncmp(attr, name, length) == 0 && name[length] == 0) {
            return r;
        }
    }
    return RESOURCE_NONE;
}

static void reply_trade_status(void)
{
    json_begin_ok();
    json_raw(",\"resources\":[");
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        int stored = city_resource_count_warehouses_amount(r);
        if (resource_is_food(r)) {
            stored += city_resource_count_food_on_granaries(r) / RESOURCE_ONE_LOAD;
        }
        json_raw("%s{\"id\":%d,\"name\":\"%s\",\"status\":%d,\"export_over\":%d,\"import_over\":%d"
            ",\"stored_loads\":%d,\"can_import\":%d,\"can_export\":%d}", r == RESOURCE_MIN ? "" : ",", r,
            resource_get_data(r)->xml_attr_name, city_resource_trade_status(r), city_resource_export_over(r),
            city_resource_import_over(r), stored, empire_can_import_resource(r), empire_can_export_resource(r));
    }
    json_raw("]");
    json_end();
}

/** Same as the trade advisor: status none, import or export, and how much to keep (export) or reach (import). */
static const char *GIFT_NAMES[GIFT_MAX] = { "modest", "generous", "lavish" };

static const char *request_state_name(int state)
{
    switch (state) {
        case REQUEST_STATE_NORMAL: return "open";
        case REQUEST_STATE_OVERDUE: return "overdue";
        case REQUEST_STATE_DISPATCHED: return "dispatched";
        case REQUEST_STATE_DISPATCHED_LATE: return "dispatched_late";
        case REQUEST_STATE_IGNORED: return "ignored";
        case REQUEST_STATE_RECEIVED: return "received";
        default: return "unknown";
    }
}

static int request_can_comply(const scenario_request *request)
{
    if (request->resource == RESOURCE_DENARII) {
        // same rule as the imperial advisor: the treasury must stay above the amount
        return (request->state == REQUEST_STATE_NORMAL || request->state == REQUEST_STATE_OVERDUE) &&
            city_finance_treasury() > (int) request->amount.requested;
    }
    return scenario_request_can_comply(request->id);
}

static void reply_emperor(void)
{
    if (!city_is_loaded()) {
        reply_error("no city loaded");
        return;
    }
    // the advisor windows compute these when they open; do the same so the values are current
    city_ratings_update_explanations();
    city_emperor_calculate_gift_costs();
    json_begin_ok();
    int explanation = city_rating_explanation_for(SELECTED_RATING_FAVOR);
    json_raw(",\"favor\":%d,\"favor_explanation\":{\"id\":%d,\"text\":", city_rating_favor(), explanation);
    json_game_string(lang_get_string(53, 27 + explanation));
    json_raw("},\"rank\":%d,\"salary\":{\"rank\":%d,\"amount\":%d,\"for_player_rank\":%d,\"too_high\":%s}",
        city_emperor_rank(), city_emperor_salary_rank(), city_emperor_salary_amount(),
        city_emperor_salary_for_rank(city_emperor_rank()),
        city_emperor_salary_rank() > city_emperor_rank() ? "true" : "false");
    json_raw(",\"salaries\":[");
    for (int rank = 0; rank <= 10; rank++) {
        json_raw("%s%d", rank ? "," : "", city_emperor_salary_for_rank(rank));
    }
    json_raw("],\"personal_savings\":%d,\"months_since_gift\":%d,\"gifts\":{",
        city_emperor_personal_savings(), city_emperor_months_since_gift());
    for (int size = GIFT_MODEST; size < GIFT_MAX; size++) {
        json_raw("%s\"%s\":{\"cost\":%d,\"affordable\":%s}", size ? "," : "", GIFT_NAMES[size],
            city_emperor_get_gift(size)->cost, city_emperor_can_send_gift(size) ? "true" : "false");
    }
    json_raw("},\"requests\":[");
    int first = 1;
    for (int i = 0; i < scenario_request_count_visible(); i++) {
        const scenario_request *request = scenario_request_get_visible(i);
        if (!request) {
            continue;
        }
        json_raw("%s{\"id\":%u,\"resource\":", first ? "" : ",", request->id);
        json_string(request->resource == RESOURCE_DENARII ? "denarii" : resource_get_data(request->resource)->xml_attr_name);
        json_raw(",\"amount\":%u,\"available\":%d,\"state\":\"%s\",\"months_to_comply\":%d,\"favor\":%d"
            ",\"can_comply\":%s}", request->amount.requested,
            request->resource == RESOURCE_DENARII ? city_finance_treasury() :
                city_resource_get_amount_for_request(request->resource, request->amount.requested),
            request_state_name(request->state), request->months_to_comply, request->favor,
            request_can_comply(request) ? "true" : "false");
        first = 0;
    }
    json_raw("]");
    json_end();
}

static void set_salary(int rank)
{
    if (!city_is_loaded()) {
        reply_error("no city loaded");
    } else if (rank < 0 || rank > 10) {
        reply_error("salary rank must be 0-10");
    } else {
        city_emperor_set_salary_rank(rank);
        city_finance_update_salary();
        reply_emperor();
    }
}

static void send_gift(const char *name)
{
    int size = -1;
    for (int i = GIFT_MODEST; name && i < GIFT_MAX; i++) {
        if (strcmp(name, GIFT_NAMES[i]) == 0) {
            size = i;
        }
    }
    if (!city_is_loaded()) {
        reply_error("no city loaded");
        return;
    }
    if (size < 0) {
        reply_error("gift size must be modest, generous or lavish");
        return;
    }
    city_emperor_calculate_gift_costs();
    if (!city_emperor_can_send_gift(size)) {
        reply_error("personal savings %d are not enough for a %s gift (%d)",
            city_emperor_personal_savings(), name, city_emperor_get_gift(size)->cost);
        return;
    }
    city_emperor_set_gift_size(size);
    city_emperor_send_gift();
    reply_emperor();
}

static void dispatch_request(int id)
{
    // scenario_request_get does not check the bounds of the array
    const scenario_request *request = city_is_loaded() && id >= 0 &&
        (unsigned int) id < scenario_request_count_total() ? scenario_request_get(id) : 0;
    if (!request || !request->visible) {
        reply_error("no visible request %d", id);
    } else if (!request_can_comply(request)) {
        reply_error("cannot comply with request %d (%s)", id, request_state_name(request->state));
    } else {
        scenario_request_dispatch(id);
        reply_emperor();
    }
}

static const char *games_problem(const games_type *game)
{
    if (city_festival_games_active() || city_festival_games_planning_time()) {
        return "games are already planned or running";
    }
    if (!building_count_active(game->building_id_required)) {
        return "no venue";
    }
    if (city_emperor_personal_savings() < city_games_money_cost(game->id)) {
        return "personal savings too low";
    }
    for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        int cost = city_games_resource_cost(game->id, r);
        if (cost && city_resource_get_amount_including_granaries(r, cost, 0, 1) < cost) {
            return "not enough goods";
        }
    }
    const building *venue = building_first_of_type(game->building_id_required);
    if (game->water_access_required && venue && !venue->has_water_access) {
        return "venue has no water access";
    }
    return 0;
}

// the checks of the hold games window, see window/hold_games.c
static void reply_games(int game_id)
{
    if (!city_is_loaded()) {
        reply_error("no city loaded");
        return;
    }
    if (game_id) {
        games_type *game = city_games_get_game_type(game_id);
        const char *problem = game ? games_problem(game) : "unknown game";
        if (problem) {
            reply_error("cannot hold games %d: %s", game_id, problem);
            return;
        }
        city_festival_select_game(game_id);
        city_games_schedule(game_id);
    }
    json_begin_ok();
    json_raw(",\"selected\":%d,\"planning_months\":%d,\"active\":%d,\"remaining_days\":%d"
        ",\"imperial_favor_months\":%d,\"personal_savings\":%d,\"games\":[",
        city_festival_selected_game_id(), city_festival_games_planning_time(), city_festival_games_active(),
        city_festival_games_remaining_duration(), city_games_imperial_festival_active(),
        city_emperor_personal_savings());
    for (int i = 0; i < MAX_GAMES; i++) {
        games_type *game = city_games_get_game_type(i + 1);
        if (!game) {
            continue;
        }
        json_raw("%s{\"id\":%d,\"name\":", i ? "," : "", game->id);
        json_game_string(translation_for(game->header_key));
        json_raw(",\"cost\":%d,\"bonus_months\":%d,\"goods\":{", city_games_money_cost(game->id),
            game->bonus_duration);
        int first = 1;
        for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
            int cost = city_games_resource_cost(game->id, r);
            if (cost) {
                json_raw("%s\"%s\":{\"needed\":%d,\"available\":%d}", first ? "" : ",",
                    resource_get_data(r)->xml_attr_name, cost,
                    city_resource_get_amount_including_granaries(r, cost, 0, 1));
                first = 0;
            }
        }
        const char *problem = games_problem(game);
        json_raw("},\"possible\":%s,\"problem\":", problem ? "false" : "true");
        if (problem) {
            json_string(problem);
        } else {
            json_raw("null");
        }
        json_raw("}");
    }
    json_raw("]");
    json_end();
}

static void set_trade(const char *resource_name, const char *mode, const char *amount)
{
    resource_type r = resource_from_name(resource_name);
    if (!r) {
        reply_error("unknown resource %s", resource_name ? resource_name : "");
        return;
    }
    int wanted = TRADE_STATUS_NONE;
    if (mode && strcmp(mode, "import") == 0) {
        wanted = TRADE_STATUS_IMPORT;
    } else if (mode && strcmp(mode, "export") == 0) {
        wanted = TRADE_STATUS_EXPORT;
    } else if (mode && strcmp(mode, "none") != 0) {
        reply_error("mode must be import, export or none");
        return;
    }
    int current = city_resource_trade_status(r);
    for (int bit = TRADE_STATUS_IMPORT; bit <= TRADE_STATUS_EXPORT; bit <<= 1) {
        if ((current & bit) != (wanted & bit)) {
            city_resource_cycle_trade_status(r, bit);
        }
    }
    if (city_resource_trade_status(r) != wanted) {
        reply_error("the empire offers no %s route for %s", wanted == TRADE_STATUS_IMPORT ? "import" : "export",
            resource_name);
        return;
    }
    if (amount) {
        int value = atoi(amount);
        if (wanted == TRADE_STATUS_EXPORT) {
            city_resource_change_export_over(r, value - city_resource_export_over(r));
        } else if (wanted == TRADE_STATUS_IMPORT) {
            city_resource_change_import_over(r, value - city_resource_import_over(r));
        }
    }
    reply_trade_status();
}

/** Same as the "open trade route" button of the empire window, including its cost in money and goods. */
static void open_route(int city_id)
{
    if (!city_is_loaded()) {
        reply_error("no city loaded");
        return;
    }
    if (city_id < 0 || city_id >= empire_city_get_array_size() || !empire_city_get(city_id) ||
        !empire_city_get(city_id)->in_use) {
        reply_error("no empire city with id %d", city_id);
        return;
    }
    const empire_city *city = empire_city_get(city_id);
    if (city->type != EMPIRE_CITY_TRADE) {
        reply_error("city %d is not a trade city", city_id);
        return;
    }
    if (city->is_open) {
        reply_error("the route to city %d is already open", city_id);
        return;
    }
    const full_empire_object *full = empire_object_get_full(city->empire_object_id);
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        int stored = city_resource_count_warehouses_amount(r);
        if (resource_is_food(r)) {
            stored += city_resource_count_food_on_granaries(r) / RESOURCE_ONE_LOAD;
        }
        if (stored < full->route_resource_cost[r]) {
            reply_error("opening this route needs %d loads of %s in storage", full->route_resource_cost[r],
                resource_get_data(r)->xml_attr_name);
            return;
        }
    }
    int cost = city->cost_to_open;
    empire_city_open_trade(city_id, 1);
    building_menu_update();
    json_begin_ok();
    json_raw(",\"opened\":%d,\"cost\":%d,\"treasury\":%d", city_id, cost, city_finance_treasury());
    json_end();
}

static void reply_empire(void)
{
    int map_width, map_height;
    empire_get_map_size(&map_width, &map_height);
    json_begin_ok();
    json_raw(",\"map\":{\"width\":%d,\"height\":%d}", map_width, map_height);
    json_raw(",\"cities\":[");
    int first = 1;
    for (int i = 0; i < empire_city_get_array_size(); i++) {
        const empire_city *city = empire_city_get(i);
        if (!city || !city->in_use) {
            continue;
        }
        const empire_object *obj = empire_object_get(city->empire_object_id);
        json_raw(first ? "{" : ",{");
        first = 0;
        json_raw("\"id\":%d,\"name\":", i);
        json_game_string(empire_city_get_name(city));
        json_raw(",\"type\":%d,\"open\":%d,\"sea\":%d,\"route\":%d,\"cost\":%u,\"x\":%d,\"y\":%d",
            city->type, city->is_open, city->is_sea_trade, city->route_id, city->cost_to_open,
            obj ? obj->x : -1, obj ? obj->y : -1);
        json_raw(",\"sells\":{");
        int first_resource = 1;
        for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
            if (city->sells_resource[r]) {
                json_raw(first_resource ? "\"%d\":[%d,%d]" : ",\"%d\":[%d,%d]", r,
                    trade_route_limit(city->route_id, r, 0), trade_route_traded(city->route_id, r, 0));
                first_resource = 0;
            }
        }
        json_raw("},\"buys\":{");
        first_resource = 1;
        for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
            if (city->buys_resource[r]) {
                json_raw(first_resource ? "\"%d\":[%d,%d]" : ",\"%d\":[%d,%d]", r,
                    trade_route_limit(city->route_id, r, 1), trade_route_traded(city->route_id, r, 1));
                first_resource = 0;
            }
        }
        json_raw("}}");
    }
    json_raw("]");
    json_end();
}

// ---------------------------------------------------------------------------------------------------------------
// Actions

static void run_ticks(int ticks, int close_messages)
{
    if (!city_is_loaded()) {
        reply_error("no city loaded");
        return;
    }
    if (ticks < 1 || ticks > MAX_TICKS_PER_REQUEST) {
        reply_error("ticks must be between 1 and %d", MAX_TICKS_PER_REQUEST);
        return;
    }
    int first_sequence = latest_message_sequence();
    int dialogs_closed = 0;
    int ran = 0;
    while (ran < ticks) {
        game_tick_run();
        ran++;
        if (ran % TICKS_PER_DAY == 0) {
            imperium_realm_update();
        }
        if (window_is_invalid() && !window_is(WINDOW_CITY) && !window_is(WINDOW_CITY_MILITARY)) {
            if (close_messages && window_is(WINDOW_MESSAGE_DIALOG)) {
                window_message_dialog_close();
                dialogs_closed++;
                if (window_is(WINDOW_CITY) || window_is(WINDOW_CITY_MILITARY)) {
                    continue;
                }
            }
            break;
        }
    }
    imperium_realm_update();
    widget_minimap_invalidate();
    window_invalidate();
    json_begin_ok();
    json_raw(",\"ticks\":%d,\"date\":{\"year\":%d,\"month\":%d,\"day\":%d},\"treasury\":%d,\"population\":%d"
        ",\"dialogs_closed\":%d,\"window\":", ran, game_time_year(), game_time_month(), game_time_day(),
        city_finance_treasury(), city_population(), dialogs_closed);
    json_string(window_name(window_get_id()));
    json_raw(",\"messages\":");
    json_messages_since(first_sequence);
    json_end();
}

static void build(int type, int x1, int y1, int x2, int y2)
{
    if (!city_is_loaded()) {
        reply_error("no city loaded");
        return;
    }
    if (type <= BUILDING_NONE || type >= BUILDING_TYPE_MAX) {
        reply_error("unknown building type %d", type);
        return;
    }
    if (building_menu_get_submenu_for_type(type)) {
        // the player can only open these menu groups, building one creates broken buildings
        reply_error("building type %d is a build menu group, not a building", type);
        return;
    }
    if (!map_grid_is_inside(x1, y1, 1) || !map_grid_is_inside(x2, y2, 1)) {
        reply_error("coordinates outside the map");
        return;
    }
    city_warning_clear_all();
    int treasury_before = city_finance_treasury();
    building_construction_set_type((building_type) type, 0);
    building_construction_start(x1, y1, map_grid_offset(x1, y1));
    if (!building_construction_in_progress()) {
        building_construction_clear_type();
        reply_error("construction could not start at %d,%d", x1, y1);
        return;
    }
    building_construction_update(x2, y2, map_grid_offset(x2, y2));
    int cost_preview = building_construction_cost();
    building_construction_place();
    building_construction_clear_type();
    widget_minimap_invalidate();
    window_invalidate();

    int spent = treasury_before - city_finance_treasury();
    json_begin_ok();
    json_raw(",\"cost_preview\":%d,\"spent\":%d,\"placed\":%s", cost_preview, spent,
        spent > 0 ? "true" : "false");
    unsigned int building_id = map_building_at(map_grid_offset(x1, y1));
    if (building_id) {
        json_raw(",\"building\":");
        json_building(building_get(building_id));
    }
    json_raw(",\"warnings\":[");
    int first = 1;
    for (int i = 0; i < 5; i++) {
        const uint8_t *text = city_warning_get(i);
        if (text && *text) {
            json_raw(first ? "" : ",");
            json_game_string(text);
            first = 0;
        }
    }
    json_raw("]");
    json_end();
}

static void take_screenshot(const char *kind, const char *path)
{
    screenshot_type type = SCREENSHOT_DISPLAY;
    if (strcmp(kind, "city") == 0) {
        type = SCREENSHOT_FULL_CITY;
    } else if (strcmp(kind, "minimap") == 0) {
        type = SCREENSHOT_MINIMAP;
    } else if (strcmp(kind, "screen") != 0) {
        reply_error("screenshot kind must be screen, city or minimap");
        return;
    }
    if (!path || !*path) {
        reply_error("screenshot needs a file path");
        return;
    }
    if (!graphics_save_screenshot_to_file(type, path)) {
        reply_error("screenshot failed (city views need a loaded city)");
        return;
    }
    json_begin_ok();
    json_raw(",\"path\":");
    json_string(path);
    json_end();
}

static void new_map(const char *terrain, const char *size, unsigned int seed, int variant)
{
    static const char *TERRAINS[IMPERIUM_TERRAIN_MAX] = {
        "plain", "river", "coast", "island", "forest", "mountain", "desert", "steppe"
    };
    int type = -1;
    for (int i = 0; i < IMPERIUM_TERRAIN_MAX; i++) {
        if (strcmp(terrain, TERRAINS[i]) == 0) {
            type = i;
        }
    }
    if (type < 0) {
        reply_error("terrain must be plain, river, coast, island, forest, mountain, desert or steppe");
        return;
    }
    imperium_map_size map_size = strcmp(size, "capital") == 0 ? IMPERIUM_MAP_SIZE_CAPITAL : IMPERIUM_MAP_SIZE_OUTPOST;
    if (!imperium_random_map_start((imperium_terrain_type) type, map_size, seed, variant, IMPERIUM_START_YEAR,
        ENEMY_0_BARBARIAN)) {
        reply_error("map could not be created");
        return;
    }
    window_city_show();
    reply_state();
}

// ---------------------------------------------------------------------------------------------------------------
// Request parsing

static char *next_token(char **cursor)
{
    char *start = *cursor;
    while (*start == ' ' || *start == '\t') {
        start++;
    }
    if (!*start) {
        *cursor = start;
        return 0;
    }
    char *end = start;
    while (*end && *end != ' ' && *end != '\t') {
        end++;
    }
    if (*end) {
        *end++ = 0;
    }
    *cursor = end;
    return start;
}

static char *rest_of_line(char **cursor)
{
    char *start = *cursor;
    while (*start == ' ' || *start == '\t') {
        start++;
    }
    *cursor = start + strlen(start);
    return start;
}

static int int_arg(char **cursor, int fallback)
{
    char *token = next_token(cursor);
    return token ? atoi(token) : fallback;
}

static int mouse_button_from_name(const char *name)
{
    if (name && strcmp(name, "right") == 0) {
        return SDL_BUTTON_RIGHT;
    }
    if (name && strcmp(name, "middle") == 0) {
        return SDL_BUTTON_MIDDLE;
    }
    return SDL_BUTTON_LEFT;
}

static SDL_Keymod modifiers_from_names(char *names)
{
    SDL_Keymod modifiers = KMOD_NONE;
    if (!names) {
        return modifiers;
    }
    for (char *part = strtok(names, "+,"); part; part = strtok(0, "+,")) {
        if (strcmp(part, "ctrl") == 0) {
            modifiers |= KMOD_LCTRL;
        } else if (strcmp(part, "shift") == 0) {
            modifiers |= KMOD_LSHIFT;
        } else if (strcmp(part, "alt") == 0) {
            modifiers |= KMOD_LALT;
        } else if (strcmp(part, "gui") == 0 || strcmp(part, "cmd") == 0) {
            modifiers |= KMOD_LGUI;
        }
    }
    return modifiers;
}

/** Handles one request. Returns 1 if the reply is ready, 0 if it follows after some frames. */
static int handle_request(char *line)
{
    char *cursor = line;
    char *command = next_token(&cursor);
    if (!command) {
        reply_error("empty request");
        return 1;
    }
    if (strcmp(command, "ping") == 0) {
        json_begin_ok();
        json_raw(",\"pong\":true");
        json_end();
    } else if (strcmp(command, "state") == 0) {
        reply_state();
    } else if (strcmp(command, "buildings") == 0) {
        reply_buildings(int_arg(&cursor, 0));
    } else if (strcmp(command, "building") == 0) {
        reply_building((unsigned int) int_arg(&cursor, 0));
    } else if (strcmp(command, "building_types") == 0) {
        reply_building_types();
    } else if (strcmp(command, "open_route") == 0) {
        open_route(int_arg(&cursor, -1));
    } else if (strcmp(command, "trade") == 0) {
        const char *resource_name = next_token(&cursor);
        const char *mode = next_token(&cursor);
        const char *amount = next_token(&cursor);
        if (!city_is_loaded()) {
            reply_error("no city loaded");
        } else if (!resource_name) {
            reply_trade_status();
        } else {
            set_trade(resource_name, mode, amount);
        }
    } else if (strcmp(command, "empire") == 0) {
        reply_empire();
    } else if (strcmp(command, "empire_scroll") == 0) {
        int x = int_arg(&cursor, 0);
        int y = int_arg(&cursor, 0);
        empire_scroll_map(x, y);
        reply_empire();
    } else if (strcmp(command, "tiles") == 0) {
        int x = int_arg(&cursor, 0);
        int y = int_arg(&cursor, 0);
        int width = int_arg(&cursor, 1);
        int height = int_arg(&cursor, 1);
        if (width * height > 1024) {
            reply_error("at most 1024 tiles per request");
        } else {
            reply_tiles(x, y, width, height);
        }
    } else if (strcmp(command, "map") == 0) {
        // separate statements: the evaluation order of function arguments is unspecified in C
        int x = int_arg(&cursor, 0);
        int y = int_arg(&cursor, 0);
        int width = int_arg(&cursor, 0);
        int height = int_arg(&cursor, 0);
        reply_map(x, y, width, height);
    } else if (strcmp(command, "ticks") == 0) {
        int ticks = int_arg(&cursor, 1);
        const char *mode = next_token(&cursor);
        run_ticks(ticks, mode && strcmp(mode, "close") == 0);
    } else if (strcmp(command, "days") == 0) {
        int days = int_arg(&cursor, 1);
        const char *mode = next_token(&cursor);
        run_ticks(days > MAX_TICKS_PER_REQUEST / TICKS_PER_DAY ? MAX_TICKS_PER_REQUEST + 1 : days * TICKS_PER_DAY,
            mode && strcmp(mode, "close") == 0);
    } else if (strcmp(command, "config") == 0) {
        const char *name = next_token(&cursor);
        const char *value = next_token(&cursor);
        int key = name ? config_key_from_name(name) : -1;
        if (key < 0) {
            reply_error("unknown config key %s", name ? name : "");
        } else {
            if (value) {
                config_set_temporary(key, atoi(value));
            }
            json_begin_ok();
            json_raw(",\"key\":");
            json_string(name);
            json_raw(",\"value\":%d,\"default\":%d", config_get(key), config_get_default_value(key));
            json_end();
        }
    } else if (strcmp(command, "tax") == 0) {
        if (!city_is_loaded()) {
            reply_error("no city loaded");
        } else {
            city_finance_set_tax_percentage(int_arg(&cursor, city_finance_tax_percentage()));
            city_finance_estimate_taxes();
            reply_state();
        }
    } else if (strcmp(command, "emperor") == 0) {
        reply_emperor();
    } else if (strcmp(command, "salary") == 0) {
        set_salary(int_arg(&cursor, -1));
    } else if (strcmp(command, "gift") == 0) {
        send_gift(next_token(&cursor));
    } else if (strcmp(command, "games") == 0) {
        reply_games(int_arg(&cursor, 0));
    } else if (strcmp(command, "request") == 0) {
        dispatch_request(int_arg(&cursor, -1));
    } else if (strcmp(command, "figures") == 0) {
        reply_figures(int_arg(&cursor, 0));
    } else if (strcmp(command, "messages") == 0) {
        reply_messages(int_arg(&cursor, 0));
    } else if (strcmp(command, "center") == 0) {
        int x = int_arg(&cursor, -1);
        int y = int_arg(&cursor, -1);
        if (!city_is_loaded()) {
            reply_error("no city loaded");
        } else if (!map_grid_is_inside(x, y, 1)) {
            reply_error("coordinates outside the map");
        } else {
            city_view_go_to_grid_offset(map_grid_offset(x, y));
            window_invalidate();
            reply_state();
        }
    } else if (strcmp(command, "pause") == 0) {
        game_state_pause();
        reply_state();
    } else if (strcmp(command, "resume") == 0) {
        game_state_unpause();
        reply_state();
    } else if (strcmp(command, "speed") == 0) {
        int wanted = int_arg(&cursor, 100);
        for (int i = 0; i < 60 && setting_game_speed() < wanted; i++) {
            setting_increase_game_speed();
        }
        for (int i = 0; i < 60 && setting_game_speed() > wanted; i++) {
            setting_decrease_game_speed();
        }
        reply_state();
    } else if (strcmp(command, "build") == 0) {
        int type = int_arg(&cursor, 0);
        int x1 = int_arg(&cursor, -1);
        int y1 = int_arg(&cursor, -1);
        int x2 = int_arg(&cursor, x1);
        int y2 = int_arg(&cursor, y1);
        build(type, x1, y1, x2, y2);
    } else if (strcmp(command, "new_map") == 0) {
        char *terrain = next_token(&cursor);
        char *size = next_token(&cursor);
        char *seed = next_token(&cursor);
        int variant = int_arg(&cursor, -1);
        new_map(terrain ? terrain : "plain", size ? size : "outpost",
            seed ? (unsigned int) strtoul(seed, 0, 10) : 1, variant);
    } else if (strcmp(command, "resize") == 0) {
        int width = int_arg(&cursor, 1280);
        int height = int_arg(&cursor, 800);
        platform_screen_set_window_size(width, height);
        platform_screen_resize(width, height, 0);
        window_invalidate();
        data.pending.type = PENDING_WAIT;
        data.pending.frames_left = 2;
        return 0;
    } else if (strcmp(command, "load") == 0) {
        char *path = rest_of_line(&cursor);
        int result = game_file_load_saved_game(path);
        if (result != FILE_LOAD_SUCCESS) {
            reply_error("could not load %s (code %d)", path, result);
        } else {
            window_city_show();
            reply_state();
        }
    } else if (strcmp(command, "save") == 0) {
        char *path = rest_of_line(&cursor);
        if (!city_is_loaded() || !game_file_write_saved_game(path)) {
            reply_error("could not save %s", path);
        } else {
            json_begin_ok();
            json_raw(",\"path\":");
            json_string(path);
            json_end();
        }
    } else if (strcmp(command, "screenshot") == 0) {
        char *kind = next_token(&cursor);
        take_screenshot(kind ? kind : "screen", rest_of_line(&cursor));
    } else if (strcmp(command, "move") == 0) {
        int x = int_arg(&cursor, 0);
        int y = int_arg(&cursor, 0);
        push_mouse_motion(x, y);
        data.pending.type = PENDING_WAIT;
        data.pending.frames_left = 2;
        return 0;
    } else if (strcmp(command, "click") == 0) {
        data.pending.x = int_arg(&cursor, 0);
        data.pending.y = int_arg(&cursor, 0);
        data.pending.button = mouse_button_from_name(next_token(&cursor));
        data.pending.type = PENDING_CLICK;
        data.pending.step = 0;
        return 0;
    } else if (strcmp(command, "key") == 0) {
        char *name = next_token(&cursor);
        SDL_Keycode key = name ? SDL_GetKeyFromName(name) : SDLK_UNKNOWN;
        if (key == SDLK_UNKNOWN) {
            reply_error("unknown key '%s' (use SDL key names like Escape, Return, Space, a, F1)", name ? name : "");
            return 1;
        }
        data.pending.key = key;
        data.pending.modifiers = modifiers_from_names(next_token(&cursor));
        data.pending.type = PENDING_KEY;
        data.pending.step = 0;
        return 0;
    } else if (strcmp(command, "text") == 0) {
        push_text(rest_of_line(&cursor));
        data.pending.type = PENDING_WAIT;
        data.pending.frames_left = 2;
        return 0;
    } else if (strcmp(command, "wait_frames") == 0) {
        data.pending.type = PENDING_WAIT;
        data.pending.frames_left = int_arg(&cursor, 1);
        if (data.pending.frames_left < 1) {
            data.pending.frames_left = 1;
        }
        return 0;
    } else {
        reply_error("unknown command '%s'", command);
    }
    return 1;
}

/** Advances a request that spans several frames. Returns 1 when its reply is ready. */
static int advance_pending(void)
{
    switch (data.pending.type) {
        case PENDING_CLICK:
            if (data.pending.step == 0) {
                push_mouse_motion(data.pending.x, data.pending.y);
                push_mouse_button(data.pending.x, data.pending.y, data.pending.button, 1);
            } else if (data.pending.step == 1) {
                push_mouse_button(data.pending.x, data.pending.y, data.pending.button, 0);
            } else if (data.pending.step >= 3) {
                break;
            }
            data.pending.step++;
            return 0;
        case PENDING_KEY:
            if (data.pending.step == 0) {
                push_key(data.pending.key, data.pending.modifiers, 1);
            } else if (data.pending.step == 1) {
                push_key(data.pending.key, data.pending.modifiers, 0);
            } else if (data.pending.step >= 3) {
                break;
            }
            data.pending.step++;
            return 0;
        case PENDING_WAIT:
            if (--data.pending.frames_left > 0) {
                return 0;
            }
            break;
        default:
            return 1;
    }
    data.pending.type = PENDING_NONE;
    reply_state();
    return 1;
}

static void accept_client(void)
{
    agent_socket client = accept(data.listener, 0, 0);
    if (client == AGENT_NO_SOCKET) {
        return;
    }
    if (!set_non_blocking(client)) {
        agent_close_socket(client);
        return;
    }
#ifdef SO_NOSIGPIPE
    int no_sigpipe = 1;
    setsockopt(client, SOL_SOCKET, SO_NOSIGPIPE, (const char *) &no_sigpipe, sizeof(no_sigpipe));
#endif
    // a new connection replaces the old one
    close_client();
    data.client = client;
    log_info("Agent API: client connected", 0, 0);
}

static void read_client(void)
{
    while (data.input_length < sizeof(data.input) - 1) {
        int received = (int) recv(data.client, data.input + data.input_length,
            (int) (sizeof(data.input) - 1 - data.input_length), 0);
        if (received > 0) {
            data.input_length += (size_t) received;
        } else if (received < 0 && last_error_is_would_block()) {
            return;
        } else {
            close_client();
            return;
        }
    }
}

void agent_api_update(void)
{
    if (!data.initialized) {
        return;
    }
    // without a real display there is no vsync: keep the headless game from using a full CPU core
    const char *driver = SDL_GetCurrentVideoDriver();
    if (driver && (strcmp(driver, "dummy") == 0 || strcmp(driver, "offscreen") == 0)) {
        SDL_Delay(5);
    }
    // The mouse of a headless game rests at a screen edge, which would scroll the city on its own.
    // Without window focus the game does not scroll at the edges; clicks give the focus back for their frames.
    if (data.pending.type == PENDING_NONE) {
        mouse_set_window_focus(0);
    }
    accept_client();
    if (data.client == AGENT_NO_SOCKET) {
        return;
    }
    if (data.pending.type != PENDING_NONE) {
        if (advance_pending()) {
            send_reply();
        }
        return;
    }
    read_client();
    if (data.client == AGENT_NO_SOCKET) {
        return;
    }
    data.input[data.input_length] = 0;
    char *newline = strchr(data.input, '\n');
    if (!newline) {
        if (data.input_length >= sizeof(data.input) - 1) {
            reply_error("request too long");
            send_reply();
            data.input_length = 0;
        }
        return;
    }
    *newline = 0;
    if (newline > data.input && newline[-1] == '\r') {
        newline[-1] = 0;
    }
    char line[LINE_MAX_LENGTH];
    snprintf(line, sizeof(line), "%s", data.input);
    size_t consumed = (size_t) (newline - data.input) + 1;
    memmove(data.input, data.input + consumed, data.input_length - consumed);
    data.input_length -= consumed;

    if (handle_request(line)) {
        send_reply();
    }
}
