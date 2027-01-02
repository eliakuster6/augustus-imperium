#include "random_map.h"

#include "building/menu.h"
#include "city/map.h"
#include "city/resource.h"
#include "core/dir.h"
#include "core/lang.h"
#include "core/log.h"
#include "core/string.h"
#include "empire/city.h"
#include "figuretype/animal.h"
#include "game/file.h"
#include "game/file_editor.h"
#include "game/imperium/map_generator.h"
#include "map/grid.h"
#include "map/point.h"
#include "map/terrain.h"
#include "map/tiles.h"
#include "platform/file_manager.h"
#include "scenario/editor.h"
#include "scenario/editor_map.h"
#include "scenario/invasion.h"
#include "scenario/property.h"
#include "scenario/scenario.h"

#define RANDOM_MAP_NAME "imperium_random_map"
#define RANDOM_MAP_FILE RANDOM_MAP_NAME ".mapx"

// indexes into the editor map sizes
#define EDITOR_MAP_SIZE_100 3
#define EDITOR_MAP_SIZE_160 5

#define INITIAL_FUNDS_OUTPOST 3000
#define INITIAL_FUNDS_CAPITAL 8000
#define RESCUE_LOAN 2000

static map_generator_result layout;

static int terrain_for_tile(map_generator_tile tile)
{
    switch (tile) {
        case GEN_TILE_TREE: return TERRAIN_TREE;
        case GEN_TILE_ROCK: return TERRAIN_ROCK;
        case GEN_TILE_WATER: return TERRAIN_WATER;
        case GEN_TILE_MEADOW: return TERRAIN_MEADOW;
        case GEN_TILE_SHRUB: return TERRAIN_SHRUB;
        case GEN_TILE_MARSH: return TERRAIN_MARSHLAND;
        case GEN_TILE_LAND:
        default:
            return TERRAIN_CLEAR;
    }
}

static void apply_tiles(void)
{
    for (int y = 0; y < layout.height; y++) {
        for (int x = 0; x < layout.width; x++) {
            map_terrain_set(map_grid_offset(x, y), terrain_for_tile(layout.tiles[y * layout.width + x]));
        }
    }
}

static void apply_points(void)
{
    scenario_editor_set_entry_point(layout.entry.x, layout.entry.y);
    scenario_editor_set_exit_point(layout.exit.x, layout.exit.y);
    if (layout.river_entry.x >= 0) {
        scenario_editor_set_river_entry_point(layout.river_entry.x, layout.river_entry.y);
        scenario_editor_set_river_exit_point(layout.river_exit.x, layout.river_exit.y);
    }
    for (int i = 0; i < layout.num_invasion; i++) {
        scenario_editor_set_invasion_point(i, layout.invasion[i].x, layout.invasion[i].y);
    }
    for (int i = 0; i < layout.num_fish; i++) {
        scenario_editor_set_fishing_point(i, layout.fish[i].x, layout.fish[i].y);
    }
    for (int i = 0; i < layout.num_herd; i++) {
        scenario_editor_set_herd_point(i, layout.herd[i].x, layout.herd[i].y);
    }
}

/**
 * map_tiles_update_all() puts the entry and exit flags on the map as rock. The game places the flags again when the
 * scenario starts, so flags saved with the map would block two more tiles next to each point and can wall it in.
 */
static void remove_flags_from_map(void)
{
    const map_tile *flags[2] = { city_map_entry_flag(), city_map_exit_flag() };
    map_point positions[2];
    for (int i = 0; i < 2; i++) {
        positions[i].x = flags[i]->x;
        positions[i].y = flags[i]->y;
    }
    map_tiles_remove_entry_exit_flags();
    for (int i = 0; i < 2; i++) {
        int x = positions[i].x;
        int y = positions[i].y;
        // placing a flag removes meadow from its tile
        if (x >= 0 && y >= 0 && x < layout.width && y < layout.height &&
            layout.tiles[y * layout.width + x] == GEN_TILE_MEADOW) {
            map_terrain_add(map_grid_offset(x, y), TERRAIN_MEADOW);
        }
    }
}

static void apply_settings(imperium_terrain_type type, imperium_map_size size, int start_year,
    enemy_type_t enemy)
{
    scenario_change_climate(imperium_terrain_climate(type));
    scenario_editor_toggle_open_play();
    scenario_editor_set_start_year(start_year);
    scenario_editor_set_enemy(scenario_invasion_enemy_id_for_type(enemy));
    scenario_editor_set_initial_funds(size == IMPERIUM_MAP_SIZE_CAPITAL ? INITIAL_FUNDS_CAPITAL : INITIAL_FUNDS_OUTPOST);
    scenario_editor_set_rescue_loan(RESCUE_LOAN);
    scenario_editor_update_brief_description(translation_for(imperium_terrain_name(type)));
}

static int write_scenario(imperium_terrain_type type, imperium_map_size size, uint32_t seed, int variant,
    int start_year, enemy_type_t enemy)
{
    int width = size == IMPERIUM_MAP_SIZE_CAPITAL ? 160 : 100;
    if (!map_generator_generate(type, seed, variant, width, width, &layout)) {
        log_error("Imperium: unable to generate a map for terrain", 0, type);
        return 0;
    }
    game_file_editor_create_blank_map(size == IMPERIUM_MAP_SIZE_CAPITAL ? EDITOR_MAP_SIZE_160 : EDITOR_MAP_SIZE_100);
    // the flags of the city played before may lie outside this map
    city_map_clear_flags();
    apply_settings(type, size, start_year, enemy);
    // the map file carries the terrain: it decides which herds the map starts with
    imperium_terrain_set_current(type);
    apply_tiles();
    apply_points();
    map_tiles_update_all();
    remove_flags_from_map();
    return game_file_editor_write_scenario(dir_append_location(RANDOM_MAP_FILE, PATH_LOCATION_SCENARIO));
}

int imperium_random_map_start(imperium_terrain_type type, imperium_map_size size, uint32_t seed, int variant,
    int start_year, enemy_type_t enemy)
{
    if (!write_scenario(type, size, seed, variant, start_year, enemy)) {
        return 0;
    }
    scenario_settings_init();
    scenario_set_name(string_from_ascii(RANDOM_MAP_NAME));
    scenario_set_custom(2);
    int started = game_file_start_scenario_by_name(string_from_ascii(RANDOM_MAP_NAME));
    // the map file is only needed to start the scenario
    platform_file_manager_remove_file(dir_append_location(RANDOM_MAP_FILE, PATH_LOCATION_SCENARIO));
    if (!started) {
        log_error("Imperium: unable to start the random map", 0, 0);
        return 0;
    }
    if (!*scenario_player_name()) {
        // no name chosen in the settings: messages would be addressed to nobody
        scenario_set_player_name(lang_get_string(9, 5));
    }
    imperium_random_map_apply_terrain_resources(type);
    return 1;
}

void imperium_random_map_apply_terrain_resources(imperium_terrain_type type)
{
    imperium_terrain_set_current(type);
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (resource_is_food(r) || resource_is_raw_material(r)) {
            empire_city_change_own_resource_availability(r, imperium_terrain_can_produce(type, r));
        }
    }
    empire_city_add_wool_buyers();
    building_menu_update();
    city_resource_determine_available(1);
}

void imperium_random_map_add_herds(void)
{
    int terrain = imperium_terrain_get_current();
    if (terrain < 0) {
        return;
    }
    figure_create_missing_herds();
    empire_city_change_own_resource_availability(RESOURCE_WOOL, imperium_terrain_can_produce(terrain, RESOURCE_WOOL));
    empire_city_add_wool_buyers();
}

void imperium_random_map_remove_lacking_resources(imperium_region region)
{
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (imperium_region_lacks_resource(region, r)) {
            empire_city_change_own_resource_availability(r, 0);
        }
    }
    building_menu_update();
    city_resource_determine_available(1);
}
