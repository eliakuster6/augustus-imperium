#ifndef SCENARIO_INVASION_H
#define SCENARIO_INVASION_H

#include "core/buffer.h"
#include "figure/formation.h"
#include "scenario/types.h"

#define INVASION_DEFAULT_START_YEAR 1
#define INVASION_DEFAULT_AMOUNT_MIN 1
#define INVASION_DEFAULT_AMOUNT_MAX 1
#define INVASION_DEFAULT_TYPE 2
#define INVASION_DEFAULT_FROM 8
#define INVASION_DEFAULT_ATTACK_TYPE FORMATION_ATTACK_RANDOM

#define MAX_ORIGINAL_INVASIONS 20
#define INVASIONS_REPEAT_INFINITE -1

typedef enum {
    INVASION_OLD_STATE_FIRST_SECTION = 0,
    INVASION_OLD_STATE_LAST_SECTION = 1
} invasion_old_state_sections;

typedef struct {
    unsigned int id;
    int year;
    int type;
    struct {
        unsigned int min;
        unsigned int max;
    } amount;
    int from;
    int attack_type;
    int month;
    struct {
        int times;
        struct {
            unsigned int min;
            unsigned int max;
        } interval; // in years
    } repeat;
} invasion_t;

void scenario_invasion_clear(void);
void scenario_invasion_init(void);

int scenario_invasion_new(void);

const invasion_t *scenario_invasion_get(int id);
void scenario_invasion_update(const invasion_t *invasion);
void scenario_invasion_delete(int id);

int scenario_invasion_exists_upcoming(void);

void scenario_invasion_foreach_warning(void (*callback)(int x, int y, int image_id));

int scenario_invasion_count_total(void);
int scenario_invasion_count_active(void);
int scenario_invasion_count_active_from_buffer(buffer *buf);

int scenario_invasion_get_years_remaining(void);

int scenario_invasion_start_from_mars(void);

int scenario_invasion_start_from_caesar(int size);

/**
 * Imperium: mutinous praetorians (Caesar's soldiers) march in from the map entry. Unlike Caesar's punitive army,
 * the emperor's invasion bookkeeping is not touched.
 * @return 1 if they were sent
 */
int scenario_invasion_start_praetorians(int size);

/**
 * Sends a small army of the scenario's enemy to a random invasion point.
 * @return 1 if the army appeared on the map
 */
int scenario_invasion_start_raid(int size);

void scenario_invasion_start_from_cheat(void);

/**
 * The scenario's enemy (scenario_editor_set_enemy) whose armies are of the given type.
 */
int scenario_invasion_enemy_id_for_type(enemy_type_t type);

/**
 * @return 1 if the army was sent, 0 if it could not appear on the map
 */
int scenario_invasion_start_from_action(invasion_type_enum invasion_type, int size, int invasion_point, formation_attack_enum attack_type, enemy_type_t enemy_id);
void scenario_invasion_start_from_console(invasion_type_enum invasion_type, int size, int invasion_point);

void scenario_invasion_process(void);

void scenario_invasion_warning_save_state(buffer *invasion_id, buffer *warnings);

void scenario_invasion_warning_load_state(buffer *invasion_id, buffer *warnings, int has_dynamic_warnings);

void scenario_invasion_save_state(buffer *buf);

void scenario_invasion_load_state(buffer *buf);
void scenario_invasion_load_state_old_version(buffer *buf, invasion_old_state_sections section);

void repeat_invasion_without_warnings(invasion_t *invasion);

#endif // SCENARIO_INVASION_H
