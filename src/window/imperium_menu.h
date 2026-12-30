#ifndef WINDOW_IMPERIUM_MENU_H
#define WINDOW_IMPERIUM_MENU_H

/**
 * Imperium: menu of the Imperium campaign (new realm, continue, load, shared realm, random map).
 */
void window_imperium_menu_show(void);

/**
 * Goes on with the realm that was played last: a realm of this computer starts its last city, a shared
 * realm shows its cities. Shows a message if that is not possible.
 */
void window_imperium_menu_play_last(void);

#endif // WINDOW_IMPERIUM_MENU_H
