#ifndef FIGURETYPE_HERDER_H
#define FIGURETYPE_HERDER_H

/**
 * Imperium: herders tend the herds on the map, the way fishing boats work the fishing grounds.
 *
 * A herder's hut sends out one herder. The herder walks to the nearest herd, spends some time among the animals and
 * brings wool or meat back to the hut. The animals stay alive, and a tended herd slowly grows back to its full size.
 */

#include "building/building.h"
#include "figure/figure.h"
#include "game/resource.h"

/** What keeps the herder of a hut from going out, or where the herder is */
typedef enum {
    HERDER_STATUS_NONE = 0, /**< The hut has no herder yet */
    HERDER_STATUS_RESTING,
    HERDER_STATUS_STORE_FULL,
    HERDER_STATUS_NO_HERD,
    HERDER_STATUS_GOING_TO_HERD,
    HERDER_STATUS_TENDING,
    HERDER_STATUS_RETURNING
} herder_status;

/**
 * Whether herders can tend herds of this animal. Wolves are herds too, but nobody tends them.
 */
int figure_herder_can_tend(figure_type animal);

/**
 * Whether there is a herd on the map that herders can tend.
 */
int figure_herder_has_herds(void);

/**
 * Creates the herder of a hut. Returns the figure id.
 */
int figure_herder_create(building *hut, int x, int y);

/**
 * Takes one load out of the hut for a cart pusher, or returns RESOURCE_NONE when the hut is empty.
 */
resource_type figure_herder_take_load(building *hut);

/**
 * Puts the load back into the hut and takes the other kind of load the hut has.
 * @return The load the hut gives out now, the same one if there is no other
 */
resource_type figure_herder_swap_load(building *hut, resource_type resource);

herder_status figure_herder_get_status(const building *hut);

/**
 * The animal the herder of the hut tends at the moment, or FIGURE_NONE.
 */
figure_type figure_herder_get_animal(const building *hut);

/**
 * Average production per month of all huts for wool or meat, in hundredths of a cart load.
 */
int figure_herder_monthly_production(resource_type resource);

void figure_herder_action(figure *f);

#endif // FIGURETYPE_HERDER_H
