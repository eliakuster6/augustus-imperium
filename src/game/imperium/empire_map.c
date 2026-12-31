#include "empire_map.h"

#include "core/encoding.h"
#include "core/image.h"
#include "core/image_group.h"
#include "core/string.h"
#include "empire/city.h"
#include "empire/object.h"
#include "empire/trade_route.h"
#include "empire/type.h"
#include "game/imperium/realm.h"
#include "game/imperium/region.h"
#include "game/resource.h"
#include "scenario/editor.h"
#include "scenario/empire.h"
#include "scenario/property.h"

/**
 * A city of the realm on the empire map is marked by its name id: the custom name shows the name of the city,
 * so the name id is free to remember which city of the realm it stands for. Saved games keep the name id in one
 * byte: the base leaves room for every city of a realm below 256 and lies above the names of the standard empires.
 */
#define REALM_CITY_NAME_ID_BASE 230

/** Goods per year a trade partner of the realm asks for. Trade in a realm has no limits: only shown as a guide. */
#define REALM_TRADE_AMOUNT 25

typedef struct {
    int x;
    int y;
} map_position;

/** Where the cities of the regions lie on the map of the standard empire: the middle of the city icon. */
static const map_position ROME_POSITION = { 805, 480 };

static const map_position REGION_POSITIONS[IMPERIUM_REGION_MAX] = {
    [IMPERIUM_REGION_HISPANIA] = { 300, 600 },
    [IMPERIUM_REGION_GALLIA] = { 498, 309 },
    [IMPERIUM_REGION_GERMANIA] = { 660, 180 },
    [IMPERIUM_REGION_BRITANNIA] = { 300, 60 },
    [IMPERIUM_REGION_SICILIA] = { 850, 750 },
    [IMPERIUM_REGION_AFRICA] = { 860, 915 },
    [IMPERIUM_REGION_DACIA] = { 1110, 360 },
    [IMPERIUM_REGION_SARMATIA] = { 1500, 230 },
    [IMPERIUM_REGION_GRAECIA] = { 1150, 600 },
    [IMPERIUM_REGION_CORSICA] = { 605, 480 },
    [IMPERIUM_REGION_RAETIA] = { 640, 250 },
    [IMPERIUM_REGION_PANNONIA] = { 880, 320 },
    [IMPERIUM_REGION_ARMENIA] = { 1850, 560 },
    [IMPERIUM_REGION_MESOPOTAMIA] = { 1900, 750 },
    [IMPERIUM_REGION_PERSIS] = { 1930, 860 },
    [IMPERIUM_REGION_CYRENE] = { 1150, 905 },
    [IMPERIUM_REGION_AEGYPTUS_INFERIOR] = { 1580, 960 },
    [IMPERIUM_REGION_AEGYPTUS_SUPERIOR] = { 1640, 1000 },
    [IMPERIUM_REGION_SARDINIA] = { 595, 583 },
    [IMPERIUM_REGION_NUMIDIA] = { 500, 780 },
    [IMPERIUM_REGION_CARTHAGO] = { 680, 760 },
    [IMPERIUM_REGION_RHENUS] = { 530, 170 },
    [IMPERIUM_REGION_ALBIS] = { 760, 110 },
    [IMPERIUM_REGION_SCANDIA] = { 760, 30 }
};

int imperium_empire_map_trade_is_unlimited(void)
{
    return imperium_realm_is_active();
}

static map_position city_position(const imperium_city *city)
{
    if (city->region < 0 || city->region >= IMPERIUM_REGION_MAX) {
        return ROME_POSITION;
    }
    return REGION_POSITIONS[city->region];
}

static void place_object(empire_object *obj, const imperium_city *city)
{
    map_position position = city_position(city);
    obj->x = position.x - obj->width / 2;
    obj->y = position.y - obj->height / 2;
    obj->expanded.x = obj->x;
    obj->expanded.y = obj->y;
}

static void set_name(full_empire_object *full, const imperium_city *city)
{
    encoding_from_utf8(city->name, full->city_custom_name, sizeof(full->city_custom_name));
}

static void set_icon(full_empire_object *full, empire_city_icon_type icon)
{
    full->empire_city_icon = icon;
    full->obj.empire_city_icon = icon;
    full->obj.image_id = empire_city_get_icon_image_id(icon);
    full->obj.expanded.image_id = full->obj.image_id;
    const image *img = image_get(full->obj.image_id);
    if (img) {
        full->obj.width = img->width;
        full->obj.height = img->height;
    }
}

static const imperium_city *find_realm_city(const imperium_realm *realm, int city_id)
{
    for (int i = 0; i < realm->num_cities; i++) {
        if (realm->cities[i].id == city_id) {
            return &realm->cities[i];
        }
    }
    return 0;
}

static int realm_city_id(const full_empire_object *full)
{
    if (full->city_type != EMPIRE_CITY_TRADE || !full->city_custom_name[0] ||
        full->city_name_id <= REALM_CITY_NAME_ID_BASE) {
        return 0;
    }
    return full->city_name_id - REALM_CITY_NAME_ID_BASE;
}

static int city_sells(const imperium_city *city, resource_type r)
{
    return city->production[r] > 0;
}

/** A city of the realm sells what it produces and buys every other good. */
static void set_trade(empire_city *city, full_empire_object *full, const imperium_city *realm_city)
{
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        int storable = resource_is_storable(r);
        int sells = storable && city_sells(realm_city, r);
        int buys = storable && !sells;
        full->city_sells_resource[r] = sells ? REALM_TRADE_AMOUNT : 0;
        full->city_buys_resource[r] = buys ? REALM_TRADE_AMOUNT : 0;
        if (!city) {
            continue;
        }
        city->sells_resource[r] = sells;
        city->buys_resource[r] = buys;
        // keeps what was traded this year
        trade_route_set_limit(city->route_id, r, buys ? REALM_TRADE_AMOUNT : 0, 1);
        trade_route_set_limit(city->route_id, r, sells ? REALM_TRADE_AMOUNT : 0, 0);
    }
}

static void open_route(int city_id)
{
    empire_city *city = empire_city_get(city_id);
    full_empire_object *full = empire_object_get_full(city->empire_object_id);
    full->trade_route_open = 1;
    full->trade_route_cost = 0;
    city->cost_to_open = 0;
    empire_city_open_trade(city_id, 0);
}

/**
 * The routes of the standard empire are drawn as pictures that end in the city of the standard empire, not in the
 * city of the realm: no route is drawn at all.
 */
static void hide_routes(void)
{
    for (int i = 1; i < empire_object_count(); i++) {
        full_empire_object *full = empire_object_get_full(i);
        if (full->in_use && (full->obj.type == EMPIRE_OBJECT_LAND_TRADE_ROUTE ||
            full->obj.type == EMPIRE_OBJECT_SEA_TRADE_ROUTE)) {
            full->route_hidden = 1;
        }
    }
}

static void add_realm_city(const imperium_city *realm_city)
{
    if (realm_city->id <= 0 || REALM_CITY_NAME_ID_BASE + realm_city->id > 255) {
        return;
    }
    // the trade route object has to follow its city directly
    full_empire_object *full = empire_object_append();
    if (!full) {
        return;
    }
    full_empire_object *route = empire_object_append();
    if (!route) {
        full->in_use = 0;
        return;
    }
    route->in_use = 1;
    route->obj.type = EMPIRE_OBJECT_LAND_TRADE_ROUTE;
    route->obj.image_id = image_group(GROUP_EMPIRE_TRADE_ROUTE_TYPE) + 1;
    route->route_hidden = 1;

    full->in_use = 1;
    full->obj.type = EMPIRE_OBJECT_CITY;
    full->city_type = EMPIRE_CITY_TRADE;
    full->city_name_id = REALM_CITY_NAME_ID_BASE + realm_city->id;
    set_name(full, realm_city);
    set_icon(full, realm_city->status == IMPERIUM_CITY_CAPITAL ?
        EMPIRE_CITY_ICON_ROMAN_CAPITAL : EMPIRE_CITY_ICON_ROMAN_CITY);
    place_object(&full->obj, realm_city);
    full->trade_route_open = 1;
    full->trade_route_cost = 0;
    set_trade(0, full, realm_city);

    empire_object_add_to_cities(full);
    int city_id = empire_city_get_for_object(full->obj.id);
    if (city_id) {
        open_route(city_id);
    }
}

static void remove_city(empire_city *city, int remove_route)
{
    full_empire_object *full = empire_object_get_full(city->empire_object_id);
    full->in_use = 0;
    if (remove_route) {
        empire_object_get_full(city->empire_object_id + 1)->in_use = 0;
    }
    city->in_use = 0;
    city->is_open = 0;
}

void imperium_empire_map_sync(void)
{
    const imperium_realm *realm = imperium_realm_get_current();
    const imperium_city *current = imperium_realm_current_city();
    if (!realm || !current) {
        return;
    }
    // the standard empire is read again from its file whenever a game is loaded, a custom one is saved with it
    if (scenario_empire_id() != SCENARIO_CUSTOM_EMPIRE) {
        scenario_editor_set_custom_empire("");
    }

    int shown[IMPERIUM_MAX_CITIES] = { 0 };
    for (int i = 0; i < empire_city_get_array_size(); i++) {
        empire_city *city = empire_city_get(i);
        if (!city || !city->in_use) {
            continue;
        }
        full_empire_object *full = empire_object_get_full(city->empire_object_id);
        int city_id = realm_city_id(full);
        if (city_id) {
            const imperium_city *realm_city = find_realm_city(realm, city_id);
            if (!realm_city || realm_city->id == current->id) {
                remove_city(city, 1);
                continue;
            }
            for (int c = 0; c < realm->num_cities; c++) {
                if (realm->cities[c].id == city_id) {
                    shown[c] = 1;
                }
            }
            set_name(full, realm_city);
            place_object(&full->obj, realm_city);
            set_trade(city, full, realm_city);
            open_route(i);
            continue;
        }
        switch (city->type) {
            case EMPIRE_CITY_OURS:
                set_name(full, current);
                place_object(&full->obj, current);
                break;
            case EMPIRE_CITY_DISTANT_ROMAN:
            case EMPIRE_CITY_VULNERABLE_ROMAN:
            case EMPIRE_CITY_FUTURE_ROMAN:
                // the realm has not won these cities
                remove_city(city, 0);
                break;
            default:
                break;
        }
    }
    for (int c = 0; c < realm->num_cities; c++) {
        if (!shown[c] && realm->cities[c].id != current->id) {
            add_realm_city(&realm->cities[c]);
        }
    }
    hide_routes();
}
