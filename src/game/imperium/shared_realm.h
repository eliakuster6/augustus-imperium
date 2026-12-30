#ifndef GAME_IMPERIUM_SHARED_REALM_H
#define GAME_IMPERIUM_SHARED_REALM_H

/**
 * Imperium: files of a realm that several players share through a cloud folder (Dropbox, Google Drive,
 * OneDrive...). The game never talks to the network, the cloud service copies the files.
 *
 * Cloud services make conflict copies when two computers change the same file, so every file has exactly
 * one writer:
 *   realm.xml                     name and version of the realm, written once when the realm is shared
 *   cities/city<id>.xml           what the realm knows about a city, written by the player holding its lock
 *   cities/city<id>.svx           saved game of a city, written by the player holding its lock
 *   locks/city<id>.<player>.lock  lock of a city, written by that player only
 *   inbox/city<id>/<time>-<player>-<n>.txt  what other players sent to a city (crises, deliveries,
 *                                 soldiers), removed by the player who opens the city next
 *   inbox/player-<name>/...       messages to a player, removed by that player
 *
 * A player holds the lock of the city they play. Nobody else can open that city. The lock carries a
 * heartbeat. A lock whose heartbeat did not change for IMPERIUM_SHARED_LOCK_STALE_SECONDS, as seen from this
 * computer, or whose time lies far in the past, is orphaned (the game crashed or the computer went offline)
 * and no longer blocks the city. If two players took the same lock at almost the same moment, the older
 * lock wins and the other player has to leave the city.
 *
 * Files are written to a temporary file first and then renamed, so the cloud service never copies half a file.
 */

#include <stddef.h>
#include <stdint.h>

#define IMPERIUM_PLAYER_NAME_MAX 32
#define IMPERIUM_SHARED_HEARTBEAT_SECONDS 60
#define IMPERIUM_SHARED_LOCK_STALE_SECONDS 300

typedef struct {
    char player[IMPERIUM_PLAYER_NAME_MAX]; /**< UTF-8 name as the player typed it */
    long long acquired;                    /**< Seconds since 1970 on the computer of the player */
    unsigned int beat;
} imperium_shared_lock;

typedef enum {
    IMPERIUM_SHARED_LOCK_OK = 0,   /**< We hold the lock */
    IMPERIUM_SHARED_LOCK_TAKEN,    /**< Somebody else plays the city */
    IMPERIUM_SHARED_LOCK_ERROR     /**< The lock file could not be written */
} imperium_shared_lock_result;

/**
 * Builds a path inside the shared folder.
 * @param folder Shared folder, ending with a slash
 * @param file Relative path inside the folder
 * @return Static buffer with the path
 */
const char *imperium_shared_path(const char *folder, const char *file);

/**
 * Makes sure the sub folders of the shared folder exist.
 */
int imperium_shared_create_folders(const char *folder);

/**
 * Writes a file through a temporary file and a rename.
 */
int imperium_shared_write_file(const char *path, const uint8_t *data, size_t length);

/**
 * Moves a file that was written next to its destination into place.
 */
int imperium_shared_replace_file(const char *tmp_path, const char *path);

/**
 * Whether a file exists (absolute path).
 */
int imperium_shared_file_exists(const char *path);

/**
 * Turns a player name into a part of a file name: letters, digits, '-' and '_' only.
 */
void imperium_shared_player_file_name(const char *player, char *dst, size_t dst_size);

/**
 * Calls the callback for every city id that has a city<id>.xml in the shared folder.
 */
void imperium_shared_list_cities(const char *folder, void (*callback)(int city_id));

/**
 * The player that plays the city right now, other than us.
 * @param lock Filled with the lock of that player if there is one
 * @return 1 if another player holds a lock that is not orphaned
 */
int imperium_shared_city_played_by_other(const char *folder, int city_id, const char *player,
    imperium_shared_lock *lock);

/**
 * Takes the lock of a city for the player.
 */
imperium_shared_lock_result imperium_shared_lock_acquire(const char *folder, int city_id, const char *player);

/**
 * Renews the heartbeat of our lock, at most every IMPERIUM_SHARED_HEARTBEAT_SECONDS.
 * @return 0 if another player took the city with an older lock: we have to leave
 */
int imperium_shared_lock_keep(const char *folder, int city_id, const char *player);

/**
 * Removes our lock of a city.
 */
void imperium_shared_lock_release(const char *folder, int city_id, const char *player);

/**
 * Removes the locks of all other players from a city, when the player is sure they are gone.
 */
void imperium_shared_lock_break(const char *folder, int city_id, const char *player);

/**
 * Number of different players that hold a lock that is not orphaned, including us.
 */
int imperium_shared_count_players(const char *folder);

/**
 * Name of the inbox of a city.
 */
const char *imperium_shared_city_box(int city_id);

/**
 * Name of the inbox of a player.
 */
const char *imperium_shared_player_box(const char *player);

/**
 * Puts an entry into an inbox. The entry is a short text of key=value lines.
 * @param box imperium_shared_city_box() or imperium_shared_player_box()
 * @param player The player who sends it
 * @return 1 on success
 */
int imperium_shared_inbox_put(const char *folder, const char *box, const char *player, const char *text);

/**
 * Calls the callback for every entry in an inbox, oldest first.
 * @param callback Gets the path of the entry and its text
 */
void imperium_shared_inbox_read(const char *folder, const char *box, void (*callback)(const char *path, const char *text));

/**
 * Removes an entry from an inbox.
 */
void imperium_shared_inbox_remove(const char *path);

/**
 * Reads an integer value from the text of an inbox entry.
 * @return The value, or default_value if the key is missing
 */
int imperium_shared_entry_int(const char *text, const char *key, int default_value);

/**
 * Reads a text value from the text of an inbox entry into dst.
 * @return 1 if the key exists
 */
int imperium_shared_entry_text(const char *text, const char *key, char *dst, size_t dst_size);

#endif // GAME_IMPERIUM_SHARED_REALM_H
