#ifndef WINDOW_IMPERIUM_SHARED_H
#define WINDOW_IMPERIUM_SHARED_H

#include "game/imperium/realm.h"
#include "translation/translation.h"

/**
 * Imperium: the cities of a shared realm and who plays them. A free city can be played from here.
 * The realm must have been opened with imperium_realm_open_shared() or imperium_realm_open_last_shared().
 */
void window_imperium_shared_show(void);

/**
 * Shown when another player took the city we played: back to the main menu with a message.
 */
void window_imperium_shared_city_lost_show(void);

/**
 * Shows a delivery or message from another player over the city.
 */
void window_imperium_shared_notice_show(const imperium_notice *notice);

/**
 * Asks for the name of the player if it was never entered, then calls the function.
 */
void window_imperium_shared_with_player_name(void (*then)(void));

/**
 * Lets the player choose a folder for a shared realm.
 * @param title_key Title of the folder dialog
 * @return The folder, or 0 if none was chosen. Shows a message if folders cannot be chosen on this system.
 */
const char *window_imperium_shared_select_folder(translation_key title_key);

#endif // WINDOW_IMPERIUM_SHARED_H
