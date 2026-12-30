#include "raid.h"

#include "city/emperor.h"
#include "city/figures.h"
#include "city/finance.h"
#include "city/message.h"
#include "city/population.h"
#include "city/ratings.h"
#include "city/sentiment.h"
#include "core/random.h"
#include "game/imperium/outpost.h"
#include "game/imperium/realm.h"
#include "game/imperium/terrain_type.h"
#include "scenario/custom_variable.h"
#include "scenario/invasion.h"

#define RAID_INTERVAL_MIN_MONTHS 24
#define RAID_INTERVAL_MAX_MONTHS 36
#define MUTINY_COOLDOWN_MONTHS 12
#define MUTINY_CHANCE_ONE_IN 3
#define MUTINY_FAVOR_REWARD 2

typedef enum {
    RAID_NONE = 0,
    RAID_IN_CITY = 1 /**< the attackers appeared on the map */
} raid_state;

static const uint8_t NEXT_RAID_VARIABLE[] = "imperium_raid_next";
static const uint8_t RAID_STATE_VARIABLE[] = "imperium_raid_state";
static const uint8_t RAID_SIZE_VARIABLE[] = "imperium_raid_size";
static const uint8_t MUTINY_COOLDOWN_VARIABLE[] = "imperium_mutiny_cooldown";
static const uint8_t MUTINY_STATE_VARIABLE[] = "imperium_mutiny_state";

static int get_value(const uint8_t *name)
{
    unsigned int id = scenario_custom_variable_get_id_by_name(name);
    return id ? scenario_custom_variable_get_value(id) : 0;
}

static void set_value(const uint8_t *name, int value)
{
    unsigned int id = scenario_custom_variable_get_id_by_name(name);
    if (!id) {
        id = scenario_custom_variable_create(name, value);
    }
    if (id) {
        scenario_custom_variable_set_value(id, value);
    }
}

static int raids_apply(void)
{
    if (!imperium_realm_is_active() || imperium_outpost_is_unpacified()) {
        return 0;
    }
    const imperium_city *city = imperium_realm_current_city();
    return city && (city->status == IMPERIUM_CITY_CAPITAL || city->status == IMPERIUM_CITY_PACIFIED);
}

int imperium_raid_mutiny_active(void)
{
    return get_value(MUTINY_STATE_VARIABLE) != RAID_NONE;
}

static int next_raid_interval(void)
{
    int months = random_between_from_stdlib(RAID_INTERVAL_MIN_MONTHS, RAID_INTERVAL_MAX_MONTHS + 1);
    int terrain = imperium_terrain_get_current();
    return imperium_raid_interval(months, terrain >= 0 ? imperium_terrain_attack_interval_bonus(terrain) : 0);
}

/**
 * An attack is only recorded once its army appeared on the map, so it ends when no attacker is left.
 * @return 1 when the attackers are all gone
 */
static int attackers_driven_off(const uint8_t *state_variable, int attackers)
{
    if (get_value(state_variable) != RAID_NONE && attackers == 0) {
        set_value(state_variable, RAID_NONE);
        return 1;
    }
    return 0;
}

static void update_raiders(void)
{
    if (attackers_driven_off(RAID_STATE_VARIABLE, city_figures_enemies())) {
        city_finance_treasury_add(imperium_raid_loot(get_value(RAID_SIZE_VARIABLE)));
        city_message_post(1, MESSAGE_IMPERIUM_RAIDERS_DRIVEN_OFF, 0, 0);
    }
    int next = get_value(NEXT_RAID_VARIABLE);
    if (next <= 0) {
        // first month in this city: the first raid comes after a full interval
        set_value(NEXT_RAID_VARIABLE, next_raid_interval());
        return;
    }
    next--;
    if (next > 0 || get_value(RAID_STATE_VARIABLE) != RAID_NONE || city_figures_total_invading_enemies() > 0) {
        set_value(NEXT_RAID_VARIABLE, next > 0 ? next : 1);
        return;
    }
    int terrain = imperium_terrain_get_current();
    int size = imperium_raid_raider_size(city_population(),
        terrain >= 0 ? imperium_terrain_attack_size_bonus(terrain) : 0);
    // the scenario's enemy: its graphics are loaded
    if (scenario_invasion_start_raid(size)) {
        set_value(RAID_STATE_VARIABLE, RAID_IN_CITY);
        set_value(RAID_SIZE_VARIABLE, size);
    }
    set_value(NEXT_RAID_VARIABLE, next_raid_interval());
}

static int caesar_army_near(void)
{
    return city_emperor_caesar_army_coming() ||
        (city_figures_imperial_soldiers() > 0 && !imperium_raid_mutiny_active());
}

static void update_mutiny(void)
{
    if (attackers_driven_off(MUTINY_STATE_VARIABLE, city_figures_imperial_soldiers())) {
        city_ratings_change_favor(MUTINY_FAVOR_REWARD);
        city_message_post(1, MESSAGE_IMPERIUM_MUTINY_CRUSHED, 0, 0);
    }
    int cooldown = get_value(MUTINY_COOLDOWN_VARIABLE);
    if (cooldown > 0) {
        set_value(MUTINY_COOLDOWN_VARIABLE, cooldown - 1);
        return;
    }
    if (imperium_raid_mutiny_active() || caesar_army_near() ||
        !imperium_raid_mutiny_wanted(city_rating_favor(), city_sentiment()) ||
        random_between_from_stdlib(0, MUTINY_CHANCE_ONE_IN) != 0) {
        return;
    }
    if (scenario_invasion_start_praetorians(imperium_raid_praetorian_size(city_population()))) {
        set_value(MUTINY_STATE_VARIABLE, RAID_IN_CITY);
        set_value(MUTINY_COOLDOWN_VARIABLE, MUTINY_COOLDOWN_MONTHS);
        city_message_post(1, MESSAGE_IMPERIUM_MUTINY, 0, 0);
    }
}

void imperium_raid_update_monthly(void)
{
    if (!raids_apply()) {
        return;
    }
    update_raiders();
    update_mutiny();
}
