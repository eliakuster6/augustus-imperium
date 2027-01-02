#ifndef FIGURETYPE_ANIMAL_H
#define FIGURETYPE_ANIMAL_H

#include "figure/figure.h"

void figure_create_fishing_points(void);

void figure_create_herds(void);

void figure_seagulls_action(figure *f);

void figure_sheep_action(figure *f);

void figure_wolf_action(figure *f);

void figure_zebra_action(figure *f);

/**
 * Imperium: cattle, deer and wild boar.
 */
void figure_herd_animal_action(figure *f);

/**
 * Imperium: herds that the terrain of a generated map has and that are missing in a saved game from before there were
 * herders. They appear on free land that can be reached from the entry point.
 */
void figure_create_missing_herds(void);

void figure_hippodrome_horse_action(figure *f);

void figure_hippodrome_horse_reroute(void);

void figure_animal_try_nudge_at(int building_center_tile_grid_offset, int animal_tile_offset, int building_size);

#endif // FIGURETYPE_ANIMAL_H
