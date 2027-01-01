#ifndef GAME_IMPERIUM_WAR_H
#define GAME_IMPERIUM_WAR_H

/**
 * Imperium: campaigns against the great empires (Persia, Egypt, Carthage, the Germanic league).
 *
 * A campaign founds a war camp in one of the empire's provinces: a new city on a random map of the
 * province's terrain. The empire attacks the camp in IMPERIUM_WAR_WAVES waves, every wave stronger than
 * the one before, the last one is its main army. A wave is repelled when no enemy is left in the camp.
 * - All waves repelled: the province is conquered. The camp becomes a pacified city of the realm,
 *   the legions bring IMPERIUM_WAR_LOOT denarii of loot and the next province of the empire can be
 *   attacked. After the last province the empire is defeated and Caesar's favor rises.
 * - Enemies in the camp for more than IMPERIUM_WAR_LOSE_MONTHS months in a row: the campaign is lost.
 *   The camp stays as an outpost that is not pacified; a new campaign can start from there.
 *
 * Only one campaign can run at a time. While it runs, the empire also raids the other cities of the
 * realm (see game/campaign/provinces.c). The state of a campaign lives in hidden scenario variables
 * of the camp, so it only advances while the camp is played.
 */

#include "game/imperium/region.h"

#define IMPERIUM_WAR_COST 5000
#define IMPERIUM_WAR_SETTLERS 200
#define IMPERIUM_WAR_WAVES 3
#define IMPERIUM_WAR_LOOT 3000
#define IMPERIUM_WAR_FAVOR 20
#define IMPERIUM_WAR_LOSE_MONTHS 6

typedef enum {
    IMPERIUM_WAR_PROVINCE_LOCKED = 0, /**< The previous province of the empire is not conquered yet */
    IMPERIUM_WAR_PROVINCE_OPEN,       /**< Can be attacked */
    IMPERIUM_WAR_PROVINCE_CAMP,       /**< A campaign is running there */
    IMPERIUM_WAR_PROVINCE_FAILED,     /**< A campaign was lost, the outpost remains */
    IMPERIUM_WAR_PROVINCE_CONQUERED
} imperium_war_province_status;

typedef enum {
    IMPERIUM_WAR_START_OK = 0,
    IMPERIUM_WAR_START_NOT_IN_REALM,
    IMPERIUM_WAR_START_NOT_AVAILABLE, /**< Locked, conquered or not an empire's province */
    IMPERIUM_WAR_START_CAMP_ACTIVE,
    IMPERIUM_WAR_START_NO_PACIFIED_CITY,
    IMPERIUM_WAR_START_MAX_CITIES,
    IMPERIUM_WAR_START_NO_MONEY,
    IMPERIUM_WAR_START_NO_PEOPLE
} imperium_war_start_result;

imperium_war_province_status imperium_war_province_status_get(imperium_region region);

/**
 * Whether the current city can start a campaign into the province.
 */
imperium_war_start_result imperium_war_can_start(imperium_region region);

/**
 * The empire the realm is at war with, or IMPERIUM_EMPIRE_NONE.
 */
int imperium_war_active_empire(void);

/**
 * Turns the current city into a war camp: the first wave comes after a while.
 */
void imperium_war_init(void);

/**
 * Called after a city was loaded: the realm file is the truth, the saved game follows it.
 * - The realm says war camp, the game has no campaign: a campaign was started from another city.
 * - The realm says pacified: the province was conquered (or the outpost pacified) in a later save.
 * - The realm says outpost: a lost campaign; it goes on only if no other campaign is running.
 */
void imperium_war_sync_with_realm(void);

/**
 * Whether the current city is a war camp with a running campaign.
 */
int imperium_war_is_active(void);

/**
 * Number of waves that have attacked so far.
 */
int imperium_war_waves_sent(void);

/**
 * Months until the next wave, or 0 while a wave is in the camp.
 */
int imperium_war_months_to_next_wave(void);

/**
 * Monthly update of a running campaign: waves, conquest and defeat.
 * @return 1 if the current city is a war camp with a running campaign
 */
int imperium_war_update_monthly(void);

/**
 * An enemy army leaves because there is nothing left to attack: the war camp is destroyed. This loses the
 * campaign, instead of counting as a repelled wave.
 */
void imperium_war_enemies_found_nothing(void);

#endif // GAME_IMPERIUM_WAR_H
