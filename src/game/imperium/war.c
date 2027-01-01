#include "war.h"

#include "city/finance.h"
#include "city/figures.h"
#include "city/message.h"
#include "city/population.h"
#include "city/ratings.h"
#include "figure/formation.h"
#include "game/imperium/outpost.h"
#include "game/imperium/realm.h"
#include "game/imperium/terrain_type.h"
#include "scenario/custom_variable.h"
#include "scenario/data.h"
#include "scenario/invasion.h"
#include "scenario/types.h"

#define FIRST_WAVE_MONTHS 12
#define MONTHS_BETWEEN_WAVES 8
#define WAVE_GROWTH_PER_STAGE_PERCENT 25

static const int WAVE_SIZE[IMPERIUM_WAR_WAVES] = { 16, 28, 48 };

static const uint8_t WAR_VARIABLE[] = "imperium_war";
static const uint8_t WAVES_VARIABLE[] = "imperium_war_waves";
static const uint8_t NEXT_WAVE_VARIABLE[] = "imperium_war_next";
static const uint8_t ENEMY_VARIABLE[] = "imperium_war_enemy_months";
static const uint8_t DESTROYED_VARIABLE[] = "imperium_war_destroyed";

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

static const imperium_city *city_in_region(const imperium_realm *realm, imperium_region region)
{
    for (int i = 0; i < realm->num_cities; i++) {
        if (realm->cities[i].region == (int) region) {
            return &realm->cities[i];
        }
    }
    return 0;
}

static int is_conquered(const imperium_realm *realm, imperium_region region)
{
    const imperium_city *city = city_in_region(realm, region);
    return city && (city->status == IMPERIUM_CITY_PACIFIED || city->status == IMPERIUM_CITY_CAPITAL);
}

imperium_war_province_status imperium_war_province_status_get(imperium_region region)
{
    const imperium_realm *realm = imperium_realm_get_current();
    if (!realm || region < IMPERIUM_REGION_FREE_MAX || region >= IMPERIUM_REGION_MAX) {
        return IMPERIUM_WAR_PROVINCE_LOCKED;
    }
    const imperium_city *city = city_in_region(realm, region);
    if (city) {
        switch (city->status) {
            case IMPERIUM_CITY_CAPITAL:
            case IMPERIUM_CITY_PACIFIED:
                return IMPERIUM_WAR_PROVINCE_CONQUERED;
            case IMPERIUM_CITY_WAR_CAMP:
                return IMPERIUM_WAR_PROVINCE_CAMP;
            default:
                return IMPERIUM_WAR_PROVINCE_FAILED;
        }
    }
    if (imperium_region_stage(region) == 0 || is_conquered(realm, region - 1)) {
        return IMPERIUM_WAR_PROVINCE_OPEN;
    }
    return IMPERIUM_WAR_PROVINCE_LOCKED;
}

imperium_war_start_result imperium_war_can_start(imperium_region region)
{
    const imperium_realm *realm = imperium_realm_get_current();
    if (!realm) {
        return IMPERIUM_WAR_START_NOT_IN_REALM;
    }
    imperium_war_province_status status = imperium_war_province_status_get(region);
    if (status != IMPERIUM_WAR_PROVINCE_OPEN && status != IMPERIUM_WAR_PROVINCE_FAILED) {
        return IMPERIUM_WAR_START_NOT_AVAILABLE;
    }
    int has_pacified_city = 0;
    for (int i = 0; i < realm->num_cities; i++) {
        if (realm->cities[i].status == IMPERIUM_CITY_WAR_CAMP) {
            return IMPERIUM_WAR_START_CAMP_ACTIVE;
        }
        if (realm->cities[i].status == IMPERIUM_CITY_PACIFIED) {
            has_pacified_city = 1;
        }
    }
    if (!has_pacified_city) {
        return IMPERIUM_WAR_START_NO_PACIFIED_CITY;
    }
    if (status == IMPERIUM_WAR_PROVINCE_OPEN && realm->num_cities >= IMPERIUM_MAX_CITIES) {
        return IMPERIUM_WAR_START_MAX_CITIES;
    }
    if (city_finance_treasury() < IMPERIUM_WAR_COST) {
        return IMPERIUM_WAR_START_NO_MONEY;
    }
    if (city_population() < 2 * IMPERIUM_WAR_SETTLERS) {
        return IMPERIUM_WAR_START_NO_PEOPLE;
    }
    return IMPERIUM_WAR_START_OK;
}

int imperium_war_active_empire(void)
{
    const imperium_realm *realm = imperium_realm_get_current();
    if (!realm) {
        return IMPERIUM_EMPIRE_NONE;
    }
    for (int i = 0; i < realm->num_cities; i++) {
        if (realm->cities[i].status == IMPERIUM_CITY_WAR_CAMP) {
            return imperium_region_empire(realm->cities[i].region);
        }
    }
    return IMPERIUM_EMPIRE_NONE;
}

void imperium_war_init(void)
{
    set_value(WAR_VARIABLE, 1);
    set_value(WAVES_VARIABLE, 0);
    set_value(NEXT_WAVE_VARIABLE, FIRST_WAVE_MONTHS);
    set_value(ENEMY_VARIABLE, 0);
    set_value(DESTROYED_VARIABLE, 0);
}

void imperium_war_sync_with_realm(void)
{
    const imperium_city *city = imperium_realm_current_city();
    if (!city) {
        return;
    }
    int active = imperium_war_is_active();
    switch (city->status) {
        case IMPERIUM_CITY_WAR_CAMP:
            if (!active) {
                imperium_war_init();
            }
            break;
        case IMPERIUM_CITY_PACIFIED:
            if (active) {
                set_value(WAR_VARIABLE, 0);
            }
            if (imperium_outpost_is_unpacified()) {
                imperium_outpost_pacify(0);
            }
            break;
        case IMPERIUM_CITY_OUTPOST:
            if (active) {
                if (imperium_war_active_empire() == IMPERIUM_EMPIRE_NONE) {
                    imperium_realm_set_current_city_status(IMPERIUM_CITY_WAR_CAMP);
                } else {
                    set_value(WAR_VARIABLE, 0);
                }
            }
            break;
        default:
            if (active) {
                set_value(WAR_VARIABLE, 0);
            }
            break;
    }
}

int imperium_war_is_active(void)
{
    return get_value(WAR_VARIABLE) == 1;
}

int imperium_war_waves_sent(void)
{
    return get_value(WAVES_VARIABLE);
}

int imperium_war_months_to_next_wave(void)
{
    int next = get_value(NEXT_WAVE_VARIABLE);
    return next > 0 ? next : 0;
}

static int current_region(void)
{
    const imperium_city *city = imperium_realm_current_city();
    return city ? city->region : IMPERIUM_REGION_NONE;
}

static void send_wave(int wave)
{
    if (wave < 0) {
        wave = 0;
    } else if (wave >= IMPERIUM_WAR_WAVES) {
        wave = IMPERIUM_WAR_WAVES - 1;
    }
    int size = WAVE_SIZE[wave];
    int region = current_region();
    if (region != IMPERIUM_REGION_NONE) {
        size = size * (100 + imperium_region_stage(region) * WAVE_GROWTH_PER_STAGE_PERCENT) / 100;
    }
    int terrain = imperium_terrain_get_current();
    if (terrain >= 0) {
        size = size * (100 + imperium_terrain_attack_size_bonus(terrain)) / 100;
    }
    // MAX_INVASION_POINTS: a random invasion point; the scenario's enemy is the empire's people
    if (!scenario_invasion_start_from_action(INVASION_TYPE_ENEMY_ARMY, size, MAX_INVASION_POINTS,
        FORMATION_ATTACK_RANDOM, ENEMY_UNDEFINED)) {
        // no army appeared on the map, so there is nothing to repel: try again next month
        set_value(NEXT_WAVE_VARIABLE, 1);
        return;
    }
    set_value(WAVES_VARIABLE, wave + 1);
    set_value(NEXT_WAVE_VARIABLE, 0);
}

static void lose(void)
{
    // the camp stays as an outpost that is not pacified
    set_value(WAR_VARIABLE, 0);
    imperium_realm_set_current_city_status(IMPERIUM_CITY_OUTPOST);
    city_message_post(1, MESSAGE_IMPERIUM_WAR_LOST, 0, 0);
}

static void conquer(void)
{
    set_value(WAR_VARIABLE, 0);
    imperium_outpost_pacify(0);
    city_finance_treasury_add(IMPERIUM_WAR_LOOT);
    city_message_post(1, MESSAGE_IMPERIUM_PROVINCE_CONQUERED, 0, 0);

    int region = current_region();
    int empire = region != IMPERIUM_REGION_NONE ? imperium_region_empire(region) : IMPERIUM_EMPIRE_NONE;
    if (empire == IMPERIUM_EMPIRE_NONE) {
        return;
    }
    for (int stage = 0; stage < IMPERIUM_EMPIRE_STAGES; stage++) {
        if (imperium_war_province_status_get(imperium_empire_region(empire, stage)) !=
            IMPERIUM_WAR_PROVINCE_CONQUERED) {
            return;
        }
    }
    city_ratings_change_favor(IMPERIUM_WAR_FAVOR);
    city_message_post(1, MESSAGE_IMPERIUM_EMPIRE_DEFEATED, 0, 0);
}

void imperium_war_enemies_found_nothing(void)
{
    if (imperium_war_is_active()) {
        set_value(DESTROYED_VARIABLE, 1);
    }
}

int imperium_war_update_monthly(void)
{
    if (!imperium_war_is_active()) {
        return 0;
    }
    int enemies_in_camp = city_figures_total_invading_enemies() > 0;
    if (enemies_in_camp) {
        int enemy_months = get_value(ENEMY_VARIABLE) + 1;
        set_value(ENEMY_VARIABLE, enemy_months);
        if (enemy_months > IMPERIUM_WAR_LOSE_MONTHS) {
            lose();
            return 1;
        }
    } else {
        set_value(ENEMY_VARIABLE, 0);
    }

    if (!enemies_in_camp && get_value(DESTROYED_VARIABLE)) {
        // the wave left on its own because nothing stands any more, nobody repelled it
        lose();
        return 1;
    }

    int next_wave = get_value(NEXT_WAVE_VARIABLE);
    if (next_wave <= 0) {
        // a wave is in the camp: it is repelled once no enemy is left
        if (!enemies_in_camp) {
            if (imperium_war_waves_sent() >= IMPERIUM_WAR_WAVES) {
                conquer();
            } else {
                set_value(NEXT_WAVE_VARIABLE, MONTHS_BETWEEN_WAVES);
            }
        }
        return 1;
    }
    next_wave--;
    if (next_wave <= 0) {
        if (enemies_in_camp) {
            set_value(NEXT_WAVE_VARIABLE, 1);
        } else {
            send_wave(imperium_war_waves_sent());
        }
    } else {
        set_value(NEXT_WAVE_VARIABLE, next_wave);
    }
    return 1;
}
