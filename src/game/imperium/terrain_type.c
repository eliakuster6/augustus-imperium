#include "terrain_type.h"

#include "scenario/custom_variable.h"

#define R(resource) (1u << (resource))

#define MAX_BONUSES 6

typedef struct {
    resource_type resource;
    int percent;
} production_bonus;

typedef struct {
    scenario_climate climate;
    translation_key name;
    unsigned int resources; /**< Bit mask of raw materials and food the city can produce */
} terrain_info;

typedef struct {
    translation_key description;
    int attack_size_bonus;
    int attack_interval_bonus;
    production_bonus bonuses[MAX_BONUSES];
} terrain_effects;

static const uint8_t TERRAIN_VARIABLE[] = "imperium_terrain";

static const terrain_effects EFFECTS[IMPERIUM_TERRAIN_MAX] = {
    [IMPERIUM_TERRAIN_PLAIN] = { TR_IMPERIUM_TERRAIN_PLAIN_DESC, 25, 0,
        { { RESOURCE_WHEAT, 25 }, { RESOURCE_VEGETABLES, 25 } } },
    [IMPERIUM_TERRAIN_RIVER] = { TR_IMPERIUM_TERRAIN_RIVER_DESC, 0, 0,
        { { RESOURCE_WHEAT, 25 }, { RESOURCE_VEGETABLES, 25 }, { RESOURCE_FRUIT, 25 }, { RESOURCE_CLAY, 25 } } },
    [IMPERIUM_TERRAIN_COAST] = { TR_IMPERIUM_TERRAIN_COAST_DESC, 0, 0,
        { { RESOURCE_FISH, 50 }, { RESOURCE_OLIVES, 25 }, { RESOURCE_VINES, 25 } } },
    [IMPERIUM_TERRAIN_ISLAND] = { TR_IMPERIUM_TERRAIN_ISLAND_DESC, 0, 50,
        { { RESOURCE_FISH, 50 }, { RESOURCE_OLIVES, 50 }, { RESOURCE_VINES, 50 } } },
    [IMPERIUM_TERRAIN_FOREST] = { TR_IMPERIUM_TERRAIN_FOREST_DESC, 0, 0,
        { { RESOURCE_TIMBER, 50 }, { RESOURCE_MEAT, 25 }, { RESOURCE_WHEAT, -25 } } },
    [IMPERIUM_TERRAIN_MOUNTAIN] = { TR_IMPERIUM_TERRAIN_MOUNTAIN_DESC, -25, 0,
        { { RESOURCE_IRON, 50 }, { RESOURCE_MARBLE, 50 }, { RESOURCE_GOLD, 25 }, { RESOURCE_STONE, 25 },
          { RESOURCE_VEGETABLES, -25 } } },
    [IMPERIUM_TERRAIN_DESERT] = { TR_IMPERIUM_TERRAIN_DESERT_DESC, 0, 0,
        { { RESOURCE_GOLD, 50 }, { RESOURCE_SAND, 50 }, { RESOURCE_WHEAT, -25 } } },
    [IMPERIUM_TERRAIN_STEPPE] = { TR_IMPERIUM_TERRAIN_STEPPE_DESC, 0, -20,
        { { RESOURCE_MEAT, 50 }, { RESOURCE_WHEAT, 25 }, { RESOURCE_TIMBER, -25 } } }
};

static const terrain_info TERRAINS[IMPERIUM_TERRAIN_MAX] = {
    [IMPERIUM_TERRAIN_PLAIN] = {
        CLIMATE_CENTRAL, TR_IMPERIUM_TERRAIN_PLAIN,
        R(RESOURCE_WHEAT) | R(RESOURCE_VEGETABLES) | R(RESOURCE_FRUIT) | R(RESOURCE_MEAT) | R(RESOURCE_CLAY) |
        R(RESOURCE_TIMBER) | R(RESOURCE_OLIVES) | R(RESOURCE_VINES) | R(RESOURCE_SAND) | R(RESOURCE_STONE) | R(RESOURCE_WOOL)
    },
    [IMPERIUM_TERRAIN_RIVER] = {
        CLIMATE_CENTRAL, TR_IMPERIUM_TERRAIN_RIVER,
        R(RESOURCE_WHEAT) | R(RESOURCE_VEGETABLES) | R(RESOURCE_FRUIT) | R(RESOURCE_FISH) | R(RESOURCE_CLAY) |
        R(RESOURCE_TIMBER) | R(RESOURCE_OLIVES) | R(RESOURCE_VINES) | R(RESOURCE_SAND) | R(RESOURCE_WOOL)
    },
    [IMPERIUM_TERRAIN_COAST] = {
        CLIMATE_CENTRAL, TR_IMPERIUM_TERRAIN_COAST,
        R(RESOURCE_WHEAT) | R(RESOURCE_VEGETABLES) | R(RESOURCE_FRUIT) | R(RESOURCE_FISH) | R(RESOURCE_CLAY) |
        R(RESOURCE_TIMBER) | R(RESOURCE_OLIVES) | R(RESOURCE_VINES) | R(RESOURCE_SAND) | R(RESOURCE_STONE) | R(RESOURCE_WOOL)
    },
    [IMPERIUM_TERRAIN_ISLAND] = {
        CLIMATE_CENTRAL, TR_IMPERIUM_TERRAIN_ISLAND,
        R(RESOURCE_VEGETABLES) | R(RESOURCE_FRUIT) | R(RESOURCE_FISH) | R(RESOURCE_CLAY) | R(RESOURCE_TIMBER) |
        R(RESOURCE_OLIVES) | R(RESOURCE_VINES) | R(RESOURCE_SAND) | R(RESOURCE_MARBLE) | R(RESOURCE_WOOL)
    },
    [IMPERIUM_TERRAIN_FOREST] = {
        CLIMATE_NORTHERN, TR_IMPERIUM_TERRAIN_FOREST,
        R(RESOURCE_WHEAT) | R(RESOURCE_VEGETABLES) | R(RESOURCE_FRUIT) | R(RESOURCE_MEAT) | R(RESOURCE_FISH) |
        R(RESOURCE_CLAY) | R(RESOURCE_TIMBER) | R(RESOURCE_IRON) | R(RESOURCE_STONE)
    },
    [IMPERIUM_TERRAIN_MOUNTAIN] = {
        CLIMATE_NORTHERN, TR_IMPERIUM_TERRAIN_MOUNTAIN,
        R(RESOURCE_VEGETABLES) | R(RESOURCE_MEAT) | R(RESOURCE_TIMBER) | R(RESOURCE_IRON) | R(RESOURCE_MARBLE) |
        R(RESOURCE_GOLD) | R(RESOURCE_STONE) | R(RESOURCE_WOOL)
    },
    [IMPERIUM_TERRAIN_DESERT] = {
        CLIMATE_DESERT, TR_IMPERIUM_TERRAIN_DESERT,
        R(RESOURCE_WHEAT) | R(RESOURCE_FRUIT) | R(RESOURCE_OLIVES) | R(RESOURCE_CLAY) | R(RESOURCE_GOLD) |
        R(RESOURCE_SAND) | R(RESOURCE_STONE)
    },
    [IMPERIUM_TERRAIN_STEPPE] = {
        CLIMATE_CENTRAL, TR_IMPERIUM_TERRAIN_STEPPE,
        R(RESOURCE_WHEAT) | R(RESOURCE_VEGETABLES) | R(RESOURCE_MEAT) | R(RESOURCE_CLAY) | R(RESOURCE_TIMBER) |
        R(RESOURCE_SAND) | R(RESOURCE_STONE) | R(RESOURCE_IRON) | R(RESOURCE_WOOL)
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
    if (resource <= RESOURCE_NONE || (resource > RESOURCE_STONE && resource != RESOURCE_WOOL)) {
        return 0;
    }
    return (get_info(type)->resources & R(resource)) != 0;
}

static const terrain_effects *get_effects(imperium_terrain_type type)
{
    if (type < 0 || type >= IMPERIUM_TERRAIN_MAX) {
        type = IMPERIUM_TERRAIN_PLAIN;
    }
    return &EFFECTS[type];
}

int imperium_terrain_production_bonus(imperium_terrain_type type, resource_type resource)
{
    const terrain_effects *effects = get_effects(type);
    for (int i = 0; i < MAX_BONUSES; i++) {
        if (effects->bonuses[i].percent && effects->bonuses[i].resource == resource) {
            return effects->bonuses[i].percent;
        }
    }
    return 0;
}

int imperium_terrain_attack_size_bonus(imperium_terrain_type type)
{
    return get_effects(type)->attack_size_bonus;
}

int imperium_terrain_attack_interval_bonus(imperium_terrain_type type)
{
    return get_effects(type)->attack_interval_bonus;
}

translation_key imperium_terrain_description(imperium_terrain_type type)
{
    return get_effects(type)->description;
}

void imperium_terrain_set_current(imperium_terrain_type type)
{
    unsigned int id = scenario_custom_variable_get_id_by_name(TERRAIN_VARIABLE);
    if (!id) {
        id = scenario_custom_variable_create(TERRAIN_VARIABLE, 0);
    }
    if (id) {
        // stored as type + 1 so that 0 means "no generated map"
        scenario_custom_variable_set_value(id, type + 1);
    }
}

int imperium_terrain_get_current(void)
{
    unsigned int id = scenario_custom_variable_get_id_by_name(TERRAIN_VARIABLE);
    int value = id ? scenario_custom_variable_get_value(id) : 0;
    return value > 0 && value <= IMPERIUM_TERRAIN_MAX ? value - 1 : -1;
}

int imperium_terrain_current_production_bonus(resource_type resource)
{
    int terrain = imperium_terrain_get_current();
    return terrain >= 0 ? imperium_terrain_production_bonus(terrain, resource) : 0;
}
