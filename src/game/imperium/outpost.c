#include "outpost.h"

#include "building/count.h"
#include "building/menu.h"
#include "building/type.h"
#include "city/figures.h"
#include "city/message.h"
#include "core/random.h"
#include "figure/formation.h"
#include "figure/type.h"
#include "game/imperium/realm.h"
#include "game/imperium/terrain_type.h"
#include "game/imperium/war.h"
#include "scenario/allowed_building.h"
#include "scenario/custom_variable.h"
#include "scenario/data.h"
#include "scenario/invasion.h"
#include "scenario/types.h"

#define FIRST_ATTACK_MONTHS 18
#define ATTACK_INTERVAL_MIN_MONTHS 10
#define ATTACK_INTERVAL_MAX_MONTHS 14
#define ATTACK_BASE_SIZE 6
#define ATTACK_GROWTH_PER_ATTACK 3
#define ATTACK_MAX_SIZE 30

static const uint8_t OUTPOST_VARIABLE[] = "imperium_outpost";
static const uint8_t PEACE_VARIABLE[] = "imperium_peace_months";
static const uint8_t ENEMY_VARIABLE[] = "imperium_enemy_months";
static const uint8_t NEXT_ATTACK_VARIABLE[] = "imperium_next_attack";
static const uint8_t ATTACKS_VARIABLE[] = "imperium_attacks";

static const building_type LOCKED_BUILDINGS[] = {
    BUILDING_HIPPODROME,
    BUILDING_COLOSSEUM,
    BUILDING_TRIUMPHAL_ARCH,
    BUILDING_LARGE_TEMPLE_CERES,
    BUILDING_LARGE_TEMPLE_NEPTUNE,
    BUILDING_LARGE_TEMPLE_MERCURY,
    BUILDING_LARGE_TEMPLE_MARS,
    BUILDING_LARGE_TEMPLE_VENUS,
    BUILDING_GOVERNORS_PALACE,
    BUILDING_SENATE,
    BUILDING_GRAND_TEMPLE_CERES,
    BUILDING_GRAND_TEMPLE_NEPTUNE,
    BUILDING_GRAND_TEMPLE_MERCURY,
    BUILDING_GRAND_TEMPLE_MARS,
    BUILDING_GRAND_TEMPLE_VENUS,
    BUILDING_PANTHEON,
    BUILDING_LIGHTHOUSE,
    BUILDING_CARAVANSERAI,
    BUILDING_CITY_MINT,
    BUILDING_LARGE_MAUSOLEUM,
    BUILDING_NYMPHAEUM
};

#define NUM_LOCKED_BUILDINGS (sizeof(LOCKED_BUILDINGS) / sizeof(building_type))

static const building_type FORTS[] = {
    BUILDING_FORT_LEGIONARIES,
    BUILDING_FORT_JAVELIN,
    BUILDING_FORT_MOUNTED,
    BUILDING_FORT_AUXILIA_INFANTRY,
    BUILDING_FORT_ARCHERS
};

#define NUM_FORTS (sizeof(FORTS) / sizeof(building_type))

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

static void set_large_buildings_allowed(int allowed)
{
    for (unsigned int i = 0; i < NUM_LOCKED_BUILDINGS; i++) {
        scenario_allowed_building_set(LOCKED_BUILDINGS[i], allowed);
    }
    building_menu_update();
}

void imperium_outpost_init(void)
{
    set_value(OUTPOST_VARIABLE, 1);
    set_value(PEACE_VARIABLE, 0);
    set_value(ENEMY_VARIABLE, 0);
    set_value(NEXT_ATTACK_VARIABLE, FIRST_ATTACK_MONTHS);
    set_value(ATTACKS_VARIABLE, 0);
    set_large_buildings_allowed(0);
}

int imperium_outpost_is_unpacified(void)
{
    return get_value(OUTPOST_VARIABLE) == 1;
}

int imperium_outpost_peace_months(void)
{
    return get_value(PEACE_VARIABLE);
}

int imperium_outpost_has_fort(void)
{
    for (unsigned int i = 0; i < NUM_FORTS; i++) {
        // forts have no workers, so building_count_active() never counts them
        if (building_count_total(FORTS[i]) > 0) {
            return 1;
        }
    }
    return 0;
}

int imperium_outpost_population_cap(int cap)
{
    if (cap > IMPERIUM_OUTPOST_POPULATION_CAP && imperium_outpost_is_unpacified()) {
        return IMPERIUM_OUTPOST_POPULATION_CAP;
    }
    return cap;
}

static void attack(void)
{
    int attacks = get_value(ATTACKS_VARIABLE);
    int size = ATTACK_BASE_SIZE + attacks * ATTACK_GROWTH_PER_ATTACK;
    int terrain = imperium_terrain_get_current();
    if (terrain >= 0) {
        size = size * (100 + imperium_terrain_attack_size_bonus(terrain)) / 100;
    }
    if (size > ATTACK_MAX_SIZE) {
        size = ATTACK_MAX_SIZE;
    }
    // MAX_INVASION_POINTS: a random invasion point; the scenario's enemy has its graphics loaded
    if (!scenario_invasion_start_from_action(INVASION_TYPE_ENEMY_ARMY, size, MAX_INVASION_POINTS,
        FORMATION_ATTACK_RANDOM, ENEMY_UNDEFINED)) {
        // no army appeared on the map: try again next month
        set_value(NEXT_ATTACK_VARIABLE, 1);
        return;
    }
    set_value(ATTACKS_VARIABLE, attacks + 1);
    int interval = random_between_from_stdlib(ATTACK_INTERVAL_MIN_MONTHS, ATTACK_INTERVAL_MAX_MONTHS + 1);
    if (terrain >= 0) {
        interval = interval * (100 + imperium_terrain_attack_interval_bonus(terrain)) / 100;
    }
    set_value(NEXT_ATTACK_VARIABLE, interval);
}

void imperium_outpost_pacify(int post_message)
{
    set_value(OUTPOST_VARIABLE, 0);
    set_large_buildings_allowed(1);
    imperium_realm_set_current_city_status(IMPERIUM_CITY_PACIFIED);
    if (post_message) {
        city_message_post(1, MESSAGE_IMPERIUM_OUTPOST_PACIFIED, 0, 0);
    }
}

static int is_in_empire(void)
{
    const imperium_city *city = imperium_realm_current_city();
    return city && city->region >= IMPERIUM_REGION_FREE_MAX;
}

void imperium_outpost_update_monthly(void)
{
    if (!imperium_outpost_is_unpacified()) {
        return;
    }
    if (imperium_war_update_monthly()) {
        // a war camp: the empire attacks in waves instead
        return;
    }
    int enemies_in_city = city_figures_total_invading_enemies() > 0;
    int peace = get_value(PEACE_VARIABLE) + 1;
    if (enemies_in_city) {
        int enemy_months = get_value(ENEMY_VARIABLE) + 1;
        set_value(ENEMY_VARIABLE, enemy_months);
        if (enemy_months > IMPERIUM_OUTPOST_PLUNDER_MONTHS) {
            // the enemies were not stopped in time: the pacification starts over once they are gone
            peace = 0;
            if (enemy_months == IMPERIUM_OUTPOST_PLUNDER_MONTHS + 1) {
                city_message_post(1, MESSAGE_IMPERIUM_OUTPOST_PLUNDERED, 0, 0);
            }
        }
    } else {
        set_value(ENEMY_VARIABLE, 0);
    }
    set_value(PEACE_VARIABLE, peace);

    int next_attack = get_value(NEXT_ATTACK_VARIABLE) - 1;
    if (next_attack <= 0 && !enemies_in_city) {
        attack();
    } else {
        set_value(NEXT_ATTACK_VARIABLE, next_attack);
    }

    // the provinces of the great empires can only be won by a campaign
    if (peace >= IMPERIUM_OUTPOST_PEACE_MONTHS && imperium_outpost_has_fort() && !is_in_empire()) {
        imperium_outpost_pacify(1);
    }
}
