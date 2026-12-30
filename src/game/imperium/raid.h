#ifndef GAME_IMPERIUM_RAID_H
#define GAME_IMPERIUM_RAID_H

// Imperium: small raids on Rome and pacified cities while they are played:
// raiders at random, mutinous praetorians when favor or mood is low.

/** Number of raiders: 4 + 1 per 1000 inhabitants, scaled by the terrain's attack size bonus, at most 10 */
int imperium_raid_raider_size(int population, int terrain_size_bonus_percent);

/** Number of mutinous praetorians: 6 + 1 per 2000 inhabitants, at most 12 */
int imperium_raid_praetorian_size(int population);

/** Whether favor or city sentiment is low enough for the praetorians to mutiny */
int imperium_raid_mutiny_wanted(int favor, int sentiment);

/** Months until the next raid, scaled by the terrain's attack interval bonus, at least 1 */
int imperium_raid_interval(int months, int terrain_interval_bonus_percent);

/** Loot for driving off the given number of raiders */
int imperium_raid_loot(int raiders);

/** Whether mutinous praetorians are in the city: Caesar's punitive army logic leaves them alone */
int imperium_raid_mutiny_active(void);

/** Monthly update, called from the game tick */
void imperium_raid_update_monthly(void);

#endif // GAME_IMPERIUM_RAID_H
