#ifndef WINDOW_IMPERIUM_REGIONS_H
#define WINDOW_IMPERIUM_REGIONS_H

#include "game/imperium/region.h"

/**
 * Imperium: choose the region where a new outpost is founded.
 */
void window_imperium_regions_show(void);

/**
 * Draws the advantages and disadvantages of a region and the resources it lacks.
 */
void window_imperium_regions_draw_description(imperium_region region, int x, int y, int width);

#endif // WINDOW_IMPERIUM_REGIONS_H
