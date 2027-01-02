#ifndef GAME_IMPERIUM_REGION_H
#define GAME_IMPERIUM_REGION_H

/**
 * Imperium: regions of the known world.
 * Every region has a fixed terrain type; its map is generated randomly when a city is founded there.
 *
 * The first IMPERIUM_REGION_FREE_MAX regions are free land where outposts can be founded. The other
 * regions are provinces of the great empires (Persia, Egypt, Carthage, the Germanic league); they can
 * only be won by a campaign (see game/imperium/war.h), one province after the other.
 */

#include "game/imperium/terrain_type.h"
#include "game/resource.h"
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
    // provinces of the great empires, three per empire in the order they are conquered
    IMPERIUM_REGION_ARMENIA,
    IMPERIUM_REGION_MESOPOTAMIA,
    IMPERIUM_REGION_PERSIS,
    IMPERIUM_REGION_CYRENE,
    IMPERIUM_REGION_AEGYPTUS_INFERIOR,
    IMPERIUM_REGION_AEGYPTUS_SUPERIOR,
    IMPERIUM_REGION_SARDINIA,
    IMPERIUM_REGION_NUMIDIA,
    IMPERIUM_REGION_CARTHAGO,
    IMPERIUM_REGION_RHENUS,
    IMPERIUM_REGION_ALBIS,
    IMPERIUM_REGION_SCANDIA,
    IMPERIUM_REGION_MAX
} imperium_region;

#define IMPERIUM_REGION_FREE_MAX IMPERIUM_REGION_ARMENIA
#define IMPERIUM_EMPIRE_NONE -1
#define IMPERIUM_EMPIRE_STAGES 3

typedef enum {
    IMPERIUM_EMPIRE_PERSIA = 0,
    IMPERIUM_EMPIRE_EGYPT,
    IMPERIUM_EMPIRE_CARTHAGE,
    IMPERIUM_EMPIRE_GERMANIC,
    IMPERIUM_EMPIRE_MAX
} imperium_empire;

imperium_terrain_type imperium_region_terrain(imperium_region region);

translation_key imperium_region_name(imperium_region region);

/**
 * The people who attack outposts in this region.
 */
enemy_type_t imperium_region_enemy(imperium_region region);

/**
 * The great empire the region belongs to, or IMPERIUM_EMPIRE_NONE for free land.
 */
int imperium_region_empire(imperium_region region);

/**
 * Position of an empire's province in the order of conquest (0 to IMPERIUM_EMPIRE_STAGES - 1),
 * 0 for free land.
 */
int imperium_region_stage(imperium_region region);

/**
 * The province of an empire at the given stage.
 */
imperium_region imperium_empire_region(imperium_empire empire, int stage);

/**
 * Whether the region lacks a raw material or food that its terrain would otherwise offer.
 */
int imperium_region_lacks_resource(imperium_region region, resource_type resource);

/**
 * Whether a city in this region can produce the given raw material or food itself:
 * its terrain has to offer the resource and the region must not lack it.
 */
int imperium_region_can_produce(imperium_region region, resource_type resource);

translation_key imperium_empire_name(imperium_empire empire);

#endif // GAME_IMPERIUM_REGION_H
