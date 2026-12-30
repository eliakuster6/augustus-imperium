#include "market.h"

#include "building/building.h"
#include "building/distribution.h"
#include "building/market_share.h"
#include "building/monument.h"
#include "building/properties.h"
#include "core/calc.h"
#include "core/config.h"
#include "game/resource.h"
#include "map/data.h"
#include "map/grid.h"
#include "map/road_network.h"
#include "scenario/property.h"

#include <stdlib.h>

#define MAX_FOOD 600

int building_market_get_max_food_stock(building *market)
{
    int max_stock = 0;
    if (market->id > 0 && market->type == BUILDING_MARKET) {
        for (resource_type r = RESOURCE_MIN_FOOD; r < RESOURCE_MAX_FOOD; r++) {
            if (!resource_is_inventory(r)) {
                continue;
            }
            int stock = market->resources[r];
            if (stock > max_stock) {
                max_stock = stock;
            }
        }
    }
    return max_stock;
}

int building_market_get_max_goods_stock(building *market)
{
    int max_stock = 0;
    if (market->id > 0 && market->type == BUILDING_MARKET) {
        for (resource_type r = RESOURCE_MIN_NON_FOOD; r < RESOURCE_MAX_NON_FOOD; r++) {
            if (!resource_is_inventory(r)) {
                continue;
            }
            int stock = market->resources[r];
            if (stock > max_stock) {
                max_stock = stock;
            }
        }
    }
    return max_stock;
}

static int is_good_wanted(building *market, resource_type resource)
{
    return market->accepted_goods[resource] > 1;
}

int building_market_get_needed_inventory(building *market, resource_storage_info info[RESOURCE_MAX])
{
    int needed = 0;
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX_FOOD; r++) {
        info[r].needed = building_distribution_resource_is_handled(r, BUILDING_MARKET) &&
            !scenario_property_rome_supplies_wheat() && building_distribution_is_good_accepted(market, r);
        if (!needed && info[r].needed) {
            needed = 1;
        }
    }
    for (resource_type r = RESOURCE_MIN_NON_FOOD; r < RESOURCE_MAX_NON_FOOD; r++) {
        info[r].needed = building_distribution_resource_is_handled(r, BUILDING_MARKET) && is_good_wanted(market, r);
        if (!needed && info[r].needed) {
            needed = 1;
        }
    }
    return needed;
}

resource_type building_market_fetch_inventory(building *market, resource_storage_info info[RESOURCE_MAX])
{
    // Prefer whichever good we don't have
    resource_type fetch_inventory = building_distribution_fetch(market, info, 0, 1);
    if (fetch_inventory != RESOURCE_NONE) {
        return fetch_inventory;
    }
    // Then prefer smallest stock below baseline stock
    fetch_inventory = building_distribution_fetch(market, info, BASELINE_STOCK, 0);
    if (fetch_inventory != RESOURCE_NONE) {
        return fetch_inventory;
    }

    for (resource_type r = RESOURCE_MIN_NON_FOOD; r < RESOURCE_MAX_NON_FOOD; r++) {
        info[r].needed = 0;
    }

    // All items well stocked: pick food below threshold
    fetch_inventory = building_distribution_fetch(market, info, MAX_FOOD, 0);
    if (fetch_inventory != RESOURCE_NONE) {
        return fetch_inventory;
    }

    return RESOURCE_NONE;
}

int building_market_get_storage_destination(building *market)
{
    resource_storage_info info[RESOURCE_MAX] = { 0 };
    if (!building_market_get_needed_inventory(market, info) ||
        !building_distribution_get_resource_storages_for_building(info, market,
            config_get(CONFIG_GP_CH_MARKET_RANGE) ? MARKET_MAX_DISTANCE : map_data.width)) {
        return 0;
    }
    int fetch_inventory = building_market_fetch_inventory(market, info);
    market->data.market.fetch_inventory_id = fetch_inventory;
    return info[fetch_inventory].building_id;
}

void building_market_fill_markets(void)
{
    for (building *market = building_first_of_type(BUILDING_MARKET); market; market = market->next_of_type) {
        for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
            if (!resource_is_inventory(r)) {
                continue;
            }
            market->resources[r] = 2000;
        }
    }
}

// Imperium: the market hands out its stock to the houses in its area

#define MAX_HOUSES_COVERED 300

static struct {
    building **houses;
    int num_houses;
    int capacity;
    building **in_range;
    int *shortfall;
    int *given;
} distribution;

static int ensure_capacity(int needed)
{
    if (needed <= distribution.capacity) {
        return 1;
    }
    int capacity = needed + 256;
    building **houses = realloc(distribution.houses, capacity * sizeof(building *));
    if (!houses) {
        return 0;
    }
    distribution.houses = houses;
    building **in_range = realloc(distribution.in_range, capacity * sizeof(building *));
    if (!in_range) {
        return 0;
    }
    distribution.in_range = in_range;
    int *shortfall = realloc(distribution.shortfall, capacity * sizeof(int));
    if (!shortfall) {
        return 0;
    }
    distribution.shortfall = shortfall;
    int *given = realloc(distribution.given, capacity * sizeof(int));
    if (!given) {
        return 0;
    }
    distribution.given = given;
    distribution.capacity = capacity;
    return 1;
}

static int collect_houses(void)
{
    distribution.num_houses = 0;
    int count = building_count();
    if (!ensure_capacity(count)) {
        return 0;
    }
    for (int i = 1; i < count; i++) {
        building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && b->house_size && b->house_population > 0) {
            distribution.houses[distribution.num_houses++] = b;
        }
    }
    return 1;
}

/**
 * Houses do not store their road network: building_maintenance_check_rome_access() only keeps their road access tile.
 */
static int house_road_network(const building *house)
{
    return map_road_network_get(map_grid_offset(house->road_access_x, house->road_access_y));
}

static int collect_houses_in_range(building *market)
{
    int size = building_properties_for_type(market->type)->size;
    int num = 0;
    for (int i = 0; i < distribution.num_houses; i++) {
        building *house = distribution.houses[i];
        if (house_road_network(house) == market->road_network_id &&
            building_dist(market->x, market->y, size, size, house) <= MARKET_MAX_DISTANCE) {
            distribution.in_range[num++] = house;
        }
    }
    return num;
}

static int handles_resource(const building *market, resource_type r)
{
    return resource_is_inventory(r) && building_distribution_resource_is_handled(r, BUILDING_MARKET) &&
        building_distribution_is_good_accepted(market, r);
}

static int house_target_stock(const building *house, resource_type r)
{
    // Houses stock up for the next level so they can evolve
    int level = house->subtype.house_level;
    if (level < HOUSE_LUXURY_PALACE) {
        level++;
    }
    const model_house *model = model_get_house(level);
    if (r >= RESOURCE_MIN_FOOD && r < RESOURCE_MAX_FOOD) {
        return model->food_types ? 4 * house->house_highest_population : 0;
    }
    int goods_no = building_monument_working(BUILDING_GRAND_TEMPLE_VENUS) ? 12 : 8;
    switch (r) {
        case RESOURCE_POTTERY:
            return goods_no * model->pottery;
        case RESOURCE_FURNITURE:
            return goods_no * model->furniture;
        case RESOURCE_OIL:
            return goods_no * model->oil;
        case RESOURCE_WINE:
            return goods_no * model->wine;
        default:
            return 0;
    }
}

static int compare_house_level(const void *a, const void *b)
{
    const building *house_a = *(building * const *) a;
    const building *house_b = *(building * const *) b;
    if (house_a->subtype.house_level != house_b->subtype.house_level) {
        return house_b->subtype.house_level - house_a->subtype.house_level;
    }
    return (int) house_a->id - (int) house_b->id;
}

static int distribution_interval_days(const building *market)
{
    int pct_workers = calc_percentage(market->num_workers, building_get_required_workers(market));
    if (pct_workers >= 100) {
        return 1;
    } else if (pct_workers >= 75) {
        return 2;
    } else if (pct_workers >= 50) {
        return 3;
    } else if (pct_workers >= 25) {
        return 5;
    } else {
        return 8;
    }
}

static void share_resource(building *market, resource_type r, int num_houses)
{
    int any_need = 0;
    for (int i = 0; i < num_houses; i++) {
        building *house = distribution.in_range[i];
        int target = house_target_stock(house, r);
        if (target > 0) {
            any_need = 1;
        }
        distribution.shortfall[i] = target - house->resources[r];
    }
    if (!any_need) {
        return;
    }
    if (r >= RESOURCE_MIN_NON_FOOD) {
        // Tell the market lady that houses want this good
        market->accepted_goods[r] = 11;
    }
    int start = 0;
    while (start < num_houses && market->resources[r] > 0) {
        int end = num_houses;
        if (building_market_get_distribution_mode(market) == MARKET_DISTRIBUTE_BY_LEVEL) {
            end = start + 1;
            while (end < num_houses &&
                distribution.in_range[end]->subtype.house_level == distribution.in_range[start]->subtype.house_level) {
                end++;
            }
        }
        int handed_out = building_market_share(market->resources[r], &distribution.shortfall[start],
            &distribution.given[start], end - start);
        for (int i = start; i < end; i++) {
            distribution.in_range[i]->resources[r] += distribution.given[i];
        }
        market->resources[r] -= handed_out;
        start = end;
    }
}

static void supply_houses(building *market)
{
    int num_houses = collect_houses_in_range(market);
    market->houses_covered = num_houses > MAX_HOUSES_COVERED ? MAX_HOUSES_COVERED : num_houses;
    if (market->num_workers <= 0 || num_houses == 0) {
        return;
    }
    market->figure_spawn_delay++;
    if (market->figure_spawn_delay < distribution_interval_days(market)) {
        return;
    }
    market->figure_spawn_delay = 0;
    if (building_market_get_distribution_mode(market) == MARKET_DISTRIBUTE_BY_LEVEL) {
        qsort(distribution.in_range, num_houses, sizeof(building *), compare_house_level);
    }
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (handles_resource(market, r)) {
            share_resource(market, r, num_houses);
        }
    }
}

void building_market_distribute_to_houses(void)
{
    if (!building_first_of_type(BUILDING_MARKET) || !collect_houses()) {
        return;
    }
    for (building *market = building_first_of_type(BUILDING_MARKET); market; market = market->next_of_type) {
        if (market->state == BUILDING_STATE_IN_USE) {
            supply_houses(market);
        }
    }
}

market_distribution_mode building_market_get_distribution_mode(const building *market)
{
    return market->market_distribution_mode < MARKET_DISTRIBUTE_MAX ?
        market->market_distribution_mode : MARKET_DISTRIBUTE_EVEN;
}

void building_market_toggle_distribution_mode(building *market)
{
    market->market_distribution_mode = (building_market_get_distribution_mode(market) + 1) % MARKET_DISTRIBUTE_MAX;
}

void building_market_get_supply_info(building *market, int *houses, int *percent)
{
    *houses = 0;
    *percent = 100;
    if (!collect_houses()) {
        return;
    }
    int num_houses = collect_houses_in_range(market);
    *houses = num_houses;
    int needed = 0;
    int in_stock = 0;
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (!handles_resource(market, r)) {
            continue;
        }
        for (int i = 0; i < num_houses; i++) {
            building *house = distribution.in_range[i];
            int target = house_target_stock(house, r);
            if (target <= 0) {
                continue;
            }
            needed += target;
            in_stock += house->resources[r] < target ? house->resources[r] : target;
        }
    }
    if (needed > 0) {
        *percent = calc_percentage(in_stock, needed);
    }
}
