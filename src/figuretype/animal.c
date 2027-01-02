#include "animal.h"

#include "assets/assets.h"
#include "building/building.h"
#include "city/entertainment.h"
#include "city/figures.h"
#include "city/map.h"
#include "city/view.h"
#include "city/race_bet.h"
#include "core/calc.h"
#include "core/image.h"
#include "core/random.h"
#include "figure/combat.h"
#include "figure/formation.h"
#include "figure/formation_layout.h"
#include "figure/image.h"
#include "figure/movement.h"
#include "figure/route.h"
#include "game/imperium/terrain_type.h"
#include "map/desirability.h"
#include "map/figure.h"
#include "map/grid.h"
#include "map/point.h"
#include "map/random.h"
#include "map/routing.h"
#include "map/terrain.h"
#include "scenario/data.h"
#include "scenario/map.h"
#include "scenario/property.h"

static const map_point SEAGULL_OFFSETS[] = {
    {0, 0}, {0, -2}, {-2, 0}, {1, 2}, {2, 0}, {-3, 1}, {4, -3}, {-2, 4}, {0, 0}
};

static const map_point HORSE_DESTINATION_1[] = {
    {2, 1},  {3, 1},  {4, 1},  {5, 1},  {6, 1}, {7, 1}, {8, 1}, {9, 1}, {10, 1}, {11, 1}, {12, 1}, {13, 2},
    {13, 3}, {12, 3}, {11, 3}, {10, 3}, {9, 3}, {8, 3}, {7, 3}, {6, 3}, {5, 3},  {4, 3},  {3, 3},  {2, 2}
};
static const map_point HORSE_DESTINATION_2[] = {
    {13, 3}, {12, 3}, {11, 3}, {10, 3}, {9, 3}, {8, 3}, {7, 3}, {6, 3}, {5, 3},  {4, 3},  {3, 3},  {2, 2},
    {2, 1},  {3, 1},  {4, 1},  {5, 1},  {6, 1}, {7, 1}, {8, 1}, {9, 1}, {10, 1}, {11, 1}, {12, 1}, {13, 2}
};

static const int SHEEP_IMAGE_OFFSETS[] = {
    0,  0,  1,  1,  2,  2,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,
    3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,
    3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,
    3,  3,  3,  3,  4,  4,  5,  5, -1, -1, -1, -1, -1, -1, -1, -1
};

static const int ZEBRA_IMAGE_OFFSETS[] = {
    0,  0,  1,  1,  2,  2,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,
    3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,
    3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,
    3,  3,  3,  3,  4,  4,  4,  4, -13, -13, -13, -13, -13, -13, -13, -13
};

enum {
    HORSE_CREATED = 0,
    HORSE_RACING = 1,
    HORSE_FINISHED = 2
};

static void create_fishing_point(int x, int y)
{
    random_generate_next();
    figure *fish = figure_create(FIGURE_FISH_GULLS, x, y, DIR_0_TOP);
    fish->image_offset = random_byte() & 0x1f;
    fish->progress_on_tile = random_byte() & 7;
    figure_movement_set_cross_country_direction(fish,
        fish->cross_country_x, fish->cross_country_y,
        15 * fish->destination_x, 15 * fish->destination_y, 0);
}

void figure_create_fishing_points(void)
{
    scenario_map_foreach_fishing_point(create_fishing_point);
}

/** Imperium: the herds of generated maps, in the order of the herd points. Every terrain has one to tend. */
static const figure_type TERRAIN_HERDS[IMPERIUM_TERRAIN_MAX][MAX_HERD_POINTS] = {
    [IMPERIUM_TERRAIN_PLAIN] = { FIGURE_SHEEP, FIGURE_CATTLE, FIGURE_SHEEP, FIGURE_CATTLE },
    [IMPERIUM_TERRAIN_RIVER] = { FIGURE_SHEEP, FIGURE_CATTLE, FIGURE_SHEEP, FIGURE_CATTLE },
    [IMPERIUM_TERRAIN_COAST] = { FIGURE_SHEEP, FIGURE_CATTLE, FIGURE_SHEEP, FIGURE_CATTLE },
    [IMPERIUM_TERRAIN_ISLAND] = { FIGURE_SHEEP, FIGURE_SHEEP, FIGURE_SHEEP, FIGURE_SHEEP },
    [IMPERIUM_TERRAIN_FOREST] = { FIGURE_DEER, FIGURE_WOLF, FIGURE_WILD_BOAR, FIGURE_DEER },
    [IMPERIUM_TERRAIN_MOUNTAIN] = { FIGURE_SHEEP, FIGURE_WOLF, FIGURE_SHEEP, FIGURE_WOLF },
    [IMPERIUM_TERRAIN_DESERT] = { FIGURE_ZEBRA, FIGURE_CATTLE, FIGURE_ZEBRA, FIGURE_CATTLE },
    [IMPERIUM_TERRAIN_STEPPE] = { FIGURE_SHEEP, FIGURE_CATTLE, FIGURE_DEER, FIGURE_SHEEP }
};

static int herd_points_used;

static int herd_size(figure_type type)
{
    switch (type) {
        case FIGURE_SHEEP:
        case FIGURE_DEER:
            return 10;
        case FIGURE_ZEBRA:
            return 12;
        default:
            return 8;
    }
}

static void create_herd_of(figure_type herd_type, int x, int y)
{
    int num_animals = herd_size(herd_type);
    int formation_id = formation_create_herd(herd_type, x, y, num_animals);
    if (formation_id > 0) {
        for (int fig = 0; fig < num_animals; fig++) {
            random_generate_next();
            figure *f = figure_create(herd_type, x, y, DIR_0_TOP);
            f->action_state = FIGURE_ACTION_196_HERD_ANIMAL_AT_REST;
            f->formation_id = formation_id;
            f->wait_ticks = f->id & 0x1f;
        }
    }
}

static void create_herd(int x, int y)
{
    int terrain = imperium_terrain_get_current();
    if (terrain >= 0) {
        create_herd_of(TERRAIN_HERDS[terrain][herd_points_used % MAX_HERD_POINTS], x, y);
        herd_points_used++;
        return;
    }
    switch (scenario_property_climate()) {
        case CLIMATE_CENTRAL:
            create_herd_of(FIGURE_SHEEP, x, y);
            break;
        case CLIMATE_NORTHERN:
            create_herd_of(FIGURE_WOLF, x, y);
            break;
        case CLIMATE_DESERT:
            create_herd_of(FIGURE_ZEBRA, x, y);
            break;
        default:
            break;
    }
}

void figure_create_herds(void)
{
    herd_points_used = 0;
    scenario_map_foreach_herd_point(create_herd);
}

static int is_free_pasture(int x, int y)
{
    for (int dy = -2; dy <= 2; dy++) {
        for (int dx = -2; dx <= 2; dx++) {
            if (!map_grid_is_inside(x + dx, y + dy, 1)) {
                return 0;
            }
            int grid_offset = map_grid_offset(x + dx, y + dy);
            if (map_terrain_is(grid_offset, ~TERRAIN_MEADOW) || map_desirability_get(grid_offset)) {
                return 0;
            }
        }
    }
    return map_routing_distance(map_grid_offset(x, y)) > 0;
}

static int has_herd_of(figure_type type)
{
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        if (m->in_use && m->is_herd && m->figure_type == type) {
            return 1;
        }
    }
    return 0;
}

void figure_create_missing_herds(void)
{
    int terrain = imperium_terrain_get_current();
    if (terrain < 0) {
        return;
    }
    const map_tile *entry = city_map_entry_point();
    map_routing_calculate_distances(entry->x, entry->y);
    for (int i = 0; i < MAX_HERD_POINTS; i++) {
        figure_type type = TERRAIN_HERDS[terrain][i];
        if (type == FIGURE_WOLF || has_herd_of(type)) {
            continue;
        }
        for (int tries = 0; tries < 4000; tries++) {
            int x = random_from_stdlib() % map_grid_width();
            int y = random_from_stdlib() % map_grid_height();
            if (is_free_pasture(x, y)) {
                create_herd_of(type, x, y);
                break;
            }
        }
    }
}

void figure_seagulls_action(figure *f)
{
    f->terrain_usage = TERRAIN_USAGE_ANY;
    f->is_ghost = 0;
    f->use_cross_country = 1;
    if (!(f->image_offset & 3) && figure_movement_move_ticks_cross_country(f, 1)) {
        f->progress_on_tile++;
        if (f->progress_on_tile > 8) {
            f->progress_on_tile = 0;
        }
        figure_movement_set_cross_country_destination(f,
            f->source_x + SEAGULL_OFFSETS[f->progress_on_tile].x,
            f->source_y + SEAGULL_OFFSETS[f->progress_on_tile].y);
    }
    if (f->id & 1) {
        figure_image_increase_offset(f, 54);
        f->image_id = image_group(GROUP_FIGURE_SEAGULLS) + f->image_offset / 3;
    } else {
        figure_image_increase_offset(f, 72);
        f->image_id = image_group(GROUP_FIGURE_SEAGULLS) + 18 + f->image_offset / 3;
    }
}

static void herd_get_destination(int index, const formation *m, uint8_t *x, uint8_t *y)
{
    int offset_x = formation_layout_position_x(FORMATION_HERD, index);
    int offset_y = formation_layout_position_y(FORMATION_HERD, index);
    int destination_x = m->destination_x + offset_x;
    int destination_y = m->destination_y + offset_y;
    map_grid_bound(&destination_x, &destination_y);
    *x = destination_x;
    *y = destination_y;
}

void figure_sheep_action(figure *f)
{
    const formation *m = formation_get(f->formation_id);
    f->terrain_usage = TERRAIN_USAGE_ANIMAL;
    f->use_cross_country = 0;
    f->is_ghost = 0;
    city_figures_add_animal();
    figure_image_increase_offset(f, 6);

    switch (f->action_state) {
        case FIGURE_ACTION_150_ATTACK:
            figure_combat_handle_attack(f);
            break;
        case FIGURE_ACTION_149_CORPSE:
            figure_combat_handle_corpse(f);
            break;
        case FIGURE_ACTION_196_HERD_ANIMAL_AT_REST:
            f->wait_ticks++;
            if (f->wait_ticks > 400) {
                f->wait_ticks = f->id & 0x1f;
                f->action_state = FIGURE_ACTION_197_HERD_ANIMAL_MOVING;
                herd_get_destination(f->index_in_formation, m, &f->destination_x, &f->destination_y);
                f->roam_length = 0;
            }
            break;
        case FIGURE_ACTION_197_HERD_ANIMAL_MOVING:
            figure_movement_move_ticks(f, 1);
            if (f->direction == DIR_FIGURE_AT_DESTINATION || f->direction == DIR_FIGURE_LOST) {
                f->direction = f->previous_tile_direction;
                f->action_state = FIGURE_ACTION_196_HERD_ANIMAL_AT_REST;
                f->wait_ticks = f->id & 0x1f;
            } else if (f->direction == DIR_FIGURE_REROUTE) {
                figure_route_remove(f);
            }
            break;
    }
    int dir = figure_image_direction(f);
    if (f->action_state == FIGURE_ACTION_149_CORPSE) {
        f->image_id = image_group(GROUP_FIGURE_SHEEP) + 104 +
            figure_image_corpse_offset(f);
    } else if (f->action_state == FIGURE_ACTION_196_HERD_ANIMAL_AT_REST) {
        if (f->id & 3) {
            f->image_id = image_group(GROUP_FIGURE_SHEEP) + 48 + dir +
                8 * SHEEP_IMAGE_OFFSETS[f->wait_ticks & 0x3f];
        } else {
            f->image_id = image_group(GROUP_FIGURE_SHEEP) + 96 + dir;
        }
    } else {
        f->image_id = image_group(GROUP_FIGURE_SHEEP) + dir + 8 * f->image_offset;
    }
}

void figure_wolf_action(figure *f)
{
    const formation *m = formation_get(f->formation_id);
    f->terrain_usage = TERRAIN_USAGE_ANIMAL;
    f->use_cross_country = 0;
    f->is_ghost = 0;
    city_figures_add_animal();
    figure_image_increase_offset(f, 12);

    switch (f->action_state) {
        case FIGURE_ACTION_150_ATTACK:
            figure_combat_handle_attack(f);
            break;
        case FIGURE_ACTION_149_CORPSE:
            figure_combat_handle_corpse(f);
            break;
        case FIGURE_ACTION_196_HERD_ANIMAL_AT_REST:
            f->wait_ticks++;
            if (f->wait_ticks > 400) {
                f->wait_ticks = f->id & 0x1f;
                f->action_state = FIGURE_ACTION_197_HERD_ANIMAL_MOVING;
                herd_get_destination(f->index_in_formation, m, &f->destination_x, &f->destination_y);
                f->roam_length = 0;
            }
            break;
        case FIGURE_ACTION_197_HERD_ANIMAL_MOVING:
            figure_movement_move_ticks(f, 2);
            if (f->direction == DIR_FIGURE_AT_DESTINATION || f->direction == DIR_FIGURE_LOST) {
                f->direction = f->previous_tile_direction;
                f->action_state = FIGURE_ACTION_196_HERD_ANIMAL_AT_REST;
                f->wait_ticks = f->id & 0x1f;
            } else if (f->direction == DIR_FIGURE_REROUTE) {
                figure_route_remove(f);
            }
            break;
        case FIGURE_ACTION_199_WOLF_ATTACKING:
            figure_movement_move_ticks(f, 2);
            if (f->direction == DIR_FIGURE_AT_DESTINATION) {
                int target_id = figure_combat_get_target_for_wolf(f->x, f->y, 6);
                if (target_id) {
                    figure *target = figure_get(target_id);
                    f->destination_x = target->x;
                    f->destination_y = target->y;
                    f->target_figure_id = target_id;
                    target->targeted_by_figure_id = f->id;
                    f->target_figure_created_sequence = target->created_sequence;
                    figure_route_remove(f);
                } else {
                    f->direction = f->previous_tile_direction;
                    f->action_state = FIGURE_ACTION_196_HERD_ANIMAL_AT_REST;
                    f->wait_ticks = f->id & 0x1f;
                }
            } else if (f->direction == DIR_FIGURE_REROUTE) {
                figure_route_remove(f);
            } else if (f->direction == DIR_FIGURE_LOST) {
                f->direction = f->previous_tile_direction;
                f->action_state = FIGURE_ACTION_196_HERD_ANIMAL_AT_REST;
                f->wait_ticks = f->id & 0x1f;
            }
            break;
    }
    int dir = figure_image_direction(f);
    if (f->action_state == FIGURE_ACTION_149_CORPSE) {
        f->image_id = image_group(GROUP_FIGURE_WOLF) + 96 + figure_image_corpse_offset(f);
    } else if (f->action_state == FIGURE_ACTION_150_ATTACK) {
        f->image_id = image_group(GROUP_FIGURE_WOLF) + 104 +
            dir + 8 * (f->attack_image_offset / 4);
    } else if (f->action_state == FIGURE_ACTION_196_HERD_ANIMAL_AT_REST) {
        f->image_id = image_group(GROUP_FIGURE_WOLF) + 152 + dir;
    } else {
        f->image_id = image_group(GROUP_FIGURE_WOLF) + dir + 8 * f->image_offset;
    }
}

static void update_herd_animal_image(figure *f)
{
    int dir = figure_image_normalize_direction(f->direction < 8 ? f->direction : f->previous_tile_direction);
    int is_corpse = f->action_state == FIGURE_ACTION_149_CORPSE;
    int is_resting = f->action_state == FIGURE_ACTION_196_HERD_ANIMAL_AT_REST;
    switch (f->type) {
        case FIGURE_CATTLE:
            f->image_id = is_corpse ? assets_get_image_id("Walkers", "ox_death_01") + figure_image_corpse_offset(f) :
                assets_get_image_id("Walkers", "ox_ne_01") + dir * 12 + (is_resting ? 0 : f->image_offset);
            break;
        case FIGURE_DEER:
            if (is_corpse) {
                f->image_id = assets_get_image_id("Walkers", "deer_death_01") + figure_image_corpse_offset(f);
            } else if (is_resting && (f->id & 3)) {
                // lowers the head, grazes for a while and looks up again
                int phase = f->wait_ticks & 0x7f;
                int frame = phase < 20 ? phase / 4 : phase >= 108 ? (127 - phase) / 4 : 4;
                f->image_id = assets_get_image_id("Walkers", "deer_eat_ne_01") + dir * 5 + frame;
            } else {
                f->image_id = assets_get_image_id("Walkers", "deer_ne_01") + dir * 12 +
                    (is_resting ? 0 : f->image_offset);
            }
            break;
        default:
            f->image_id = is_corpse ?
                assets_get_image_id("Walkers", "wild_boar_death_01") + figure_image_corpse_offset(f) :
                assets_get_image_id("Walkers", "wild_boar_walk_ne_01") + dir * 8 +
                (is_resting ? 0 : f->image_offset * 2 / 3);
            break;
    }
}

void figure_herd_animal_action(figure *f)
{
    const formation *m = formation_get(f->formation_id);
    f->terrain_usage = TERRAIN_USAGE_ANIMAL;
    f->use_cross_country = 0;
    f->is_ghost = 0;
    city_figures_add_animal();
    figure_image_increase_offset(f, 12);

    switch (f->action_state) {
        case FIGURE_ACTION_150_ATTACK:
            figure_combat_handle_attack(f);
            break;
        case FIGURE_ACTION_149_CORPSE:
            figure_combat_handle_corpse(f);
            break;
        case FIGURE_ACTION_196_HERD_ANIMAL_AT_REST:
            f->wait_ticks++;
            if (f->wait_ticks > 400) {
                f->wait_ticks = f->id & 0x1f;
                f->action_state = FIGURE_ACTION_197_HERD_ANIMAL_MOVING;
                herd_get_destination(f->index_in_formation, m, &f->destination_x, &f->destination_y);
                f->roam_length = 0;
            }
            break;
        case FIGURE_ACTION_197_HERD_ANIMAL_MOVING:
            figure_movement_move_ticks(f, f->type == FIGURE_DEER ? 2 : 1);
            if (f->direction == DIR_FIGURE_AT_DESTINATION || f->direction == DIR_FIGURE_LOST) {
                f->direction = f->previous_tile_direction;
                f->action_state = FIGURE_ACTION_196_HERD_ANIMAL_AT_REST;
                f->wait_ticks = f->id & 0x1f;
            } else if (f->direction == DIR_FIGURE_REROUTE) {
                figure_route_remove(f);
            }
            break;
    }
    update_herd_animal_image(f);
}

static int terrain_blocked_for_animals(int grid_offset)
{
    return map_terrain_is(grid_offset, TERRAIN_TREE | TERRAIN_ROCK | TERRAIN_WATER |
        TERRAIN_BUILDING | TERRAIN_SHRUB | TERRAIN_MARSHLAND);
}

void figure_animal_try_nudge_at(int building_center_tile_grid_offset, int animal_tile_offset, int building_size)
{
    int figure_id = map_figure_at(animal_tile_offset);
    figure *f = figure_get(figure_id);
    if (figure_is_herd(f) && f->type != FIGURE_WOLF
        && f->action_state == FIGURE_ACTION_196_HERD_ANIMAL_AT_REST) {
        const int num_tiles = building_size * 4;
        const int *tile_deltas = map_grid_adjacent_offsets(building_size);
        const int random_value = map_random_get(animal_tile_offset);
        for (int i = 0; i < num_tiles; i++) {
            int current_tile_delta = tile_deltas[(random_value + i) % num_tiles];
            int target_grid_offset = building_center_tile_grid_offset + current_tile_delta;
            if (terrain_blocked_for_animals(target_grid_offset)) {
                continue;
            }
            f->action_state = FIGURE_ACTION_197_HERD_ANIMAL_MOVING;
            f->destination_x = map_grid_offset_to_x(target_grid_offset);
            f->destination_y = map_grid_offset_to_y(target_grid_offset);
            f->roam_length = 0;
            break;
        }
    }
}

void figure_zebra_action(figure *f)
{
    const formation *m = formation_get(f->formation_id);
    f->terrain_usage = TERRAIN_USAGE_ANIMAL;
    f->use_cross_country = 0;
    f->is_ghost = 0;
    city_figures_add_animal();
    figure_image_increase_offset(f, 12);

    switch (f->action_state) {
        case FIGURE_ACTION_150_ATTACK:
            figure_combat_handle_attack(f);
            break;
        case FIGURE_ACTION_149_CORPSE:
            figure_combat_handle_corpse(f);
            break;
        case FIGURE_ACTION_196_HERD_ANIMAL_AT_REST:
            f->wait_ticks++;
            if (f->wait_ticks > 200) {
                f->wait_ticks = f->id & 0x1f;
                f->action_state = FIGURE_ACTION_197_HERD_ANIMAL_MOVING;
                herd_get_destination(f->index_in_formation, m, &f->destination_x, &f->destination_y);
                f->roam_length = 0;
            }
            break;
        case FIGURE_ACTION_197_HERD_ANIMAL_MOVING:
            figure_movement_move_ticks(f, 2);
            if (f->direction == DIR_FIGURE_AT_DESTINATION || f->direction == DIR_FIGURE_LOST) {
                f->direction = f->previous_tile_direction;
                f->action_state = FIGURE_ACTION_196_HERD_ANIMAL_AT_REST;
                f->wait_ticks = f->id & 0x1f;
            } else if (f->direction == DIR_FIGURE_REROUTE) {
                figure_route_remove(f);
            }
            break;
    }
    int dir = figure_image_direction(f);
    if (f->action_state == FIGURE_ACTION_149_CORPSE) {
        f->image_id = image_group(GROUP_FIGURE_ZEBRA) + 96 + figure_image_corpse_offset(f);
    } else if (f->action_state == FIGURE_ACTION_196_HERD_ANIMAL_AT_REST) {
        if (f->id & 3) {
            f->image_id = image_group(GROUP_FIGURE_ZEBRA) + 104 + dir +
                8 * ZEBRA_IMAGE_OFFSETS[f->wait_ticks & 0x3f];
        } else {
            f->image_id = image_group(GROUP_FIGURE_ZEBRA) + dir;
        }
    } else {
        f->image_id = image_group(GROUP_FIGURE_ZEBRA) + dir + 8 * f->image_offset;
    }
}

static void set_horse_destination(figure *f, int state)
{
    building *b = building_get(f->building_id);
    int orientation = city_view_orientation();
    int rotation =  b->subtype.orientation;
    if (state == HORSE_CREATED) {
        map_figure_delete(f);
        if(rotation == 0){
            if (orientation == DIR_0_TOP || orientation == DIR_6_LEFT) {
                f->destination_x = b->x + HORSE_DESTINATION_1[f->wait_ticks_missile].x;
                f->destination_y = b->y + HORSE_DESTINATION_1[f->wait_ticks_missile].y;
            } else {
                f->destination_x = b->x + HORSE_DESTINATION_2[f->wait_ticks_missile].x;
                f->destination_y = b->y + HORSE_DESTINATION_2[f->wait_ticks_missile].y;
            }
        } else {
            if (orientation == DIR_0_TOP || orientation == DIR_2_RIGHT) {
                f->destination_x = b->x + HORSE_DESTINATION_1[f->wait_ticks_missile].y;
                f->destination_y = b->y + HORSE_DESTINATION_1[f->wait_ticks_missile].x;
            } else {
                f->destination_x = b->x + HORSE_DESTINATION_2[f->wait_ticks_missile].y;
                f->destination_y = b->y + HORSE_DESTINATION_2[f->wait_ticks_missile].x;
            }
        }
        if (f->resource_id == 1) {
            f->destination_y++;
        }
        f->x = f->destination_x;
        f->y = f->destination_y;
        f->cross_country_x = 15 * f->x;
        f->cross_country_y = 15 * f->y;
        f->grid_offset = map_grid_offset(f->x, f->y);
        map_figure_add(f);
    } else if (state == HORSE_RACING) {
        if(rotation == 0){
            if (orientation == DIR_0_TOP || orientation == DIR_6_LEFT) {
                f->destination_x = b->x + HORSE_DESTINATION_1[f->wait_ticks_missile].x;
                f->destination_y = b->y + HORSE_DESTINATION_1[f->wait_ticks_missile].y;
            } else {
                f->destination_x = b->x + HORSE_DESTINATION_2[f->wait_ticks_missile].x;
                f->destination_y = b->y + HORSE_DESTINATION_2[f->wait_ticks_missile].y;
            }
        } else {
            if (orientation == DIR_0_TOP || orientation == DIR_2_RIGHT) {
                f->destination_x = b->x + HORSE_DESTINATION_1[f->wait_ticks_missile].y;
                f->destination_y = b->y + HORSE_DESTINATION_1[f->wait_ticks_missile].x;
            } else {
                f->destination_x = b->x + HORSE_DESTINATION_2[f->wait_ticks_missile].y;
                f->destination_y = b->y + HORSE_DESTINATION_2[f->wait_ticks_missile].x;
            }
        }
    } else if (state == HORSE_FINISHED) {
        if(rotation == 0){
            if (orientation == DIR_0_TOP || orientation == DIR_6_LEFT) {
                if (f->resource_id) {
                    f->destination_x = b->x + 1;
                    f->destination_y = b->y + 2;
                } else {
                    f->destination_x = b->x + 1;
                    f->destination_y = b->y + 1;
                }
            } else {
                if (f->resource_id) {
                    f->destination_x = b->x + 12;
                    f->destination_y = b->y + 3;
                } else {
                    f->destination_x = b->x + 12;
                    f->destination_y = b->y + 2;
                }
            }
        } else {  
            if (orientation == DIR_0_TOP || orientation == DIR_2_RIGHT) {
                if (f->resource_id) {
                    f->destination_x = b->x + 2;
                    f->destination_y = b->y + 1;
                } else {
                    f->destination_x = b->x + 1;
                    f->destination_y = b->y + 1;
                }
            } else {
                if (f->resource_id) {
                    f->destination_x = b->x + 3;
                    f->destination_y = b->y + 12;
                } else {
                    f->destination_x = b->x + 2;
                    f->destination_y = b->y + 12;
                }
            }
        }
    }
}

void figure_hippodrome_horse_action(figure *f)
{
    city_entertainment_set_hippodrome_has_race(1);
    f->use_cross_country = 1;
    f->is_ghost = 0;
    figure_image_increase_offset(f, 8);
    if(!(building_get(f->building_id)->state)){
        f->state = FIGURE_STATE_DEAD;
        return;
    }
    switch (f->action_state) {
        case FIGURE_ACTION_200_HIPPODROME_HORSE_CREATED:
            f->image_offset = 0;
            f->wait_ticks_missile = 0;
            set_horse_destination(f, HORSE_CREATED);
            f->wait_ticks++;
            if (f->wait_ticks > 60 && f->resource_id == 0) {
                f->action_state = FIGURE_ACTION_201_HIPPODROME_HORSE_RACING;
                f->wait_ticks = 0;
            }
            f->wait_ticks++;
            if (f->wait_ticks > 20 && f->resource_id == 1) {
                f->action_state = FIGURE_ACTION_201_HIPPODROME_HORSE_RACING;
                f->wait_ticks = 0;
            }
            break;
        case FIGURE_ACTION_201_HIPPODROME_HORSE_RACING:
            f->direction = calc_general_direction(f->x, f->y, f->destination_x, f->destination_y);
            if (f->direction == DIR_FIGURE_AT_DESTINATION) {
                f->wait_ticks_missile++;
                if (f->wait_ticks_missile >= 24) {
                    f->wait_ticks_missile = 0;
                    f->leading_figure_id++;
                    if (f->leading_figure_id >= 6) {
                        f->wait_ticks = 0;
                        f->action_state = FIGURE_ACTION_202_HIPPODROME_HORSE_DONE;
                    }
                    if ((f->id + random_byte()) & 1) {
                        f->speed_multiplier = 3;
                    } else {
                        f->speed_multiplier = 4;
                    }
                } else if (f->wait_ticks_missile == 11) {
                    if ((f->id + random_byte()) & 1) {
                        f->speed_multiplier = 3;
                    } else {
                        f->speed_multiplier = 4;
                    }
                }
                set_horse_destination(f, HORSE_RACING);
                f->direction = calc_general_direction(f->x, f->y, f->destination_x, f->destination_y);
                figure_movement_set_cross_country_direction(f,
                    f->cross_country_x, f->cross_country_y, 15 * f->destination_x, 15 * f->destination_y, 0);
            }
            if (f->action_state != FIGURE_ACTION_202_HIPPODROME_HORSE_DONE) {
                figure_movement_move_ticks_cross_country(f, f->speed_multiplier);
            }
            break;
        case FIGURE_ACTION_202_HIPPODROME_HORSE_DONE:
            if (!f->wait_ticks) {
                set_horse_destination(f, HORSE_FINISHED);
                race_result_process();
                f->direction = calc_general_direction(f->x, f->y, f->destination_x, f->destination_y);
                figure_movement_set_cross_country_direction(f,
                    f->cross_country_x, f->cross_country_y, 15 * f->destination_x, 15 * f->destination_y, 0);
            }
            if (f->direction != DIR_FIGURE_AT_DESTINATION) {
                figure_movement_move_ticks_cross_country(f, 1);
            }
            f->wait_ticks++;
            if (f->wait_ticks > 30) {
                f->image_offset = 0;
            }
            f->wait_ticks++;
            if (f->wait_ticks > 150) {
                f->state = FIGURE_STATE_DEAD;
            }
            break;
    }

    int dir = figure_image_direction(f);
    if (f->resource_id == 0) {
        f->image_id = image_group(GROUP_FIGURE_HIPPODROME_HORSE_1) +
            dir + 8 * f->image_offset;
        f->cart_image_id = image_group(GROUP_FIGURE_HIPPODROME_CART_1) + dir;
    } else {
        f->image_id = image_group(GROUP_FIGURE_HIPPODROME_HORSE_2) +
            dir + 8 * f->image_offset;
        f->cart_image_id = image_group(GROUP_FIGURE_HIPPODROME_CART_2) + dir;
    }
    int cart_dir = (dir + 4) % 8;
    figure_image_set_cart_offset(f, cart_dir);
}

void figure_hippodrome_horse_reroute(void)
{
    if (!city_entertainment_hippodrome_has_race()) {
        return;
    }
    for (unsigned int i = 1; i < figure_count(); i++) {
        figure *f = figure_get(i);
        if (f->state == FIGURE_STATE_ALIVE && f->type == FIGURE_HIPPODROME_HORSES) {
            f->wait_ticks_missile = 0;
            set_horse_destination(f, HORSE_CREATED);
        }
    }
}
