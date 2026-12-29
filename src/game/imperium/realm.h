#ifndef GAME_IMPERIUM_REALM_H
#define GAME_IMPERIUM_REALM_H

/**
 * Imperium: the realm of an Imperium campaign.
 *
 * A realm starts with Rome and grows with outposts. Every city is a saved game of its own,
 * the realm itself is described in a small XML file. All files of a realm live in
 * <savegame folder>/imperium/realm<id>/:
 *   realm.xml     cities, their terrain and status, the realm date
 *   city<id>.svx  saved game of every city
 * <savegame folder>/imperium/imperium.xml remembers the realm that was played last.
 *
 * A saved game belongs to a realm when it carries two hidden scenario variables (realm id and
 * city id). The save format itself does not change.
 */

#include "game/campaign/provinces.h"
#include "game/imperium/random_map.h"
#include "game/imperium/region.h"
#include "game/imperium/terrain_type.h"
#include "game/resource.h"

#include <stdint.h>

#define IMPERIUM_MAX_CITIES (1 + IMPERIUM_REGION_MAX)
#define IMPERIUM_NAME_MAX 64
#define IMPERIUM_OUTPOST_COST 2000
#define IMPERIUM_OUTPOST_SETTLERS 100

typedef enum {
    IMPERIUM_CITY_CAPITAL = 0,
    IMPERIUM_CITY_OUTPOST = 1,  /**< Founded, not pacified yet */
    IMPERIUM_CITY_PACIFIED = 2, /**< Outpost that may grow freely, or a conquered province */
    IMPERIUM_CITY_WAR_CAMP = 3  /**< Camp of a campaign against a great empire */
} imperium_city_status;

typedef enum {
    IMPERIUM_FOUND_OK = 0,
    IMPERIUM_FOUND_NOT_IN_REALM,
    IMPERIUM_FOUND_REGION_TAKEN,
    IMPERIUM_FOUND_NOT_FREE_LAND,
    IMPERIUM_FOUND_MAX_CITIES,
    IMPERIUM_FOUND_NO_MONEY,
    IMPERIUM_FOUND_NO_PEOPLE
} imperium_found_result;

typedef struct {
    int id;
    char name[IMPERIUM_NAME_MAX]; /**< UTF-8 */
    int region;                   /**< imperium_region, IMPERIUM_REGION_NONE for Rome */
    imperium_terrain_type terrain;
    imperium_map_size size;
    uint32_t seed;
    imperium_city_status status;
    int founded_year;
    int population;
    int soldiers;
    int production[RESOURCE_MAX]; /**< Average production per month, in hundredths of a cart load */
} imperium_city;

typedef struct {
    int id;
    char name[IMPERIUM_NAME_MAX]; /**< UTF-8 */
    int current_city;
    int year;
    int month;
    int num_cities;
    imperium_city cities[IMPERIUM_MAX_CITIES];
} imperium_realm;

/**
 * Whether there is a realm that can be continued.
 */
int imperium_realm_can_continue(void);

/**
 * Founds a new realm with Rome as its capital and starts playing Rome.
 * Afterwards the caller shows the city window.
 * @return 1 on success
 */
int imperium_realm_start_new(void);

/**
 * Loads the city that was played last in the realm that was played last.
 * Afterwards the caller shows the city window.
 * @return 1 on success
 */
int imperium_realm_continue(void);

/**
 * Whether the game that is currently played is a city of a realm.
 */
int imperium_realm_is_active(void);

/**
 * The realm of the game that is currently played, or 0.
 */
const imperium_realm *imperium_realm_get_current(void);

/**
 * Id of the city that is currently played, or 0 outside of a realm.
 */
int imperium_realm_current_city_id(void);

/**
 * The city that is currently played, or 0 outside of a realm.
 */
const imperium_city *imperium_realm_current_city(void);

/**
 * Whether an outpost can be founded in the region from the current city.
 */
imperium_found_result imperium_realm_can_found_outpost(imperium_region region);

/**
 * Founds an outpost in the region: the current city pays IMPERIUM_OUTPOST_COST denarii and sends
 * IMPERIUM_OUTPOST_SETTLERS settlers, is saved, and the new outpost is started.
 * Afterwards the caller shows the city window.
 * @return 1 on success. On failure the previous city is loaded again.
 */
int imperium_realm_found_outpost(imperium_region region);

/**
 * Starts a campaign into a province of a great empire (see game/imperium/war.h): the current city
 * pays IMPERIUM_WAR_COST denarii and sends IMPERIUM_WAR_SETTLERS settlers and is saved. Then the war
 * camp is founded, or, after a lost campaign, the outpost in the province becomes a war camp again.
 * Afterwards the caller shows the city window.
 * @return 1 on success. On failure the previous city is loaded again.
 */
int imperium_realm_start_war(imperium_region region);

/**
 * Saves the current city and loads another city of the realm.
 * Afterwards the caller shows the city window.
 * @return 1 on success
 */
int imperium_realm_switch_to_city(int city_id);

/**
 * Changes the status of the current city (e.g. when an outpost is pacified) and saves the realm file.
 */
void imperium_realm_set_current_city_status(imperium_city_status status);

/**
 * Writes the saved game of the current city and the realm file.
 * Does nothing when the current game is not part of a realm.
 * @return 1 on success
 */
int imperium_realm_save_current_city(void);

/**
 * Called after a saved game was loaded: a city of a realm catches up with the realm's date.
 */
void imperium_realm_on_game_loaded(void);

/**
 * Number of the realm's cities that are not played right now. They act as provinces of the
 * current city: they send tribute, goods and veterans and can be threatened by barbarians.
 */
int imperium_realm_province_count(void);

/**
 * The n-th city that is not played right now, as a province (scenario_id is the city id), or 0.
 */
const campaign_province *imperium_realm_province_get(int index);

/**
 * Grows (positive percent) or shrinks (negative percent) a city that is not played right now.
 * @param city_id City id (scenario_id of the province)
 */
void imperium_realm_change_province(int city_id, int percent);

/**
 * Called after the player saved the game anywhere: keeps the realm's own copy up to date.
 * @param filename File the game was saved to
 */
void imperium_realm_on_game_saved(const char *filename);

#endif // GAME_IMPERIUM_REALM_H
