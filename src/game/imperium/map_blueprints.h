#ifndef GAME_IMPERIUM_MAP_BLUEPRINTS_H
#define GAME_IMPERIUM_MAP_BLUEPRINTS_H

/**
 * Imperium: blueprints of the random maps.
 *
 * A blueprint is a landscape idea of one terrain type, such as a river valley or a bay. It paints the large
 * shapes of the map: water, forests, rocks, meadows. Noise only roughens their edges. Every blueprint can lie in
 * 8 orientations (rotated and mirrored), and the seed moves and sizes its shapes.
 */

#include "game/imperium/terrain_type.h"

#include <stdint.h>

#define MAP_BLUEPRINT_ORIENTATIONS 8

/** Number of blueprints of a terrain type. */
int map_blueprints_count(imperium_terrain_type type);

/**
 * Paints a blueprint.
 * @param tiles width * height map_generator_tile values, all GEN_TILE_LAND when called
 */
void map_blueprints_paint(imperium_terrain_type type, int blueprint, int orientation, uint32_t seed,
    int width, int height, uint8_t *tiles);

#endif // GAME_IMPERIUM_MAP_BLUEPRINTS_H
