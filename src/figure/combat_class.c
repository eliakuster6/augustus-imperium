#include "combat_class.h"

#include "figure/formation.h"

// Imperium: rows = attacker, columns = defender
static const int MELEE_MODIFIER[COMBAT_CLASS_MAX][COMBAT_CLASS_MAX] = {
    //               NONE FOOT SPEAR CAV RANGED LARGE
    [COMBAT_CLASS_NONE] =    {0, 0, 0, 0, 0, 0},
    [COMBAT_CLASS_FOOT] =    {0, 0, 3, 0, 0, 0},
    [COMBAT_CLASS_SPEAR] =   {0, 0, 0, 5, 0, 5},
    [COMBAT_CLASS_CAVALRY] = {0, 0, -4, 0, 5, 0},
    [COMBAT_CLASS_RANGED] =  {0, 0, 0, 0, 0, 0},
    [COMBAT_CLASS_LARGE] =   {0, 4, 0, 0, 0, 0},
};

combat_class combat_class_for(figure_type type, int specialization)
{
    if (type == FIGURE_FORT_LEGIONARY && specialization == LEGION_SPEC_TRIARII) {
        return COMBAT_CLASS_SPEAR;
    }
    switch (type) {
        case FIGURE_FORT_LEGIONARY:
        case FIGURE_FORT_INFANTRY:
        case FIGURE_ENEMY44_SWORD:
        case FIGURE_ENEMY45_SWORD:
        case FIGURE_ENEMY49_FAST_SWORD:
        case FIGURE_ENEMY50_SWORD:
        case FIGURE_ENEMY53_AXE:
        case FIGURE_ENEMY54_GLADIATOR:
        case FIGURE_ENEMY_CAESAR_LEGIONARY:
        case FIGURE_ENEMY_SHIELD_WALL:
            return COMBAT_CLASS_FOOT;
        case FIGURE_ENEMY43_SPEAR:
        case FIGURE_ENEMY51_SPEAR:
            return COMBAT_CLASS_SPEAR;
        case FIGURE_FORT_MOUNTED:
        case FIGURE_ENEMY_CAESAR_MOUNTED:
        case FIGURE_ENEMY52_MOUNTED_ARCHER:
        case FIGURE_ENEMY_CATAPHRACT:
            return COMBAT_CLASS_CAVALRY;
        case FIGURE_FORT_JAVELIN:
        case FIGURE_FORT_ARCHER:
        case FIGURE_TOWER_SENTRY:
        case FIGURE_ENEMY_CAESAR_JAVELIN:
        case FIGURE_ENEMY_SLINGER:
            return COMBAT_CLASS_RANGED;
        case FIGURE_ENEMY46_CAMEL:
        case FIGURE_ENEMY47_ELEPHANT:
        case FIGURE_ENEMY48_CHARIOT:
            return COMBAT_CLASS_LARGE;
        default:
            return COMBAT_CLASS_NONE;
    }
}

static int valid_class(combat_class c)
{
    return c > COMBAT_CLASS_NONE && c < COMBAT_CLASS_MAX;
}

int combat_class_melee_modifier(combat_class attacker, combat_class defender)
{
    if (!valid_class(attacker) || !valid_class(defender)) {
        return 0;
    }
    return MELEE_MODIFIER[attacker][defender];
}

static int is_line(int layout)
{
    return layout == FORMATION_SINGLE_LINE_1 || layout == FORMATION_SINGLE_LINE_2 ||
        layout == FORMATION_DOUBLE_LINE_1 || layout == FORMATION_DOUBLE_LINE_2;
}

static int is_double_line(int layout)
{
    return layout == FORMATION_DOUBLE_LINE_1 || layout == FORMATION_DOUBLE_LINE_2;
}

static int is_charging_class(combat_class c)
{
    return c == COMBAT_CLASS_CAVALRY || c == COMBAT_CLASS_LARGE;
}

int combat_class_formation_attack_modifier(int is_legion, int layout, int is_halted,
    combat_class defender, int defender_low_morale)
{
    if (!is_legion) {
        return 0;
    }
    if (layout == FORMATION_MOP_UP) {
        return defender_low_morale ? 3 : 0;
    }
    if (!is_halted) {
        return 0;
    }
    // the in-game tortoise is FORMATION_COLUMN (FORMATION_TORTOISE is never selectable for legionaries)
    if (layout == FORMATION_COLUMN) {
        return -3;
    }
    if (is_line(layout) && defender == COMBAT_CLASS_FOOT) {
        return 2;
    }
    return 0;
}

int combat_class_formation_defense_modifier(int is_legion, int layout, int is_halted,
    combat_class attacker, int from_flank)
{
    if (!is_legion) {
        return 0;
    }
    if (layout == FORMATION_MOP_UP) {
        return -2;
    }
    if (!is_halted || !is_line(layout)) {
        return 0;
    }
    if (attacker == COMBAT_CLASS_FOOT) {
        return 2;
    }
    if (is_charging_class(attacker)) {
        if (is_double_line(layout)) {
            return 3;
        }
        return from_flank ? -3 : 0;
    }
    return 0;
}

int combat_class_missile_modifier(combat_class target, int target_is_legion, int target_layout, int target_halted)
{
    (void) target_is_legion;
    (void) target_layout;
    (void) target_halted;
    if (target == COMBAT_CLASS_FOOT) {
        return 2;
    }
    if (target == COMBAT_CLASS_LARGE) {
        return 3;
    }
    return 0;
}

int combat_class_missile_protected(int target_is_legionary, int layout, int is_halted)
{
    return target_is_legionary && is_halted && layout == FORMATION_COLUMN;
}

int combat_class_specialization_available(figure_type legion_type)
{
    switch (legion_type) {
        case FIGURE_FORT_LEGIONARY:
            return LEGION_SPEC_TRIARII;
        case FIGURE_FORT_JAVELIN:
            return LEGION_SPEC_SLINGERS;
        default:
            return LEGION_SPEC_NONE;
    }
}

int combat_class_specialization_attack_modifier(int specialization)
{
    return specialization == LEGION_SPEC_SLINGERS ? -2 : 0;
}

int combat_class_specialization_missile_modifier(int specialization)
{
    return specialization == LEGION_SPEC_SLINGERS ? 2 : 0;
}

int combat_class_specialization_missile_range(int specialization, int range)
{
    return specialization == LEGION_SPEC_SLINGERS ? 8 : range;
}

translation_key combat_class_text(combat_class c)
{
    if (!valid_class(c)) {
        return 0;
    }
    return TR_IMPERIUM_CLASS_FOOT + c - COMBAT_CLASS_FOOT;
}

translation_key combat_class_formation_text(int layout)
{
    switch (layout) {
        case FORMATION_SINGLE_LINE_1:
        case FORMATION_SINGLE_LINE_2:
            return TR_IMPERIUM_FORMATION_LINE;
        case FORMATION_DOUBLE_LINE_1:
        case FORMATION_DOUBLE_LINE_2:
            return TR_IMPERIUM_FORMATION_DOUBLE_LINE;
        case FORMATION_COLUMN:
            return TR_IMPERIUM_FORMATION_TORTOISE;
        case FORMATION_MOP_UP:
            return TR_IMPERIUM_FORMATION_MOP_UP;
        default:
            return 0;
    }
}
