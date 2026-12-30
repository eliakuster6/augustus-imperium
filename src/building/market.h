#ifndef BUILDING_MARKET_H
#define BUILDING_MARKET_H

#include "building/distribution.h"

#define MARKET_MAX_DISTANCE 40

/**
 * Imperium: how a market shares its stock among the houses in its area.
 */
typedef enum {
    MARKET_DISTRIBUTE_EVEN = 0, /**< every house gets the same share of what it is missing */
    MARKET_DISTRIBUTE_BY_LEVEL = 1, /**< the highest house level is filled first */
    MARKET_DISTRIBUTE_MAX
} market_distribution_mode;

int building_market_get_max_food_stock(building *market);
int building_market_get_max_goods_stock(building *market);

int building_market_get_needed_inventory(building *market, resource_storage_info info[RESOURCE_MAX]);
resource_type building_market_fetch_inventory(building *market, resource_storage_info data[RESOURCE_MAX]);

int building_market_get_storage_destination(building *market);

/**
 * Fills all markets with 2000 goods and food of each type
 * Used for cheats
 */
void building_market_fill_markets(void);

/**
 * Imperium: once a day, every staffed market hands its stock to the inhabited houses on its road network
 * within MARKET_MAX_DISTANCE tiles, up to each house's need.
 */
void building_market_distribute_to_houses(void);

market_distribution_mode building_market_get_distribution_mode(const building *market);

void building_market_toggle_distribution_mode(building *market);

/**
 * Imperium: number of houses a market supplies and how much of their need of the market's goods is covered.
 * @param houses output: inhabited houses in the market's area
 * @param percent output: percentage of the houses' need that is in stock (100 if they need nothing)
 */
void building_market_get_supply_info(building *market, int *houses, int *percent);

#endif // BUILDING_MARKET_H
