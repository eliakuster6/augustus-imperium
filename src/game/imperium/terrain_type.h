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

/**
 * Production bonus (positive) or malus (negative) in percent for a raw material or food on this terrain.
 */
int imperium_terrain_production_bonus(imperium_terrain_type type, resource_type resource);

/**
 * Change of the attack strength on outposts of this terrain, in percent.
 */
int imperium_terrain_attack_size_bonus(imperium_terrain_type type);

/**
 * Change of the time between attacks on outposts of this terrain, in percent.
 */
int imperium_terrain_attack_interval_bonus(imperium_terrain_type type);

/**
 * Translated short text with the advantages and disadvantages of the terrain.
 */
translation_key imperium_terrain_description(imperium_terrain_type type);

/**
 * Remembers the terrain of the current city (saved with the game in a hidden scenario variable).
 */
void imperium_terrain_set_current(imperium_terrain_type type);

/**
 * Terrain of the current city, or -1 when the city is not on a generated map.
 */
int imperium_terrain_get_current(void);

/**
 * Production bonus (positive) or malus (negative) in percent for a raw material or food in the current city,
 * or 0 when the city is not on a generated map.
 */
int imperium_terrain_current_production_bonus(resource_type resource);

#endif // GAME_IMPERIUM_TERRAIN_TYPE_H
