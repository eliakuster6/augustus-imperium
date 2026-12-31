#ifndef GAME_IMPERIUM_EMPIRE_MAP_H
#define GAME_IMPERIUM_EMPIRE_MAP_H

/**
 * Imperium: the empire map of a city of a realm shows the realm itself.
 *
 * Every Imperium city starts with the standard empire of Caesar III. That empire is turned into a custom empire,
 * so it is saved with the city and can be changed:
 * - the city that is played sits in its own region (Rome in Italy) and carries its name
 * - the Roman cities of the standard empire are removed: the realm has not won them
 * - every other city of the realm is a trade partner: its route is open and free, it sells what it produces
 *   and buys every other good
 * The foreign trade cities of the standard empire stay. Trade in a realm has no yearly limits.
 */

/**
 * Makes the empire map of the current city match its realm. Does nothing outside of a realm.
 * Safe to call any number of times: it is called whenever a city is started or loaded and once a month.
 */
void imperium_empire_map_sync(void);

/**
 * A trader of an empire city bought a load in the current city. When the empire city stands for another city of
 * the realm, the load is on its way there (see imperium_realm_record_export()).
 */
void imperium_empire_map_goods_exported(int empire_city_id, int resource);

/**
 * Whether trade routes have no yearly limits: in every city of a realm.
 */
int imperium_empire_map_trade_is_unlimited(void);

#endif // GAME_IMPERIUM_EMPIRE_MAP_H
