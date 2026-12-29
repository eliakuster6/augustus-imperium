#include "terrain_type.h"

#define R(resource) (1u << (resource))

typedef struct {
    scenario_climate climate;
    translation_key name;
    unsigned int resources; /**< Bit mask of raw materials and food the city can produce */
} terrain_info;

static const terrain_info TERRAINS[IMPERIUM_TERRAIN_MAX] = {
    [IMPERIUM_TERRAIN_PLAIN] = {
        CLIMATE_CENTRAL, TR_IMPERIUM_TERRAIN_PLAIN,
        R(RESOURCE_WHEAT) | R(RESOURCE_VEGETABLES) | R(RESOURCE_FRUIT) | R(RESOURCE_MEAT) | R(RESOURCE_CLAY) |
        R(RESOURCE_TIMBER) | R(RESOURCE_OLIVES) | R(RESOURCE_VINES) | R(RESOURCE_SAND) | R(RESOURCE_STONE)
    },
    [IMPERIUM_TERRAIN_RIVER] = {
        CLIMATE_CENTRAL, TR_IMPERIUM_TERRAIN_RIVER,
        R(RESOURCE_WHEAT) | R(RESOURCE_VEGETABLES) | R(RESOURCE_FRUIT) | R(RESOURCE_FISH) | R(RESOURCE_CLAY) |
        R(RESOURCE_TIMBER) | R(RESOURCE_OLIVES) | R(RESOURCE_VINES) | R(RESOURCE_SAND)
    },
    [IMPERIUM_TERRAIN_COAST] = {
        CLIMATE_CENTRAL, TR_IMPERIUM_TERRAIN_COAST,
        R(RESOURCE_WHEAT) | R(RESOURCE_VEGETABLES) | R(RESOURCE_FRUIT) | R(RESOURCE_FISH) | R(RESOURCE_CLAY) |
        R(RESOURCE_TIMBER) | R(RESOURCE_OLIVES) | R(RESOURCE_VINES) | R(RESOURCE_SAND) | R(RESOURCE_STONE)
    },
    [IMPERIUM_TERRAIN_ISLAND] = {
        CLIMATE_CENTRAL, TR_IMPERIUM_TERRAIN_ISLAND,
        R(RESOURCE_VEGETABLES) | R(RESOURCE_FRUIT) | R(RESOURCE_FISH) | R(RESOURCE_CLAY) | R(RESOURCE_TIMBER) |
        R(RESOURCE_OLIVES) | R(RESOURCE_VINES) | R(RESOURCE_SAND) | R(RESOURCE_MARBLE)
    },
    [IMPERIUM_TERRAIN_FOREST] = {
        CLIMATE_NORTHERN, TR_IMPERIUM_TERRAIN_FOREST,
        R(RESOURCE_WHEAT) | R(RESOURCE_VEGETABLES) | R(RESOURCE_FRUIT) | R(RESOURCE_MEAT) | R(RESOURCE_FISH) |
        R(RESOURCE_CLAY) | R(RESOURCE_TIMBER) | R(RESOURCE_IRON) | R(RESOURCE_STONE)
    },
    [IMPERIUM_TERRAIN_MOUNTAIN] = {
        CLIMATE_NORTHERN, TR_IMPERIUM_TERRAIN_MOUNTAIN,
        R(RESOURCE_VEGETABLES) | R(RESOURCE_MEAT) | R(RESOURCE_TIMBER) | R(RESOURCE_IRON) | R(RESOURCE_MARBLE) |
        R(RESOURCE_GOLD) | R(RESOURCE_STONE)
    },
    [IMPERIUM_TERRAIN_DESERT] = {
        CLIMATE_DESERT, TR_IMPERIUM_TERRAIN_DESERT,
        R(RESOURCE_WHEAT) | R(RESOURCE_FRUIT) | R(RESOURCE_OLIVES) | R(RESOURCE_CLAY) | R(RESOURCE_GOLD) |
        R(RESOURCE_SAND) | R(RESOURCE_STONE)
    },
    [IMPERIUM_TERRAIN_STEPPE] = {
        CLIMATE_CENTRAL, TR_IMPERIUM_TERRAIN_STEPPE,
        R(RESOURCE_WHEAT) | R(RESOURCE_VEGETABLES) | R(RESOURCE_MEAT) | R(RESOURCE_CLAY) | R(RESOURCE_TIMBER) |
        R(RESOURCE_SAND) | R(RESOURCE_STONE) | R(RESOURCE_IRON)
    }
};

static const terrain_info *get_info(imperium_terrain_type type)
{
    if (type < 0 || type >= IMPERIUM_TERRAIN_MAX) {
        type = IMPERIUM_TERRAIN_PLAIN;
    }
    return &TERRAINS[type];
}

scenario_climate imperium_terrain_climate(imperium_terrain_type type)
{
    return get_info(type)->climate;
}

translation_key imperium_terrain_name(imperium_terrain_type type)
{
    return get_info(type)->name;
}

int imperium_terrain_can_produce(imperium_terrain_type type, resource_type resource)
{
    if (resource <= RESOURCE_NONE || resource > RESOURCE_STONE) {
        return 0;
    }
    return (get_info(type)->resources & R(resource)) != 0;
}
