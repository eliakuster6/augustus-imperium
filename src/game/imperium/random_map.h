#ifndef GAME_IMPERIUM_RANDOM_MAP_H
#define GAME_IMPERIUM_RANDOM_MAP_H

/**
 * Imperium: turns a generated map layout into a playable scenario and starts it.
 */

#include "figure/type.h"
#include "game/imperium/region.h"
#include "game/imperium/terrain_type.h"

#include <stdint.h>

#define IMPERIUM_START_YEAR -300

typedef enum {
    IMPERIUM_MAP_SIZE_OUTPOST = 0, /**< 100 x 100 tiles */
    IMPERIUM_MAP_SIZE_CAPITAL = 1  /**< 160 x 160 tiles */
} imperium_map_size;

/**
 * Generates a random map and starts it as an open play scenario.
 * Afterwards the caller shows the city window.
 * @param type Terrain type
 * @param size Map size
 * @param seed Seed of the map
 * @param variant Landscape variant (blueprint and orientation) of the terrain type, negative: chosen by the seed
 * @param start_year Year in which the city starts
 * @param enemy People who attack the city
 * @return 1 on success, 0 if the map could not be created or loaded
 */
int imperium_random_map_start(imperium_terrain_type type, imperium_map_size size, uint32_t seed, int variant,
    int start_year, enemy_type_t enemy);

/**
 * Allows the current city to produce exactly the raw materials and food of a terrain type.
 * Must be called after the scenario has been loaded.
 */
void imperium_random_map_apply_terrain_resources(imperium_terrain_type type);

/**
 * Takes the raw materials and food the region lacks away from the current city.
 * Must be called after imperium_random_map_start.
 */
void imperium_random_map_remove_lacking_resources(imperium_region region);

/**
 * Gives a city from a saved game from before there were herders its herds, its wool and buyers for the wool.
 */
void imperium_random_map_add_herds(void);

#endif // GAME_IMPERIUM_RANDOM_MAP_H
