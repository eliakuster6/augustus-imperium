#include "realm.h"

#include "city/finance.h"
#include "city/population.h"
#include "core/buffer.h"
#include "core/dir.h"
#include "core/encoding.h"
#include "core/file.h"
#include "core/log.h"
#include "core/xml_exporter.h"
#include "core/xml_parser.h"
#include "figure/formation.h"
#include "game/file.h"
#include "game/file_io.h"
#include "game/imperium/outpost.h"
#include "game/imperium/war.h"
#include "game/resource.h"
#include "game/time.h"
#include "platform/file_manager.h"
#include "scenario/custom_variable.h"
#include "scenario/property.h"
#include "translation/translation.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define INDEX_FILE "imperium.xml"
#define OUTPOST_MIN_POPULATION (2 * IMPERIUM_OUTPOST_SETTLERS)
#define REALM_FILE "realm.xml"

static const uint8_t REALM_VARIABLE[] = "imperium_realm";
static const uint8_t CITY_VARIABLE[] = "imperium_city";

static struct {
    imperium_realm realm;
    int loaded_realm_id;
    struct {
        int last_realm;
        int next_realm;
    } index;
    imperium_city *parsing_city;
    campaign_province provinces[IMPERIUM_MAX_CITIES];
} data;

// --- paths ---

static const char *savegame_dir(void)
{
    return platform_file_manager_get_directory_for_location(PATH_LOCATION_SAVEGAME, 0);
}

static const char *base_path(const char *file)
{
    static char path[FILE_NAME_MAX];
    snprintf(path, FILE_NAME_MAX, "%simperium/%s", savegame_dir(), file);
    return path;
}

static const char *realm_path(int realm_id, const char *file)
{
    static char path[FILE_NAME_MAX];
    snprintf(path, FILE_NAME_MAX, "%simperium/realm%d/%s", savegame_dir(), realm_id, file);
    return path;
}

static const char *city_save_path(int realm_id, int city_id)
{
    char file[32];
    snprintf(file, sizeof(file), "city%d.svx", city_id);
    return realm_path(realm_id, file);
}

static int create_realm_directory(int realm_id)
{
    char path[FILE_NAME_MAX];
    snprintf(path, FILE_NAME_MAX, "%simperium/realm%d", savegame_dir(), realm_id);
    return platform_file_manager_create_directory(path, savegame_dir(), 1);
}

// --- scenario variables that mark a game as part of a realm ---

static int get_variable(const uint8_t *name)
{
    unsigned int id = scenario_custom_variable_get_id_by_name(name);
    return id ? scenario_custom_variable_get_value(id) : 0;
}

static void set_variable(const uint8_t *name, int value)
{
    unsigned int id = scenario_custom_variable_get_id_by_name(name);
    if (!id) {
        id = scenario_custom_variable_create(name, value);
    }
    if (id) {
        scenario_custom_variable_set_value(id, value);
    }
}

// --- xml helpers ---

static char *file_to_buffer(const char *filename, size_t *output_length)
{
    FILE *file = file_open(filename, "rb");
    if (!file) {
        return 0;
    }
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    rewind(file);
    if (size <= 0) {
        file_close(file);
        return 0;
    }
    char *buf = malloc(size);
    if (!buf) {
        file_close(file);
        return 0;
    }
    *output_length = fread(buf, 1, size, file);
    file_close(file);
    return buf;
}

static int parse_file(const char *filename, const xml_parser_element *elements, int num_elements)
{
    size_t length = 0;
    char *xml_data = file_to_buffer(filename, &length);
    if (!xml_data) {
        return 0;
    }
    if (!xml_parser_init(elements, num_elements, 0)) {
        free(xml_data);
        return 0;
    }
    int result = xml_parser_parse(xml_data, (unsigned int) length, 1);
    xml_parser_free();
    free(xml_data);
    return result;
}

static int write_buffer(const char *filename, const buffer *buf)
{
    FILE *dest = file_open(filename, "wb");
    if (!dest) {
        log_error("Imperium: unable to write", filename, 0);
        return 0;
    }
    fwrite(buf->data, 1, buf->index, dest);
    file_close(dest);
    return 1;
}

static void copy_attribute_text(const char *key, char *dst, int max_length)
{
    if (xml_parser_has_attribute(key)) {
        snprintf(dst, max_length, "%s", xml_parser_get_attribute_string(key));
    }
}

// --- index: the realm played last ---

static int xml_start_index(void)
{
    data.index.last_realm = xml_parser_get_attribute_int("last_realm");
    data.index.next_realm = xml_parser_get_attribute_int("next_realm");
    return 1;
}

static const xml_parser_element INDEX_ELEMENTS[] = {
    { "imperium", xml_start_index }
};

static void load_index(void)
{
    data.index.last_realm = 0;
    data.index.next_realm = 1;
    const char *path = base_path(INDEX_FILE);
    if (file_exists(path, NOT_LOCALIZED)) {
        parse_file(path, INDEX_ELEMENTS, 1);
    }
    if (data.index.next_realm <= data.index.last_realm) {
        data.index.next_realm = data.index.last_realm + 1;
    }
    if (data.index.next_realm < 1) {
        data.index.next_realm = 1;
    }
}

static void save_index(void)
{
    uint8_t buf_data[512];
    buffer buf;
    buffer_init(&buf, buf_data, sizeof(buf_data));
    xml_exporter_init(&buf, "imperium");
    xml_exporter_new_element("imperium");
    xml_exporter_add_attribute_int("last_realm", data.index.last_realm);
    xml_exporter_add_attribute_int("next_realm", data.index.next_realm);
    xml_exporter_close_element();
    write_buffer(base_path(INDEX_FILE), &buf);
}

// --- realm file ---

static int xml_start_realm(void)
{
    imperium_realm *realm = &data.realm;
    realm->id = xml_parser_get_attribute_int("id");
    copy_attribute_text("name", realm->name, IMPERIUM_NAME_MAX);
    realm->current_city = xml_parser_get_attribute_int("current_city");
    realm->year = xml_parser_get_attribute_int("year");
    realm->month = xml_parser_get_attribute_int("month");
    return 1;
}

static int xml_start_city(void)
{
    data.parsing_city = 0;
    if (data.realm.num_cities >= IMPERIUM_MAX_CITIES || !xml_parser_has_attribute("id")) {
        return 1;
    }
    imperium_city *city = &data.realm.cities[data.realm.num_cities++];
    memset(city, 0, sizeof(imperium_city));
    city->id = xml_parser_get_attribute_int("id");
    copy_attribute_text("name", city->name, IMPERIUM_NAME_MAX);
    city->region = xml_parser_has_attribute("region") ?
        xml_parser_get_attribute_int("region") : IMPERIUM_REGION_NONE;
    city->terrain = xml_parser_get_attribute_int("terrain");
    if (city->terrain < 0 || city->terrain >= IMPERIUM_TERRAIN_MAX) {
        city->terrain = IMPERIUM_TERRAIN_PLAIN;
    }
    city->size = xml_parser_get_attribute_int("size") ? IMPERIUM_MAP_SIZE_CAPITAL : IMPERIUM_MAP_SIZE_OUTPOST;
    city->seed = (uint32_t) xml_parser_get_attribute_int("seed");
    city->status = xml_parser_get_attribute_int("status");
    city->founded_year = xml_parser_get_attribute_int("founded");
    city->population = xml_parser_get_attribute_int("population");
    city->soldiers = xml_parser_get_attribute_int("soldiers");
    data.parsing_city = city;
    return 1;
}

static int xml_start_produces(void)
{
    if (!data.parsing_city || !xml_parser_has_attribute("resource")) {
        return 1;
    }
    const char *name = xml_parser_get_attribute_string("resource");
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        const char *xml_name = resource_get_data(r)->xml_attr_name;
        if (xml_name && strcmp(xml_name, name) == 0) {
            data.parsing_city->production[r] = xml_parser_get_attribute_int("per_month");
            break;
        }
    }
    return 1;
}

static const xml_parser_element REALM_ELEMENTS[] = {
    { "realm", xml_start_realm },
    { "city", xml_start_city, 0, "realm" },
    { "produces", xml_start_produces, 0, "city" }
};

static int load_realm(int realm_id)
{
    if (data.loaded_realm_id == realm_id && realm_id > 0) {
        return 1;
    }
    memset(&data.realm, 0, sizeof(data.realm));
    data.loaded_realm_id = 0;
    if (realm_id <= 0 || !parse_file(realm_path(realm_id, REALM_FILE), REALM_ELEMENTS, 3)) {
        log_error("Imperium: unable to read realm", 0, realm_id);
        return 0;
    }
    data.realm.id = realm_id;
    data.loaded_realm_id = realm_id;
    return 1;
}

static int save_realm(void)
{
    const imperium_realm *realm = &data.realm;
    static uint8_t buf_data[1024 + IMPERIUM_MAX_CITIES * (512 + RESOURCE_MAX * 64)];
    buffer buf;
    buffer_init(&buf, buf_data, sizeof(buf_data));
    xml_exporter_init(&buf, "imperium_realm");
    xml_exporter_new_element("realm");
    xml_exporter_add_attribute_int("id", realm->id);
    xml_exporter_add_attribute_text("name", realm->name);
    xml_exporter_add_attribute_int("current_city", realm->current_city);
    xml_exporter_add_attribute_int("year", realm->year);
    xml_exporter_add_attribute_int("month", realm->month);
    for (int i = 0; i < realm->num_cities; i++) {
        const imperium_city *city = &realm->cities[i];
        xml_exporter_new_element("city");
        xml_exporter_add_attribute_int("id", city->id);
        xml_exporter_add_attribute_text("name", city->name);
        xml_exporter_add_attribute_int("region", city->region);
        xml_exporter_add_attribute_int("terrain", city->terrain);
        xml_exporter_add_attribute_int("size", city->size);
        xml_exporter_add_attribute_int("seed", (int) city->seed);
        xml_exporter_add_attribute_int("status", city->status);
        xml_exporter_add_attribute_int("founded", city->founded_year);
        xml_exporter_add_attribute_int("population", city->population);
        xml_exporter_add_attribute_int("soldiers", city->soldiers);
        for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
            const char *xml_name = resource_get_data(r)->xml_attr_name;
            if (city->production[r] > 0 && xml_name) {
                xml_exporter_new_element("produces");
                xml_exporter_add_attribute_text("resource", xml_name);
                xml_exporter_add_attribute_int("per_month", city->production[r]);
                xml_exporter_close_element();
            }
        }
        xml_exporter_close_element();
    }
    xml_exporter_close_element();
    return write_buffer(realm_path(realm->id, REALM_FILE), &buf);
}

static imperium_city *find_city(int city_id)
{
    for (int i = 0; i < data.realm.num_cities; i++) {
        if (data.realm.cities[i].id == city_id) {
            return &data.realm.cities[i];
        }
    }
    return 0;
}

/** Names the scenario after the city and marks the running game as a city of the realm. */
static void mark_current_game(int realm_id, const imperium_city *city)
{
    uint8_t scenario_city_name[IMPERIUM_NAME_MAX];
    encoding_from_utf8(city->name, scenario_city_name, IMPERIUM_NAME_MAX);
    scenario_set_name(scenario_city_name);
    set_variable(REALM_VARIABLE, realm_id);
    set_variable(CITY_VARIABLE, city->id);
}

static int load_city(int city_id)
{
    const char *path = city_save_path(data.realm.id, city_id);
    if (game_file_load_saved_game(path) != FILE_LOAD_SUCCESS) {
        log_error("Imperium: unable to load city", path, city_id);
        return 0;
    }
    return 1;
}

// --- public functions ---

int imperium_realm_can_continue(void)
{
    load_index();
    if (data.index.last_realm <= 0 || !load_realm(data.index.last_realm)) {
        return 0;
    }
    return file_exists(city_save_path(data.realm.id, data.realm.current_city), NOT_LOCALIZED);
}

int imperium_realm_start_new(void)
{
    load_index();
    int realm_id = data.index.next_realm;
    if (!create_realm_directory(realm_id)) {
        log_error("Imperium: unable to create the realm folder", realm_path(realm_id, ""), 0);
        return 0;
    }

    imperium_realm *realm = &data.realm;
    memset(realm, 0, sizeof(imperium_realm));
    data.loaded_realm_id = 0;
    realm->id = realm_id;
    encoding_to_utf8(translation_for(TR_IMPERIUM_REALM_DEFAULT_NAME), realm->name, IMPERIUM_NAME_MAX, 0);
    realm->current_city = 1;
    realm->num_cities = 1;

    imperium_city *rome = &realm->cities[0];
    rome->id = 1;
    rome->region = IMPERIUM_REGION_NONE;
    encoding_to_utf8(translation_for(TR_IMPERIUM_CAPITAL_NAME), rome->name, IMPERIUM_NAME_MAX, 0);
    rome->terrain = IMPERIUM_TERRAIN_RIVER;
    rome->size = IMPERIUM_MAP_SIZE_CAPITAL;
    rome->seed = (uint32_t) time(0);
    rome->status = IMPERIUM_CITY_CAPITAL;

    if (!imperium_random_map_start(rome->terrain, rome->size, rome->seed, IMPERIUM_START_YEAR, ENEMY_0_BARBARIAN)) {
        return 0;
    }
    mark_current_game(realm_id, rome);
    rome->founded_year = game_time_year();
    data.loaded_realm_id = realm_id;
    return imperium_realm_save_current_city();
}

int imperium_realm_continue(void)
{
    if (!imperium_realm_can_continue()) {
        return 0;
    }
    return game_file_load_saved_game(city_save_path(data.realm.id, data.realm.current_city)) == FILE_LOAD_SUCCESS;
}

int imperium_realm_is_active(void)
{
    return get_variable(REALM_VARIABLE) > 0 && get_variable(CITY_VARIABLE) > 0;
}

const imperium_realm *imperium_realm_get_current(void)
{
    if (!imperium_realm_is_active() || !load_realm(get_variable(REALM_VARIABLE))) {
        return 0;
    }
    return &data.realm;
}

int imperium_realm_save_current_city(void)
{
    if (!imperium_realm_get_current()) {
        return 0;
    }
    int city_id = get_variable(CITY_VARIABLE);
    imperium_city *city = find_city(city_id);
    if (!city) {
        log_error("Imperium: the current city is not part of its realm", 0, city_id);
        return 0;
    }
    if (!create_realm_directory(data.realm.id)) {
        return 0;
    }
    city->population = city_population();
    city->soldiers = formation_legion_count_alive_soldiers_by_type(FIGURE_FORT_STANDARD);
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        city->production[r] = campaign_provinces_monthly_production(r);
    }
    data.realm.current_city = city_id;
    // the realm's date is the newest date any of its cities has reached
    if (game_time_year() * 12 + game_time_month() > data.realm.year * 12 + data.realm.month) {
        data.realm.year = game_time_year();
        data.realm.month = game_time_month();
    }

    if (!game_file_io_write_saved_game(city_save_path(data.realm.id, city_id))) {
        log_error("Imperium: unable to save the city", 0, city_id);
        return 0;
    }
    if (!save_realm()) {
        return 0;
    }
    load_index();
    data.index.last_realm = data.realm.id;
    if (data.index.next_realm <= data.realm.id) {
        data.index.next_realm = data.realm.id + 1;
    }
    save_index();
    return 1;
}

void imperium_realm_on_game_saved(const char *filename)
{
    if (!imperium_realm_get_current()) {
        return;
    }
    const char *own_file = city_save_path(data.realm.id, get_variable(CITY_VARIABLE));
    if (filename && strcmp(filename, own_file) == 0) {
        return;
    }
    imperium_realm_save_current_city();
}

int imperium_realm_current_city_id(void)
{
    return imperium_realm_is_active() ? get_variable(CITY_VARIABLE) : 0;
}

const imperium_city *imperium_realm_current_city(void)
{
    if (!imperium_realm_get_current()) {
        return 0;
    }
    return find_city(get_variable(CITY_VARIABLE));
}

imperium_found_result imperium_realm_can_found_outpost(imperium_region region)
{
    if (!imperium_realm_get_current()) {
        return IMPERIUM_FOUND_NOT_IN_REALM;
    }
    if (region < 0 || region >= IMPERIUM_REGION_FREE_MAX) {
        return IMPERIUM_FOUND_NOT_FREE_LAND;
    }
    for (int i = 0; i < data.realm.num_cities; i++) {
        if (data.realm.cities[i].region == (int) region) {
            return IMPERIUM_FOUND_REGION_TAKEN;
        }
    }
    if (data.realm.num_cities >= IMPERIUM_MAX_CITIES) {
        return IMPERIUM_FOUND_MAX_CITIES;
    }
    if (city_finance_treasury() < IMPERIUM_OUTPOST_COST) {
        return IMPERIUM_FOUND_NO_MONEY;
    }
    if (city_population() < OUTPOST_MIN_POPULATION) {
        return IMPERIUM_FOUND_NO_PEOPLE;
    }
    return IMPERIUM_FOUND_OK;
}

/** The current city pays and sends settlers, then the new city is founded and started. */
static int found_city(imperium_region region, int cost, int settlers, imperium_city_status status)
{
    int home_city = get_variable(CITY_VARIABLE);

    city_finance_treasury_add(-cost);
    city_population_remove_for_troop_request(settlers);
    if (!imperium_realm_save_current_city()) {
        return 0;
    }
    int start_year = game_time_year();

    int new_id = 1;
    for (int i = 0; i < data.realm.num_cities; i++) {
        if (data.realm.cities[i].id >= new_id) {
            new_id = data.realm.cities[i].id + 1;
        }
    }
    imperium_city *outpost = &data.realm.cities[data.realm.num_cities++];
    memset(outpost, 0, sizeof(imperium_city));
    outpost->id = new_id;
    outpost->region = region;
    encoding_to_utf8(translation_for(imperium_region_name(region)), outpost->name, IMPERIUM_NAME_MAX, 0);
    outpost->terrain = imperium_region_terrain(region);
    outpost->size = IMPERIUM_MAP_SIZE_OUTPOST;
    outpost->seed = (uint32_t) time(0);
    outpost->status = status;
    outpost->founded_year = start_year;

    int realm_id = data.realm.id;
    if (!imperium_random_map_start(outpost->terrain, outpost->size, outpost->seed, start_year,
        imperium_region_enemy(region))) {
        log_error("Imperium: unable to found the outpost", 0, region);
        data.realm.num_cities--;
        load_city(home_city);
        return 0;
    }
    data.loaded_realm_id = realm_id;
    mark_current_game(realm_id, outpost);
    imperium_outpost_init();
    if (status == IMPERIUM_CITY_WAR_CAMP) {
        imperium_war_init();
    }
    return imperium_realm_save_current_city();
}

int imperium_realm_found_outpost(imperium_region region)
{
    if (imperium_realm_can_found_outpost(region) != IMPERIUM_FOUND_OK) {
        return 0;
    }
    return found_city(region, IMPERIUM_OUTPOST_COST, IMPERIUM_OUTPOST_SETTLERS, IMPERIUM_CITY_OUTPOST);
}

int imperium_realm_start_war(imperium_region region)
{
    if (imperium_war_can_start(region) != IMPERIUM_WAR_START_OK) {
        return 0;
    }
    imperium_city *camp = 0;
    for (int i = 0; i < data.realm.num_cities; i++) {
        if (data.realm.cities[i].region == (int) region) {
            camp = &data.realm.cities[i];
        }
    }
    if (!camp) {
        return found_city(region, IMPERIUM_WAR_COST, IMPERIUM_WAR_SETTLERS, IMPERIUM_CITY_WAR_CAMP);
    }

    // a lost campaign left an outpost in the province: it becomes a war camp again
    int home_city = get_variable(CITY_VARIABLE);
    city_finance_treasury_add(-IMPERIUM_WAR_COST);
    city_population_remove_for_troop_request(IMPERIUM_WAR_SETTLERS);
    if (camp->id == home_city) {
        camp->status = IMPERIUM_CITY_WAR_CAMP;
        imperium_war_init();
        return imperium_realm_save_current_city();
    }
    if (!imperium_realm_save_current_city()) {
        return 0;
    }
    // the camp starts its campaign when it is loaded, see imperium_realm_on_game_loaded()
    camp->status = IMPERIUM_CITY_WAR_CAMP;
    save_realm();
    if (!load_city(camp->id)) {
        camp->status = IMPERIUM_CITY_OUTPOST;
        save_realm();
        load_city(home_city);
        return 0;
    }
    data.realm.current_city = camp->id;
    save_realm();
    return 1;
}

int imperium_realm_switch_to_city(int city_id)
{
    if (!imperium_realm_get_current() || !find_city(city_id)) {
        return 0;
    }
    int current = get_variable(CITY_VARIABLE);
    if (city_id == current) {
        return 1;
    }
    if (!imperium_realm_save_current_city()) {
        return 0;
    }
    if (!load_city(city_id)) {
        load_city(current);
        return 0;
    }
    data.realm.current_city = city_id;
    save_realm();
    return 1;
}

void imperium_realm_on_game_loaded(void)
{
    if (!imperium_realm_get_current()) {
        return;
    }
    // the other cities lived on while this one was not played: catch up with the realm's date
    game_time_set_date_forward(data.realm.year, data.realm.month);
    int city_id = get_variable(CITY_VARIABLE);
    const imperium_city *city = find_city(city_id);
    if (city && city->status == IMPERIUM_CITY_WAR_CAMP && !imperium_war_is_active()) {
        // a new campaign was started from another city
        imperium_war_init();
    }
    if (city && data.realm.current_city != city_id) {
        data.realm.current_city = city_id;
        save_realm();
    }
}

int imperium_realm_province_count(void)
{
    if (!imperium_realm_get_current()) {
        return 0;
    }
    return data.realm.num_cities > 0 ? data.realm.num_cities - 1 : 0;
}

const campaign_province *imperium_realm_province_get(int index)
{
    if (!imperium_realm_get_current() || index < 0) {
        return 0;
    }
    int current = get_variable(CITY_VARIABLE);
    for (int i = 0; i < data.realm.num_cities; i++) {
        const imperium_city *city = &data.realm.cities[i];
        if (city->id == current) {
            continue;
        }
        if (index-- == 0) {
            campaign_province *province = &data.provinces[i];
            memset(province, 0, sizeof(campaign_province));
            province->scenario_id = city->id;
            snprintf(province->name, PROVINCE_NAME_MAX, "%s", city->name);
            province->population = city->population;
            province->soldiers = city->soldiers;
            memcpy(province->production, city->production, sizeof(province->production));
            return province;
        }
    }
    return 0;
}

void imperium_realm_change_province(int city_id, int percent)
{
    if (!imperium_realm_get_current() || city_id == get_variable(CITY_VARIABLE)) {
        return;
    }
    imperium_city *city = find_city(city_id);
    if (!city) {
        return;
    }
    city->population = city->population * (100 + percent) / 100;
    city->soldiers = city->soldiers * (100 + percent) / 100;
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        city->production[r] = city->production[r] * (100 + percent) / 100;
    }
    save_realm();
}

void imperium_realm_set_current_city_status(imperium_city_status status)
{
    if (!imperium_realm_get_current()) {
        return;
    }
    imperium_city *city = find_city(get_variable(CITY_VARIABLE));
    if (city && city->status != status) {
        city->status = status;
        save_realm();
    }
}
