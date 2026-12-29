#ifndef GAME_IMPERIUM_OUTPOST_H
#define GAME_IMPERIUM_OUTPOST_H

/**
 * Imperium: outposts that are not pacified yet.
 *
 * A new outpost lies in hostile land. Until it is pacified:
 * - barbarians attack about once a year, a little stronger every time,
 * - the population cannot grow beyond IMPERIUM_OUTPOST_POPULATION_CAP,
 * - large buildings (colosseum, hippodrome, large and grand temples, palace, senate...) are locked.
 *
 * The outpost is pacified once it has a fort and was not plundered for
 * IMPERIUM_OUTPOST_PEACE_MONTHS months. It counts as plundered when enemies stay in the city for more
 * than IMPERIUM_OUTPOST_PLUNDER_MONTHS months in a row. Repelled attacks do not stop the pacification.
 *
 * The state lives in hidden scenario variables, so it is saved with the game.
 */

#define IMPERIUM_OUTPOST_POPULATION_CAP 800
#define IMPERIUM_OUTPOST_PEACE_MONTHS 36
#define IMPERIUM_OUTPOST_PLUNDER_MONTHS 3

/**
 * Turns the current city into an outpost that is not pacified yet.
 */
void imperium_outpost_init(void);

/**
 * Whether the current city is an outpost that is not pacified yet.
 */
int imperium_outpost_is_unpacified(void);

/**
 * Months the outpost has been without plunder, towards IMPERIUM_OUTPOST_PEACE_MONTHS.
 */
int imperium_outpost_peace_months(void);

/**
 * Whether the outpost has at least one fort.
 */
int imperium_outpost_has_fort(void);

/**
 * Limits the population cap while the current city is an outpost that is not pacified yet.
 * @param cap Population cap without the outpost
 * @return Population cap
 */
int imperium_outpost_population_cap(int cap);

/**
 * Pacifies the current city: unlocks the large buildings, ends the attacks and marks it as pacified
 * in the realm.
 * @param post_message Whether to tell the player
 */
void imperium_outpost_pacify(int post_message);

/**
 * Monthly update: attacks, plunder and pacification, or the waves of a campaign in a war camp.
 */
void imperium_outpost_update_monthly(void);

#endif // GAME_IMPERIUM_OUTPOST_H
