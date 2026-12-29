#ifndef GAME_IMPERIUM_REGION_H
#define GAME_IMPERIUM_REGION_H

/**
 * Imperium: regions of the known world where outposts can be founded.
 * Every region has a fixed terrain type; its map is generated randomly when the outpost is founded.
 */

#include "game/imperium/terrain_type.h"
#include "figure/type.h"
#include "translation/translation.h"

#define IMPERIUM_REGION_NONE -1

typedef enum {
    IMPERIUM_REGION_HISPANIA = 0,
    IMPERIUM_REGION_GALLIA,
    IMPERIUM_REGION_GERMANIA,
    IMPERIUM_REGION_BRITANNIA,
    IMPERIUM_REGION_SICILIA,
    IMPERIUM_REGION_AFRICA,
    IMPERIUM_REGION_DACIA,
    IMPERIUM_REGION_SARMATIA,
    IMPERIUM_REGION_GRAECIA,
    IMPERIUM_REGION_CORSICA,
    IMPERIUM_REGION_RAETIA,
    IMPERIUM_REGION_PANNONIA,
    IMPERIUM_REGION_MAX
} imperium_region;

imperium_terrain_type imperium_region_terrain(imperium_region region);

translation_key imperium_region_name(imperium_region region);

/**
 * The people who attack outposts in this region.
 */
enemy_type_t imperium_region_enemy(imperium_region region);

#endif // GAME_IMPERIUM_REGION_H
