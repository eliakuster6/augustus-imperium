#include "herder.h"

#include "assets/assets.h"
#include "building/properties.h"
#include "city/finance.h"
#include "core/calc.h"
#include "core/random.h"
#include "empire/city.h"
#include "figure/combat.h"
#include "figure/formation.h"
#include "figure/image.h"
#include "figure/movement.h"
#include "figure/route.h"
#include "game/imperium/terrain_type.h"
#include "map/grid.h"
#include "map/road_access.h"
#include "map/routing.h"

#define TRIPS_PER_CYCLE 3
#define MAX_HERDERS_PER_HERD 3
#define MAX_MEAT_IN_HUT 3
#define MAX_WOOL_IN_HUT 2
#define TICKS_PER_STOP 80
#define TICKS_BETWEEN_SEARCHES 100
#define MAX_DISTANCE_TO_HERD 5
#define TRIPS_PER_NEW_ANIMAL 3

typedef struct {
    figure_type animal;
    resource_type goods[TRIPS_PER_CYCLE]; /**< What the herder brings back, trip after trip */
    int loads;                            /**< Cart loads per trip */
    int stops;                            /**< How many animals the herder looks after on a trip */
} herd_yield;

static const herd_yield YIELDS[] = {
    { FIGURE_SHEEP,     { RESOURCE_WOOL, RESOURCE_WOOL, RESOURCE_MEAT }, 1, 4 },
    { FIGURE_CATTLE,    { RESOURCE_MEAT, RESOURCE_MEAT, RESOURCE_MEAT }, 2, 8 },
    { FIGURE_DEER,      { RESOURCE_MEAT, RESOURCE_MEAT, RESOURCE_MEAT }, 1, 4 },
    { FIGURE_WILD_BOAR, { RESOURCE_MEAT, RESOURCE_MEAT, RESOURCE_MEAT }, 1, 4 },
    { FIGURE_ZEBRA,     { RESOURCE_MEAT, RESOURCE_MEAT, RESOURCE_MEAT }, 1, 4 }
};

#define NUM_YIELDS (sizeof(YIELDS) / sizeof(YIELDS[0]))

static const herd_yield *get_yield(figure_type animal)
{
    for (unsigned int i = 0; i < NUM_YIELDS; i++) {
        if (YIELDS[i].animal == animal) {
            return &YIELDS[i];
        }
    }
    return 0;
}

int figure_herder_can_tend(figure_type animal)
{
    return get_yield(animal) != 0;
}

static int is_tendable_herd(const formation *m)
{
    return m->in_use && m->is_herd && figure_herder_can_tend(m->figure_type);
}

int figure_herder_has_herds(void)
{
    for (int i = 1; i < formation_count(); i++) {
        if (is_tendable_herd(formation_get(i))) {
            return 1;
        }
    }
    return 0;
}

static resource_type goods_of_trip(const herd_yield *yield, int trip)
{
    resource_type resource = yield->goods[trip % TRIPS_PER_CYCLE];
    if (resource == RESOURCE_WOOL && !empire_can_produce_resource_naturally(RESOURCE_WOOL)) {
        return RESOURCE_MEAT;
    }
    return resource;
}

int figure_herder_create(building *hut, int x, int y)
{
    figure *f = figure_create(FIGURE_HERDER, x, y, DIR_4_BOTTOM);
    if (!f->id) {
        return 0;
    }
    f->action_state = FIGURE_ACTION_182_HERDER_IN_HUT;
    f->building_id = hut->id;
    f->is_ghost = 1;
    return f->id;
}

/** Wool nobody fetches does not fill the hut: the herder then brings meat instead. */
static int is_hut_full(const building *hut)
{
    return hut->resources[RESOURCE_MEAT] >= MAX_MEAT_IN_HUT;
}

static resource_type goods_of_next_trip(const building *hut, const herd_yield *yield)
{
    resource_type resource = goods_of_trip(yield, hut->data.industry.progress);
    if (resource == RESOURCE_WOOL && hut->resources[RESOURCE_WOOL] >= MAX_WOOL_IN_HUT) {
        return RESOURCE_MEAT;
    }
    return resource;
}

resource_type figure_herder_take_load(building *hut)
{
    resource_type resource = hut->resources[RESOURCE_WOOL] >= hut->resources[RESOURCE_MEAT] ?
        RESOURCE_WOOL : RESOURCE_MEAT;
    if (hut->resources[resource] <= 0) {
        return RESOURCE_NONE;
    }
    hut->resources[resource]--;
    return resource;
}

resource_type figure_herder_swap_load(building *hut, resource_type resource)
{
    resource_type other = resource == RESOURCE_WOOL ? RESOURCE_MEAT : RESOURCE_WOOL;
    if (hut->resources[other] <= 0) {
        return resource;
    }
    hut->resources[other]--;
    hut->resources[resource]++;
    return other;
}

static const figure *get_herder(const building *hut)
{
    if (!hut->data.industry.fishing_boat_id) {
        return 0;
    }
    const figure *f = figure_get(hut->data.industry.fishing_boat_id);
    return f->state == FIGURE_STATE_ALIVE && f->type == FIGURE_HERDER && f->building_id == hut->id ? f : 0;
}

herder_status figure_herder_get_status(const building *hut)
{
    const figure *f = get_herder(hut);
    if (!f) {
        return HERDER_STATUS_NONE;
    }
    switch (f->action_state) {
        case FIGURE_ACTION_182_HERDER_IN_HUT:
            if (is_hut_full(hut)) {
                return HERDER_STATUS_STORE_FULL;
            }
            return f->min_max_seen ? HERDER_STATUS_NO_HERD : HERDER_STATUS_RESTING;
        case FIGURE_ACTION_183_HERDER_GOING_TO_HERD:
            return HERDER_STATUS_GOING_TO_HERD;
        case FIGURE_ACTION_186_HERDER_RETURNING:
            return HERDER_STATUS_RETURNING;
        default:
            return HERDER_STATUS_TENDING;
    }
}

static formation *get_herd(const figure *f)
{
    if (!f->formation_id || (int) f->formation_id >= formation_count()) {
        return 0;
    }
    formation *m = formation_get(f->formation_id);
    return is_tendable_herd(m) && m->num_figures > 0 ? m : 0;
}

figure_type figure_herder_get_animal(const building *hut)
{
    const figure *f = get_herder(hut);
    const formation *m = f ? get_herd(f) : 0;
    return m ? m->figure_type : FIGURE_NONE;
}

int figure_herder_monthly_production(resource_type resource)
{
    int total = 0;
    for (const building *b = building_first_of_type(BUILDING_HERDERS_HUT); b; b = b->next_of_type) {
        if (b->state != BUILDING_STATE_IN_USE) {
            continue;
        }
        // between two trips the herd is not known: most herds are sheep
        const herd_yield *yield = get_yield(figure_herder_get_animal(b));
        if (!yield) {
            yield = &YIELDS[0];
        }
        int trips = 0;
        for (int i = 0; i < TRIPS_PER_CYCLE; i++) {
            trips += goods_of_trip(yield, i) == resource;
        }
        total += b->data.industry.average_production_per_month * trips / TRIPS_PER_CYCLE;
    }
    return total;
}

static int count_herders(int formation_id)
{
    int herders = 0;
    for (const building *b = building_first_of_type(BUILDING_HERDERS_HUT); b; b = b->next_of_type) {
        const figure *f = get_herder(b);
        if (f && f->action_state != FIGURE_ACTION_182_HERDER_IN_HUT && (int) f->formation_id == formation_id) {
            herders++;
        }
    }
    return herders;
}

static figure *get_animal(const formation *m, int random_animal)
{
    int first = random_animal ? random_from_stdlib() % MAX_FORMATION_FIGURES : 0;
    for (int i = 0; i < MAX_FORMATION_FIGURES; i++) {
        int id = m->figures[(first + i) % MAX_FORMATION_FIGURES];
        if (id > 0) {
            figure *animal = figure_get(id);
            if (!figure_is_dead(animal) && figure_is_herd(animal)) {
                return animal;
            }
        }
    }
    return 0;
}

static void walk_to(figure *f, int action, int x, int y)
{
    f->action_state = action;
    f->destination_x = x;
    f->destination_y = y;
    f->wait_ticks = 0;
    figure_route_remove(f);
}

static int walk_to_animal(figure *f, int action)
{
    const formation *m = get_herd(f);
    const figure *animal = m ? get_animal(m, 1) : 0;
    if (!animal) {
        return 0;
    }
    walk_to(f, action, animal->x, animal->y);
    return 1;
}

static int choose_herd(figure *f, const building *hut)
{
    int nearest = 0;
    int nearest_distance = 0;
    map_routing_calculate_distances(f->x, f->y);
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        if (!is_tendable_herd(m) || m->num_figures <= 0) {
            continue;
        }
        const figure *animal = get_animal(m, 0);
        int distance = animal ? map_routing_distance(animal->grid_offset) : 0;
        if (distance > 0 && goods_of_next_trip(hut, get_yield(m->figure_type)) == RESOURCE_WOOL) {
            // herds wander: without this a hut next to sheep would soon look after cattle
            distance = (distance + 1) / 2;
        }
        if (distance > 0 && (!nearest || distance < nearest_distance) && count_herders(i) < MAX_HERDERS_PER_HERD) {
            nearest = i;
            nearest_distance = distance;
        }
    }
    f->formation_id = nearest;
    return nearest;
}

static void go_home(figure *f, const building *hut, int loads)
{
    map_point road;
    if (!map_has_road_access(hut->x, hut->y, hut->size, &road)) {
        // somebody removed the road: the hut sends out a new herder once it is back
        f->state = FIGURE_STATE_DEAD;
        return;
    }
    f->loads_sold_or_carrying = loads;
    walk_to(f, FIGURE_ACTION_186_HERDER_RETURNING, road.x, road.y);
}

/** A tended herd recovers from the animals it lost. */
static void grow_herd(formation *m, int trip)
{
    if (trip % TRIPS_PER_NEW_ANIMAL || m->num_figures >= m->max_figures) {
        return;
    }
    const figure *parent = get_animal(m, 1);
    if (!parent) {
        return;
    }
    int x = parent->x;
    int y = parent->y;
    figure *young = figure_create(m->figure_type, x, y, DIR_0_TOP);
    if (young->id) {
        young->action_state = FIGURE_ACTION_196_HERD_ANIMAL_AT_REST;
        young->formation_id = m->id;
        young->wait_ticks = young->id & 0x1f;
    }
}

static void finish_tending(figure *f, building *hut, formation *m, const herd_yield *yield)
{
    int trip = hut->data.industry.progress;
    f->resource_id = goods_of_next_trip(hut, yield);
    trip = (trip + 1) % (TRIPS_PER_CYCLE * TRIPS_PER_NEW_ANIMAL);
    hut->data.industry.progress = trip;
    grow_herd(m, trip);
    go_home(f, hut, yield->loads);
}

static void tend(figure *f, building *hut)
{
    formation *m = get_herd(f);
    if (!m) {
        go_home(f, hut, 0);
        return;
    }
    const herd_yield *yield = get_yield(m->figure_type);
    // good pastures make the work faster, poor ones slower
    resource_type resource = goods_of_next_trip(hut, yield);
    int ticks = TICKS_PER_STOP * 100 / (100 + imperium_terrain_current_production_bonus(resource));
    f->wait_ticks++;
    if (f->wait_ticks < ticks) {
        return;
    }
    f->wait_ticks = 0;
    f->roam_length++;
    if (f->roam_length >= yield->stops) {
        finish_tending(f, hut, m, yield);
    } else {
        walk_to_animal(f, FIGURE_ACTION_185_HERDER_WALKING_AMONG_HERD);
    }
}

static void rest_in_hut(figure *f, const building *hut)
{
    f->is_ghost = 1;
    f->image_offset = 0;
    if (hut->num_workers <= 0 || hut->strike_duration_days > 0 || is_hut_full(hut)) {
        f->wait_ticks = 0;
        return;
    }
    int pct_workers = calc_percentage(hut->num_workers, model_get_building(hut->type)->laborers);
    int max_wait_ticks = f->min_max_seen ? TICKS_BETWEEN_SEARCHES : 5 * (102 - pct_workers);
    f->wait_ticks++;
    if (f->wait_ticks < max_wait_ticks) {
        return;
    }
    f->wait_ticks = 0;
    f->roam_length = 0;
    if (choose_herd(f, hut) && walk_to_animal(f, FIGURE_ACTION_183_HERDER_GOING_TO_HERD)) {
        f->min_max_seen = 0;
    } else {
        f->min_max_seen = 1;
    }
}

static int is_close_to_herd(const figure *f)
{
    const formation *m = get_herd(f);
    if (!m) {
        return 0;
    }
    for (int i = 0; i < MAX_FORMATION_FIGURES; i++) {
        if (m->figures[i] > 0) {
            const figure *animal = figure_get(m->figures[i]);
            if (calc_maximum_distance(f->x, f->y, animal->x, animal->y) <= MAX_DISTANCE_TO_HERD) {
                return 1;
            }
        }
    }
    return 0;
}

static void update_image(figure *f)
{
    if (f->action_state == FIGURE_ACTION_149_CORPSE) {
        f->image_id = assets_get_image_id("Walkers", "Slave death 01") + figure_image_corpse_offset(f);
        return;
    }
    int dir = figure_image_normalize_direction(f->direction < 8 ? f->direction : f->previous_tile_direction);
    f->image_id = assets_get_image_id("Walkers", "Slave NE 01") + dir * 12 + f->image_offset;
}

void figure_herder_action(figure *f)
{
    building *hut = building_get(f->building_id);
    if (hut->state != BUILDING_STATE_IN_USE || hut->type != BUILDING_HERDERS_HUT ||
        hut->data.industry.fishing_boat_id != (int) f->id) {
        f->state = FIGURE_STATE_DEAD;
        return;
    }
    f->terrain_usage = TERRAIN_USAGE_PREFER_ROADS;
    f->use_cross_country = 0;
    f->is_ghost = 0;
    f->cart_image_id = 0;
    figure_image_increase_offset(f, 12);

    switch (f->action_state) {
        case FIGURE_ACTION_150_ATTACK:
            figure_combat_handle_attack(f);
            break;
        case FIGURE_ACTION_149_CORPSE:
            figure_combat_handle_corpse(f);
            break;
        case FIGURE_ACTION_182_HERDER_IN_HUT:
            rest_in_hut(f, hut);
            break;
        case FIGURE_ACTION_183_HERDER_GOING_TO_HERD:
        case FIGURE_ACTION_185_HERDER_WALKING_AMONG_HERD:
            figure_movement_move_ticks(f, 1);
            if (f->direction == DIR_FIGURE_AT_DESTINATION) {
                f->direction = f->previous_tile_direction;
                if (is_close_to_herd(f)) {
                    f->action_state = FIGURE_ACTION_184_HERDER_TENDING;
                    f->wait_ticks = 0;
                } else if (!walk_to_animal(f, f->action_state)) {
                    // the herd is gone
                    go_home(f, hut, 0);
                }
            } else if (f->direction == DIR_FIGURE_REROUTE) {
                figure_route_remove(f);
            } else if (f->direction == DIR_FIGURE_LOST) {
                f->direction = f->previous_tile_direction;
                go_home(f, hut, 0);
            }
            break;
        case FIGURE_ACTION_184_HERDER_TENDING:
            f->image_offset = 0;
            tend(f, hut);
            break;
        case FIGURE_ACTION_186_HERDER_RETURNING:
            figure_movement_move_ticks(f, 1);
            if (f->direction == DIR_FIGURE_AT_DESTINATION) {
                f->direction = f->previous_tile_direction;
                f->action_state = FIGURE_ACTION_182_HERDER_IN_HUT;
                f->wait_ticks = 0;
                if (f->loads_sold_or_carrying) {
                    hut->resources[f->resource_id] += f->loads_sold_or_carrying;
                    hut->data.industry.production_current_month += 100 * f->loads_sold_or_carrying;
                    for (int i = 0; i < f->loads_sold_or_carrying; i++) {
                        city_finance_trade_ledger_add_produced(f->resource_id);
                    }
                    f->loads_sold_or_carrying = 0;
                }
            } else if (f->direction == DIR_FIGURE_REROUTE) {
                figure_route_remove(f);
            } else if (f->direction == DIR_FIGURE_LOST) {
                f->state = FIGURE_STATE_DEAD;
            }
            break;
        default:
            f->action_state = FIGURE_ACTION_182_HERDER_IN_HUT;
            break;
    }
    update_image(f);
}
