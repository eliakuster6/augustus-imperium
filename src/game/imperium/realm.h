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
 *
 * A realm can be shared with other players through a cloud folder (see game/imperium/shared_realm.h).
 * Then every city has a file of its own in that folder, the player who plays a city holds its lock and
 * the others cannot open it until the player leaves. <savegame folder>/imperium/shared.txt remembers the
 * shared realms of this computer and the name of the player.
 */

#include "game/campaign/provinces.h"
#include "game/imperium/random_map.h"
#include "game/imperium/region.h"
#include "game/imperium/shared_realm.h"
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
    int year;                     /**< Shared realm: date the city has reached */
    int month;
    char played_by[IMPERIUM_PLAYER_NAME_MAX]; /**< Shared realm: another player who plays the city right now */
    char last_player[IMPERIUM_PLAYER_NAME_MAX]; /**< Shared realm: the player who saved the city last */
} imperium_city;

typedef struct {
    int id;
    char name[IMPERIUM_NAME_MAX]; /**< UTF-8 */
    int current_city;
    int year;
    int month;
    int num_cities;
    imperium_city cities[IMPERIUM_MAX_CITIES];
    int shared;                   /**< Whether the realm lives in a shared folder */
} imperium_realm;

typedef enum {
    IMPERIUM_SWITCH_FAILED = 0,
    IMPERIUM_SWITCH_OK = 1,
    IMPERIUM_SWITCH_TAKEN = 2     /**< Another player plays the city */
} imperium_switch_result;

typedef enum {
    IMPERIUM_SHARE_OK = 0,
    IMPERIUM_SHARE_NOT_POSSIBLE,  /**< No local realm is played */
    IMPERIUM_SHARE_FOLDER_IN_USE, /**< The folder already holds a realm */
    IMPERIUM_SHARE_FAILED
} imperium_share_result;

typedef enum {
    IMPERIUM_OPEN_OK = 0,
    IMPERIUM_OPEN_OTHER_VERSION,  /**< Opened, but the realm was shared with another version of the game */
    IMPERIUM_OPEN_NO_REALM,
    IMPERIUM_OPEN_SEVERAL_REALMS  /**< The chosen folder holds several realms in folders of their own */
} imperium_open_result;

#define IMPERIUM_MAX_LISTED_REALMS 64

/** What the list of realms shows about a realm. */
typedef struct {
    int id;
    char name[IMPERIUM_NAME_MAX]; /**< UTF-8 */
    int shared;
    int reachable;                /**< Shared realm: its folder could be read */
    int num_cities;
    int year;
    int month;
    int last_played;              /**< Whether this realm was played last */
} imperium_realm_summary;

#define IMPERIUM_SHIPMENT_GOODS 3
#define IMPERIUM_MESSAGE_MAX 200
#define IMPERIUM_NOTICE_TEXT_MAX 512

/** What one city of a shared realm sends to another. */
typedef struct {
    int money;
    int resource[IMPERIUM_SHIPMENT_GOODS];
    int loads[IMPERIUM_SHIPMENT_GOODS];
    int soldiers;
} imperium_shipment;

typedef enum {
    IMPERIUM_NOTICE_DELIVERY = 0, /**< A delivery of another player arrived */
    IMPERIUM_NOTICE_MESSAGE       /**< Another player sent a message */
} imperium_notice_type;

typedef struct {
    imperium_notice_type type;
    char from[IMPERIUM_PLAYER_NAME_MAX];  /**< UTF-8 */
    char from_city[IMPERIUM_NAME_MAX];    /**< UTF-8 */
    char text[IMPERIUM_NOTICE_TEXT_MAX];  /**< UTF-8: the message, or what arrived */
} imperium_notice;

typedef enum {
    IMPERIUM_UPDATE_NONE = 0,
    IMPERIUM_UPDATE_CITY_LOST     /**< Another player took the city we played: leave it */
} imperium_update_result;

/**
 * Whether there is a realm that can be continued.
 */
int imperium_realm_can_continue(void);

/**
 * Founds a new realm with Rome as its capital and starts playing Rome.
 * Afterwards the caller shows the city window.
 * @param name_utf8 Name of the realm, or 0 for the default name
 * @return 1 on success
 */
int imperium_realm_start_new(const char *name_utf8);

/**
 * Lists the realms of this computer and the shared realms it has opened, the realm played last first.
 * @return The number of realms in the list
 */
int imperium_realm_list(imperium_realm_summary *list, int max_realms);

/**
 * Gives a realm of this computer or a shared realm a new name.
 * @return 1 on success, 0 if the realm cannot be read or written (e.g. its shared folder is not reachable)
 */
int imperium_realm_rename(int realm_id, const char *name_utf8);

/**
 * Deletes a realm of this computer with all its cities. A shared realm is only removed from the list of this
 * computer: its shared folder stays, because the other players still play it. It can be opened again.
 * @return 1 on success
 */
int imperium_realm_delete(int realm_id);

/**
 * Makes a realm the one played last, so that continuing goes on with it.
 */
void imperium_realm_select(int realm_id);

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
 */
imperium_switch_result imperium_realm_switch_to_city(int city_id);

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
 * Whether a city that is not played right now can be hit by a crisis: in a shared realm, nobody else plays it.
 * @param city_id City id (scenario_id of the province)
 */
int imperium_realm_province_is_free(int city_id);

/**
 * By how much the deliveries of the provinces are divided: in a shared realm every player who plays right now
 * gets the same part. 1 outside of a shared realm.
 */
int imperium_realm_delivery_share(void);

/**
 * Remembers goods that a trader of another city of the realm bought in the current city. They arrive in that
 * city once the current city is saved: right away when it is played elsewhere in a shared realm, otherwise when
 * it is loaded next. Goods sold after the last save are forgotten when a game is loaded.
 */
void imperium_realm_record_export(int city_id, resource_type resource, int loads);

/**
 * Called after the player saved the game anywhere: keeps the realm's own copy up to date.
 * @param filename File the game was saved to
 */
void imperium_realm_on_game_saved(const char *filename);

// --- shared realms ---

/**
 * Name of the player on this computer (UTF-8), empty if it was never entered.
 */
const char *imperium_realm_player_name(void);

/**
 * Remembers the name of the player on this computer.
 */
void imperium_realm_set_player_name(const char *name_utf8);

/**
 * Whether the realm that was played last is shared.
 */
int imperium_realm_last_is_shared(void);

/**
 * Copies the realm of the current city into a shared folder. From then on the shared copy is played.
 * An empty folder holds the realm itself, any other folder gets a new folder named after the realm.
 */
imperium_share_result imperium_realm_share(const char *folder);

/**
 * Opens the shared realm in the folder, without playing a city yet. The folder may also be the one above
 * the realm, or a folder inside it.
 */
imperium_open_result imperium_realm_open_shared(const char *folder);

/**
 * Opens the shared realm that was played last, without playing a city yet.
 * @return 1 on success
 */
int imperium_realm_open_last_shared(void);

/**
 * The folder of the shared realm in memory (UTF-8, ends with a slash), or an empty text.
 */
const char *imperium_realm_shared_folder(void);

/**
 * The shared realm that was opened, also when none of its cities is played.
 * The cities are read again from the folder with imperium_realm_refresh().
 */
const imperium_realm *imperium_realm_get_shared(void);

/**
 * Reads the cities of the shared realm and who plays them again from the folder.
 */
void imperium_realm_refresh(void);

/**
 * Plays a city of the opened shared realm: takes its lock and loads it.
 * Afterwards the caller shows the city window.
 */
imperium_switch_result imperium_realm_play_shared_city(int city_id);

/**
 * Removes the locks of other players from a city, when they are surely gone.
 */
void imperium_realm_break_lock(int city_id);

/**
 * The player who took the city we played, after IMPERIUM_UPDATE_CITY_LOST.
 */
const char *imperium_realm_lost_to(void);

/**
 * Called every frame: keeps the lock of the city alive and saves it when a month has passed.
 */
imperium_update_result imperium_realm_update(void);

/**
 * Sends a delivery from the current city to another city of the shared realm. Money and goods leave the
 * city at once, the other city gets them when it is played next. The current city is saved right away.
 * @return 1 on success
 */
int imperium_realm_send_shipment(int city_id, const imperium_shipment *shipment);

/**
 * Soldiers of the current city that can be sent away: those of legions that are not in a distant battle.
 */
int imperium_realm_available_soldiers(void);

/**
 * Sends a message to another player of the shared realm.
 * @return 1 on success
 */
int imperium_realm_send_message(const char *player, const char *text_utf8);

/**
 * The other players of the shared realm: those who play or saved one of its cities.
 * @return Number of names written
 */
int imperium_realm_other_players(char names[][IMPERIUM_PLAYER_NAME_MAX], int max_names);

/**
 * Takes the oldest notice (delivery or message) that arrived for the current city or player.
 * @return 1 if there was one
 */
int imperium_realm_take_notice(imperium_notice *notice);

/**
 * Called once a month: a city of a shared realm is saved, so the others can go on from there.
 */
void imperium_realm_update_monthly(void);

/**
 * Called before the current game ends (main menu, quitting, loading another game): a city of a shared
 * realm is saved and its lock is released.
 */
void imperium_realm_leave_city(void);

#endif // GAME_IMPERIUM_REALM_H
