#include "raid.h"

#define RAIDER_BASE 4
#define RAIDER_PER_INHABITANTS 1000
#define RAIDER_MAX 10
#define PRAETORIAN_BASE 6
#define PRAETORIAN_PER_INHABITANTS 2000
#define PRAETORIAN_MAX 12
#define MUTINY_THRESHOLD 30
#define LOOT_PER_RAIDER 50

int imperium_raid_raider_size(int population, int terrain_size_bonus_percent)
{
    int size = RAIDER_BASE + population / RAIDER_PER_INHABITANTS;
    size = size * (100 + terrain_size_bonus_percent) / 100;
    if (size > RAIDER_MAX) {
        size = RAIDER_MAX;
    }
    return size < 1 ? 1 : size;
}

int imperium_raid_praetorian_size(int population)
{
    int size = PRAETORIAN_BASE + population / PRAETORIAN_PER_INHABITANTS;
    return size > PRAETORIAN_MAX ? PRAETORIAN_MAX : size;
}

int imperium_raid_mutiny_wanted(int favor, int sentiment)
{
    return favor < MUTINY_THRESHOLD || sentiment < MUTINY_THRESHOLD;
}

int imperium_raid_interval(int months, int terrain_interval_bonus_percent)
{
    int interval = months * (100 + terrain_interval_bonus_percent) / 100;
    return interval < 1 ? 1 : interval;
}

int imperium_raid_loot(int raiders)
{
    return raiders * LOOT_PER_RAIDER;
}
