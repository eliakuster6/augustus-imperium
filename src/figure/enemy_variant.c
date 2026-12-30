#include "enemy_variant.h"

#define NUM_NATIONS 11

static const struct {
    figure_type variant;
    figure_type look_alike;
} NATIONS[NUM_NATIONS] = {
    {FIGURE_ENEMY_SHIELD_WALL, FIGURE_ENEMY49_FAST_SWORD}, // barbarian
    {FIGURE_ENEMY_SLINGER, FIGURE_ENEMY51_SPEAR}, // numidian
    {FIGURE_ENEMY_SHIELD_WALL, FIGURE_ENEMY50_SWORD}, // gaul
    {FIGURE_ENEMY_SHIELD_WALL, FIGURE_ENEMY50_SWORD}, // celt
    {FIGURE_ENEMY_CATAPHRACT, FIGURE_ENEMY52_MOUNTED_ARCHER}, // goth
    {FIGURE_ENEMY_SLINGER, FIGURE_ENEMY43_SPEAR}, // pergamum
    {FIGURE_ENEMY_SLINGER, FIGURE_ENEMY43_SPEAR}, // seleucid
    {FIGURE_ENEMY_SHIELD_WALL, FIGURE_ENEMY45_SWORD}, // etruscan
    {FIGURE_ENEMY_SHIELD_WALL, FIGURE_ENEMY45_SWORD}, // greek
    {FIGURE_ENEMY_CATAPHRACT, FIGURE_ENEMY46_CAMEL}, // egyptian
    {FIGURE_ENEMY_SHIELD_WALL, FIGURE_ENEMY45_SWORD}, // carthaginian
};

int figure_enemy_is_variant(figure_type type)
{
    return type == FIGURE_ENEMY_SHIELD_WALL || type == FIGURE_ENEMY_CATAPHRACT || type == FIGURE_ENEMY_SLINGER;
}

figure_type figure_enemy_variant_for_nation(int enemy_type)
{
    if (enemy_type < 0 || enemy_type >= NUM_NATIONS) {
        return FIGURE_NONE;
    }
    return NATIONS[enemy_type].variant;
}

figure_type figure_enemy_variant_look_alike(figure_type type, int enemy_type)
{
    if (!figure_enemy_is_variant(type)) {
        return type;
    }
    if (enemy_type >= 0 && enemy_type < NUM_NATIONS && NATIONS[enemy_type].variant == type) {
        return NATIONS[enemy_type].look_alike;
    }
    // a variant outside its usual nation (e.g. placed by a scenario event): any nation-independent sprite
    return figure_enemy_variant_base(type);
}

figure_type figure_enemy_variant_base(figure_type type)
{
    switch (type) {
        case FIGURE_ENEMY_SHIELD_WALL:
            return FIGURE_ENEMY44_SWORD;
        case FIGURE_ENEMY_CATAPHRACT:
            return FIGURE_ENEMY52_MOUNTED_ARCHER;
        case FIGURE_ENEMY_SLINGER:
            return FIGURE_ENEMY43_SPEAR;
        default:
            return type;
    }
}

int figure_enemy_variant_speed(figure_type type, int base_speed)
{
    return type == FIGURE_ENEMY_SHIELD_WALL ? 1 : base_speed;
}
