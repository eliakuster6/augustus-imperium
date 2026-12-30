#ifndef GAME_IMPERIUM_MAP_GENERATOR_H
#define GAME_IMPERIUM_MAP_GENERATOR_H

/**
 * Imperium: random map generator.
 *
 * Creates the layout of a map of one terrain type from a seed: what lies on every tile and where
 * the entry, exit, invasion, river, fishing and herd points are. The generator does not touch the
 * game state; random_map.c turns the layout into a scenario. The landscape follows a blueprint of the
 * terrain type (map_blueprints.c) in one of 8 orientations: together they form the variant. The same
 * seed, terrain type, variant and size always give the same map with the same build of the game.
 */

#include "game/imperium/terrain_type.h"

#include <stdint.h>

#define MAP_GENERATOR_MAX_SIZE 160
#define MAP_GENERATOR_MAX_INVASION_POINTS 8
#define MAP_GENERATOR_MAX_FISH_POINTS 8
#define MAP_GENERATOR_MAX_HERD_POINTS 4

typedef enum {
    GEN_TILE_LAND = 0,
    GEN_TILE_TREE,
    GEN_TILE_ROCK,
    GEN_TILE_WATER,
    GEN_TILE_MEADOW,
    GEN_TILE_SHRUB,
    GEN_TILE_MARSH
} map_generator_tile;

typedef struct {
    int x;
    int y; /**< Both -1 when the point is not set */
} map_generator_point;

typedef struct {
    int width;
    int height;
    uint8_t tiles[MAP_GENERATOR_MAX_SIZE * MAP_GENERATOR_MAX_SIZE]; /**< map_generator_tile, index y * width + x */
    map_generator_point entry;
    map_generator_point exit;
    map_generator_point river_entry;
    map_generator_point river_exit;
    map_generator_point invasion[MAP_GENERATOR_MAX_INVASION_POINTS];
    int num_invasion;
    map_generator_point fish[MAP_GENERATOR_MAX_FISH_POINTS];
    int num_fish;
    map_generator_point herd[MAP_GENERATOR_MAX_HERD_POINTS];
    int num_herd;
} map_generator_result;

/**
 * Number of different variants (blueprint and orientation) of a terrain type.
 */
int map_generator_num_variants(imperium_terrain_type type);

/**
 * Generates a map layout.
 * @param type Terrain type
 * @param seed Seed, the same seed gives the same map
 * @param variant Blueprint and orientation, see map_generator_num_variants; negative: chosen by the seed
 * @param width Map width, at most MAP_GENERATOR_MAX_SIZE
 * @param height Map height, at most MAP_GENERATOR_MAX_SIZE
 * @param result Filled with the layout
 * @return 1 when the map has a valid entry and exit, 0 on invalid arguments
 */
int map_generator_generate(imperium_terrain_type type, uint32_t seed, int variant, int width, int height,
    map_generator_result *result);

#endif // GAME_IMPERIUM_MAP_GENERATOR_H
