#ifndef FIGURE_COMBAT_CLASS_H
#define FIGURE_COMBAT_CLASS_H

#include "figure/type.h"
#include "translation/translation.h"

// Imperium: combat classes give every soldier strengths and weaknesses against the others,
// and formations of the own legions change how well they fight against each class.

typedef enum {
    COMBAT_CLASS_NONE = 0,
    COMBAT_CLASS_FOOT,
    COMBAT_CLASS_SPEAR,
    COMBAT_CLASS_CAVALRY,
    COMBAT_CLASS_RANGED,
    COMBAT_CLASS_LARGE,
    COMBAT_CLASS_MAX
} combat_class;

/**
 * Class of a figure type
 * @param type Figure type
 * @param specialization Legion specialization of the figure's formation (0 = none), 0 for enemies
 */
combat_class combat_class_for(figure_type type, int specialization);

/**
 * Melee attack bonus (or malus) of an attacker class against a defender class
 */
int combat_class_melee_modifier(combat_class attacker, combat_class defender);

/**
 * Attack modifier from the formation of the attacker. Only own legions get one.
 */
int combat_class_formation_attack_modifier(int is_legion, int layout, int is_halted,
    combat_class defender, int defender_low_morale);

/**
 * Defense modifier from the formation of the defender. Only own legions get one.
 * @param from_flank 1 if the attacker does not hit the front of the formation
 */
int combat_class_formation_defense_modifier(int is_legion, int layout, int is_halted,
    combat_class attacker, int from_flank);

/**
 * Extra missile damage against a target class
 */
int combat_class_missile_modifier(combat_class target, int target_is_legion, int target_layout, int target_halted);

/**
 * Whether a closed formation lets missiles do almost no damage
 * @param target_is_legionary 1 if the target is a legionary of the side the missile is aimed at
 */
int combat_class_missile_protected(int target_is_legionary, int layout, int is_halted);

/**
 * The specialization (legion_specialization) a legion of the given type can train for, LEGION_SPEC_NONE if none
 */
int combat_class_specialization_available(figure_type legion_type);

/**
 * Melee attack modifier of a specialized legion
 */
int combat_class_specialization_attack_modifier(int specialization);

/**
 * Extra missile damage of a specialized legion
 */
int combat_class_specialization_missile_modifier(int specialization);

/**
 * Missile range of a specialized legion
 * @param range The range of the unspecialized legion
 */
int combat_class_specialization_missile_range(int specialization, int range);

/**
 * One line with the strengths and weaknesses of a class, 0 if none
 */
translation_key combat_class_text(combat_class c);

/**
 * One line with what a formation of the own legions is good and bad against, 0 if none
 */
translation_key combat_class_formation_text(int layout);

#endif // FIGURE_COMBAT_CLASS_H
