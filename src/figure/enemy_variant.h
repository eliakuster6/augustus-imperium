#ifndef FIGURE_ENEMY_VARIANT_H
#define FIGURE_ENEMY_VARIANT_H

#include "figure/type.h"

// Imperium: shield wall warriors, cataphracts and slingers. They have their own combat values
// but borrow the sprites and the movement of an existing enemy type of their nation.

/**
 * Whether the type is one of the new enemy types
 */
int figure_enemy_is_variant(figure_type type);

/**
 * The new enemy type a nation sends in the third slot of its army, FIGURE_NONE if none
 * @param enemy_type enemy_type_t of the nation
 */
figure_type figure_enemy_variant_for_nation(int enemy_type);

/**
 * The existing type of the nation whose sprites the type uses. Other types are returned unchanged.
 */
figure_type figure_enemy_variant_look_alike(figure_type type, int enemy_type);

/**
 * The existing type that sounds and is named like the type, independent of the nation.
 * Other types are returned unchanged.
 */
figure_type figure_enemy_variant_base(figure_type type);

/**
 * Marching speed of an enemy whose action function uses base_speed: the shield wall is always slow
 */
int figure_enemy_variant_speed(figure_type type, int base_speed);

#endif // FIGURE_ENEMY_VARIANT_H
