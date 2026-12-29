#ifndef GAME_IMPERIUM_TERRAIN_TYPE_H
#define GAME_IMPERIUM_TERRAIN_TYPE_H

/**
 * Imperium: terrain types of randomly generated cities.
 *
 * Every city of an Imperium campaign is founded on a randomly generated map of one terrain type.
 * The terrain type decides how the map looks (climate, water, forests, rocks) and which raw
 * materials the city can produce.
 */

#include "game/resource.h"
#include "scenario/property.h"
#include "translation/translation.h"

typedef enum {
    IMPERIUM_TERRAIN_PLAIN = 0,
    IMPERIUM_TERRAIN_RIVER,
    IMPERIUM_TERRAIN_COAST,
    IMPERIUM_TERRAIN_ISLAND,
    IMPERIUM_TERRAIN_FOREST,
    IMPERIUM_TERRAIN_MOUNTAIN,
    IMPERIUM_TERRAIN_DESERT,
    IMPERIUM_TERRAIN_STEPPE,
    IMPERIUM_TERRAIN_MAX
} imperium_terrain_type;

/**
 * Climate (graphics set) used for maps of this terrain type.
 */
scenario_climate imperium_terrain_climate(imperium_terrain_type type);

/**
 * Translated name of the terrain type.
 */
translation_key imperium_terrain_name(imperium_terrain_type type);

/**
 * Whether a city on this terrain can produce the given raw material or food itself.
 * Finished goods are not covered: they follow from their raw materials.
 */
int imperium_terrain_can_produce(imperium_terrain_type type, resource_type resource);

#endif // GAME_IMPERIUM_TERRAIN_TYPE_H
