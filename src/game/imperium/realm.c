#include "realm.h"

#include "building/warehouse.h"
#include "city/figures.h"
#include "city/finance.h"
#include "city/population.h"
#include "core/buffer.h"
#include "core/dir.h"
#include "core/encoding.h"
#include "core/file.h"
#include "core/image.h"
#include "core/log.h"
#include "core/xml_exporter.h"
#include "core/xml_parser.h"
#include "figure/figure.h"
#include "figure/formation.h"
#include "game/file.h"
#include "game/file_io.h"
#include "game/imperium/empire_map.h"
#include "game/imperium/outpost.h"
#include "game/imperium/shared_realm.h"
#include "game/imperium/war.h"
#include "game/resource.h"
#include "game/system.h"
#include "game/time.h"
#include "platform/file_manager.h"
#include "scenario/custom_variable.h"
#include "scenario/editor.h"
#include "scenario/invasion.h"
#include "scenario/property.h"
#include "translation/translation.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define INDEX_FILE "imperium.xml"
#define OUTPOST_MIN_POPULATION (2 * IMPERIUM_OUTPOST_SETTLERS)
#define REALM_FILE "realm.xml"
#define SHARED_INDEX_FILE "shared.txt"
#define MAX_SHARED_REALMS 16
#define SHARED_CHECK_SECONDS 5
#define SHARED_CITY_ID_BASE 100
#define INBOX_REST_MAX 1024

static const uint8_t REALM_VARIABLE[] = "imperium_realm";
static const uint8_t CITY_VARIABLE[] = "imperium_city";

typedef struct {
    int id;
    int last_city;
    char folder[FILE_NAME_MAX]; /**< Ends with a slash */
} shared_entry;

static struct {
    imperium_realm realm;
    int loaded_realm_id;
    struct {
        int last_realm;
        int next_realm;
    } index;
    struct {
        char player[IMPERIUM_PLAYER_NAME_MAX];
        shared_entry realms[MAX_SHARED_REALMS];
        int num_realms;
    } shared;
    struct {
        int realm_id;
        int city_id;
        time_t last_check;
        int save_requested;
        int inbox_requested;
        char lost_to[IMPERIUM_PLAYER_NAME_MAX];
    } lock;
    struct {
        imperium_notice items[8];
        int count;
        int entries_waiting; /**< Whether entries stayed in the inbox because there was no room for their notice */
    } notices;
    struct {
        int city_id[IMPERIUM_MAX_CITIES];
        int loads[IMPERIUM_MAX_CITIES][RESOURCE_MAX];
    } exports; /**< Goods sold to other cities of the realm since the city was saved last */
    int deliveries_received;
    int local_deliveries_pending;
    int expected_realm_id; /**< Realm id that a city loaded from a shared folder belongs to */
    int loading_city;      /**< Whether we are loading a city ourselves */
    char shared_version[64];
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

static void load_shared_index(void);
static void send_exports(void);
static void receive_local_deliveries(void);

static shared_entry *find_shared(int realm_id)
{
    load_shared_index();
    for (int i = 0; i < data.shared.num_realms; i++) {
        if (data.shared.realms[i].id == realm_id) {
            return &data.shared.realms[i];
        }
    }
    return 0;
}

static const char *shared_city_path(const shared_entry *entry, int city_id, const char *extension)
{
    char file[48];
    snprintf(file, sizeof(file), "cities/city%d.%s", city_id, extension);
    return imperium_shared_path(entry->folder, file);
}

static const char *city_save_path(int realm_id, int city_id)
{
    const shared_entry *entry = find_shared(realm_id);
    if (entry) {
        return shared_city_path(entry, city_id, "svx");
    }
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

/** Whether the quote ends an attribute: another attribute or the end of the tag follows. */
static int is_closing_quote(const char *quote, const char *end)
{
    const char *pos = quote + 1;
    while (pos < end && (*pos == ' ' || *pos == '\r' || *pos == '\n' || *pos == '\t')) {
        pos++;
    }
    if (pos >= end || *pos == '>' || *pos == '/' || *pos == '?') {
        return 1;
    }
    if (pos == quote + 1) {
        return 0;
    }
    const char *name = pos;
    while (pos < end && ((*pos >= 'a' && *pos <= 'z') || *pos == '_')) {
        pos++;
    }
    return pos > name && end - pos >= 2 && pos[0] == '=' && pos[1] == '"';
}

/**
 * Names with quotes used to be written as they are, which made the whole realm unreadable. Turns such quotes into
 * apostrophes, so realms that were saved that way can be played again. Correct files stay as they are.
 */
static void repair_quotes(char *xml_data, size_t length)
{
    const char *end = xml_data + length;
    int in_value = 0;
    for (char *pos = xml_data; pos < end; pos++) {
        if (*pos != '"') {
            continue;
        }
        if (!in_value) {
            in_value = 1;
        } else if (is_closing_quote(pos, end)) {
            in_value = 0;
        } else {
            *pos = '\'';
        }
    }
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
    repair_quotes(xml_data, length);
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
    if (data.index.next_realm <= data.index.last_realm && !find_shared(data.index.last_realm)) {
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

// --- shared.txt: the shared realms of this computer and the name of the player ---

static int shared_index_loaded;

static void load_shared_index(void)
{
    if (shared_index_loaded) {
        return;
    }
    shared_index_loaded = 1;
    data.shared.num_realms = 0;
    data.shared.player[0] = 0;
    FILE *fp = file_open(base_path(SHARED_INDEX_FILE), "rb");
    if (!fp) {
        return;
    }
    char line[FILE_NAME_MAX + 64];
    while (fgets(line, sizeof(line), fp)) {
        line[strcspn(line, "\r\n")] = 0;
        if (strncmp(line, "player=", 7) == 0) {
            snprintf(data.shared.player, IMPERIUM_PLAYER_NAME_MAX, "%s", line + 7);
        } else if (strncmp(line, "realm=", 6) == 0 && data.shared.num_realms < MAX_SHARED_REALMS) {
            shared_entry *entry = &data.shared.realms[data.shared.num_realms];
            int offset = 0;
            if (sscanf(line + 6, "%d %d %n", &entry->id, &entry->last_city, &offset) == 2 && offset > 0 &&
                entry->id > 0 && line[6 + offset]) {
                snprintf(entry->folder, FILE_NAME_MAX, "%s", line + 6 + offset);
                data.shared.num_realms++;
            }
        }
    }
    file_close(fp);
}

static void save_shared_index(void)
{
    char path[FILE_NAME_MAX];
    snprintf(path, FILE_NAME_MAX, "%simperium", savegame_dir());
    platform_file_manager_create_directory(path, savegame_dir(), 1);
    FILE *fp = file_open(base_path(SHARED_INDEX_FILE), "wb");
    if (!fp) {
        log_error("Imperium: unable to write", base_path(SHARED_INDEX_FILE), 0);
        return;
    }
    fprintf(fp, "player=%s\n", data.shared.player);
    for (int i = 0; i < data.shared.num_realms; i++) {
        const shared_entry *entry = &data.shared.realms[i];
        fprintf(fp, "realm=%d %d %s\n", entry->id, entry->last_city, entry->folder);
    }
    file_close(fp);
}

static shared_entry *add_shared(int realm_id, const char *folder)
{
    shared_entry *entry = find_shared(realm_id);
    if (!entry) {
        if (data.shared.num_realms >= MAX_SHARED_REALMS) {
            // forget the oldest shared realm
            memmove(&data.shared.realms[0], &data.shared.realms[1],
                (MAX_SHARED_REALMS - 1) * sizeof(shared_entry));
            data.shared.num_realms--;
        }
        entry = &data.shared.realms[data.shared.num_realms++];
        memset(entry, 0, sizeof(shared_entry));
        entry->id = realm_id;
    }
    snprintf(entry->folder, FILE_NAME_MAX, "%s", folder);
    return entry;
}

/** The folder as chosen by the player, with forward slashes and a slash at the end. */
static void normalize_folder(const char *folder, char *dst)
{
    snprintf(dst, FILE_NAME_MAX - 1, "%s", folder);
    for (char *c = dst; *c; c++) {
        if (*c == '\\') {
            *c = '/';
        }
    }
    size_t length = strlen(dst);
    if (length && dst[length - 1] != '/') {
        dst[length] = '/';
        dst[length + 1] = 0;
    }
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
    data.shared_version[0] = 0;
    copy_attribute_text("version", data.shared_version, sizeof(data.shared_version));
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
    city->year = xml_parser_get_attribute_int("year");
    city->month = xml_parser_get_attribute_int("month");
    copy_attribute_text("player", city->last_player, IMPERIUM_PLAYER_NAME_MAX);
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

static const xml_parser_element CITY_ELEMENTS[] = {
    { "city", xml_start_city },
    { "produces", xml_start_produces, 0, "city" }
};

static imperium_city *find_city(int city_id)
{
    for (int i = 0; i < data.realm.num_cities; i++) {
        if (data.realm.cities[i].id == city_id) {
            return &data.realm.cities[i];
        }
    }
    return 0;
}

static void apply_percent(imperium_city *city, int percent)
{
    city->population = city->population * (100 + percent) / 100;
    city->soldiers = city->soldiers * (100 + percent) / 100;
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        city->production[r] = city->production[r] * (100 + percent) / 100;
    }
}

/**
 * Year 0, month 0 means "no date yet": every city starts before Christ (IMPERIUM_START_YEAR), so a realm
 * date of 0 would move every city some 300 years forward when it is loaded.
 */
static int has_date(int year, int month)
{
    return year != 0 || month != 0;
}

/** Whether a date is newer than another one, or the other one is no date yet. No date is never newer. */
static int is_newer_date(int year, int month, int than_year, int than_month)
{
    if (!has_date(year, month)) {
        return 0;
    }
    if (!has_date(than_year, than_month)) {
        return 1;
    }
    return year * 12 + month > than_year * 12 + than_month;
}

// --- shared realm: one file per city ---

static struct {
    int ids[IMPERIUM_MAX_CITIES];
    int num_ids;
} city_listing;

static void add_listed_city(int city_id)
{
    if (city_listing.num_ids < IMPERIUM_MAX_CITIES) {
        city_listing.ids[city_listing.num_ids++] = city_id;
    }
}

static int compare_city_ids(const void *a, const void *b)
{
    return ((const imperium_city *) a)->id - ((const imperium_city *) b)->id;
}

/** Fills in who plays the cities, other than us. */
static void read_locks(const shared_entry *entry)
{
    for (int i = 0; i < data.realm.num_cities; i++) {
        imperium_city *city = &data.realm.cities[i];
        imperium_shared_lock lock;
        city->played_by[0] = 0;
        if (imperium_shared_city_played_by_other(entry->folder, city->id, data.shared.player, &lock)) {
            snprintf(city->played_by, IMPERIUM_PLAYER_NAME_MAX, "%s", lock.player);
        }
    }
}

static int holds_lock(int realm_id, int city_id);

static imperium_city *inbox_city;

static void apply_pending_entry(const char *path, const char *text)
{
    (void) path;
    char type[16];
    if (inbox_city && imperium_shared_entry_text(text, "type", type, sizeof(type)) && strcmp(type, "crisis") == 0) {
        apply_percent(inbox_city, imperium_shared_entry_int(text, "percent", 0));
    }
}

/**
 * Crises of other players change a city that nobody plays only through its inbox: until somebody plays it
 * again, the realm shows the city as if they had happened.
 */
static void apply_pending_crises(const shared_entry *entry)
{
    for (int i = 0; i < data.realm.num_cities; i++) {
        imperium_city *city = &data.realm.cities[i];
        if (city->played_by[0] || holds_lock(entry->id, city->id)) {
            continue;
        }
        inbox_city = city;
        imperium_shared_inbox_read(entry->folder, imperium_shared_city_box(city->id), apply_pending_entry);
    }
    inbox_city = 0;
}

static int load_shared_realm(const shared_entry *entry)
{
    memset(&data.realm, 0, sizeof(data.realm));
    data.loaded_realm_id = 0;
    if (!parse_file(imperium_shared_path(entry->folder, REALM_FILE), REALM_ELEMENTS, 3)) {
        log_error("Imperium: unable to read the shared realm", entry->folder, entry->id);
        return 0;
    }
    // realm.xml has no cities: every city has a file of its own
    data.realm.num_cities = 0;
    city_listing.num_ids = 0;
    imperium_shared_list_cities(entry->folder, add_listed_city);
    for (int i = 0; i < city_listing.num_ids; i++) {
        int before = data.realm.num_cities;
        parse_file(shared_city_path(entry, city_listing.ids[i], "xml"), CITY_ELEMENTS, 2);
        if (data.realm.num_cities > before && data.realm.cities[before].id != city_listing.ids[i]) {
            data.realm.num_cities = before; // a file that does not describe its own city
        }
    }
    qsort(data.realm.cities, data.realm.num_cities, sizeof(imperium_city), compare_city_ids);
    data.realm.year = 0;
    data.realm.month = 0;
    for (int i = 0; i < data.realm.num_cities; i++) {
        const imperium_city *city = &data.realm.cities[i];
        if (is_newer_date(city->year, city->month, data.realm.year, data.realm.month)) {
            data.realm.year = city->year;
            data.realm.month = city->month;
        }
    }
    data.realm.id = entry->id;
    data.realm.shared = 1;
    data.realm.current_city = entry->last_city;
    read_locks(entry);
    apply_pending_crises(entry);
    data.loaded_realm_id = entry->id;
    return 1;
}

static int write_city_file(const shared_entry *entry, const imperium_city *city)
{
    static uint8_t buf_data[1024 + RESOURCE_MAX * 64];
    buffer buf;
    buffer_init(&buf, buf_data, sizeof(buf_data));
    xml_exporter_init(&buf, "imperium_city");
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
    xml_exporter_add_attribute_int("year", city->year);
    xml_exporter_add_attribute_int("month", city->month);
    if (city->last_player[0]) {
        xml_exporter_add_attribute_text("player", city->last_player);
    }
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
    return imperium_shared_write_file(shared_city_path(entry, city->id, "xml"), buf.data, buf.index);
}

static int write_shared_realm_file(const shared_entry *entry)
{
    uint8_t buf_data[1024];
    buffer buf;
    buffer_init(&buf, buf_data, sizeof(buf_data));
    xml_exporter_init(&buf, "imperium_realm");
    xml_exporter_new_element("realm");
    xml_exporter_add_attribute_int("id", entry->id);
    xml_exporter_add_attribute_text("name", data.realm.name);
    xml_exporter_add_attribute_text("version", system_version());
    xml_exporter_close_element();
    return imperium_shared_write_file(imperium_shared_path(entry->folder, REALM_FILE), buf.data, buf.index);
}

static int holds_lock(int realm_id, int city_id)
{
    return data.lock.city_id && data.lock.realm_id == realm_id && data.lock.city_id == city_id;
}

static imperium_shared_lock_result take_lock(const shared_entry *entry, int city_id)
{
    if (holds_lock(entry->id, city_id)) {
        return IMPERIUM_SHARED_LOCK_OK;
    }
    imperium_shared_lock_result result = imperium_shared_lock_acquire(entry->folder, city_id, data.shared.player);
    if (result == IMPERIUM_SHARED_LOCK_OK) {
        data.lock.realm_id = entry->id;
        data.lock.city_id = city_id;
        data.lock.last_check = time(0);
        data.lock.save_requested = 0;
        data.lock.inbox_requested = 1;
    }
    return result;
}

static void drop_lock(void)
{
    if (!data.lock.city_id) {
        return;
    }
    const shared_entry *entry = find_shared(data.lock.realm_id);
    if (entry) {
        imperium_shared_lock_release(entry->folder, data.lock.city_id, data.shared.player);
    }
    data.lock.city_id = 0;
    data.lock.realm_id = 0;
    data.lock.save_requested = 0;
}

// --- loading and saving the realm ---

static int load_realm(int realm_id)
{
    if (data.loaded_realm_id == realm_id && realm_id > 0) {
        return 1;
    }
    const shared_entry *entry = find_shared(realm_id);
    if (entry) {
        return load_shared_realm(entry);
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

/**
 * Writes what the realm knows. A shared realm writes only the file of the city we hold the lock of.
 */
static int save_realm(void)
{
    const imperium_realm *realm = &data.realm;
    if (realm->shared) {
        const shared_entry *entry = find_shared(realm->id);
        const imperium_city *city = data.lock.city_id ? find_city(data.lock.city_id) : 0;
        if (!entry || !city || !holds_lock(realm->id, city->id)) {
            return 0;
        }
        return write_city_file(entry, city);
    }
    static uint8_t buf_data[1024 + IMPERIUM_MAX_CITIES * (1024 + RESOURCE_MAX * 64)];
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

/** A shared realm remembers the city the player played last on this computer. */
static void remember_shared_city(int city_id)
{
    shared_entry *entry = find_shared(data.realm.id);
    if (entry && entry->last_city != city_id) {
        entry->last_city = city_id;
        save_shared_index();
    }
    data.realm.current_city = city_id;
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
    // a saved game copied into a shared folder still carries the id of the realm it came from
    data.expected_realm_id = data.realm.shared ? data.realm.id : 0;
    data.loading_city = 1;
    int result = game_file_load_saved_game(path) == FILE_LOAD_SUCCESS;
    data.loading_city = 0;
    data.expected_realm_id = 0;
    if (!result) {
        log_error("Imperium: unable to load city", path, city_id);
        return 0;
    }
    return 1;
}

static int new_shared_realm_id(void)
{
    uint32_t value = (uint32_t) time(0) * 2654435761u ^ ((uint32_t) rand() << 8) ^ (uint32_t) rand();
    return 100000000 + (int) (value % 1900000000u);
}

// --- public functions ---

int imperium_realm_can_continue(void)
{
    load_index();
    if (data.index.last_realm <= 0) {
        return 0;
    }
    if (find_shared(data.index.last_realm)) {
        return 1;
    }
    if (!load_realm(data.index.last_realm)) {
        return 0;
    }
    return file_exists(city_save_path(data.realm.id, data.realm.current_city), NOT_LOCALIZED);
}

int imperium_realm_start_new(const char *name_utf8)
{
    load_index();
    int realm_id = data.index.next_realm;
    // never overwrite a realm whose index entry got lost
    while (file_exists(realm_path(realm_id, REALM_FILE), NOT_LOCALIZED)) {
        realm_id++;
    }
    if (!create_realm_directory(realm_id)) {
        log_error("Imperium: unable to create the realm folder", realm_path(realm_id, ""), 0);
        return 0;
    }

    memset(&data.exports, 0, sizeof(data.exports));
    imperium_realm *realm = &data.realm;
    memset(realm, 0, sizeof(imperium_realm));
    data.loaded_realm_id = 0;
    realm->id = realm_id;
    if (name_utf8 && *name_utf8) {
        snprintf(realm->name, IMPERIUM_NAME_MAX, "%s", name_utf8);
    } else {
        encoding_to_utf8(translation_for(TR_IMPERIUM_REALM_DEFAULT_NAME), realm->name, IMPERIUM_NAME_MAX, 0);
    }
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

    if (!imperium_random_map_start(rome->terrain, rome->size, rome->seed, 0, IMPERIUM_START_YEAR,
        ENEMY_0_BARBARIAN)) {
        return 0;
    }
    mark_current_game(realm_id, rome);
    rome->founded_year = game_time_year();
    data.loaded_realm_id = realm_id;
    imperium_empire_map_sync();
    return imperium_realm_save_current_city();
}

int imperium_realm_continue(void)
{
    if (!imperium_realm_can_continue() || find_shared(data.index.last_realm)) {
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

/** Writes the saved game of a city of a shared realm next to its file first, then moves it into place. */
static int write_shared_saved_game(const shared_entry *entry, int city_id)
{
    char tmp_file[48];
    snprintf(tmp_file, sizeof(tmp_file), "cities/city%d-new.svx", city_id);
    char tmp_path[FILE_NAME_MAX];
    snprintf(tmp_path, FILE_NAME_MAX, "%s", imperium_shared_path(entry->folder, tmp_file));
    if (!game_file_io_write_saved_game(tmp_path)) {
        return 0;
    }
    return imperium_shared_replace_file(tmp_path, shared_city_path(entry, city_id, "svx"));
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
    const shared_entry *entry = data.realm.shared ? find_shared(data.realm.id) : 0;
    if (data.realm.shared) {
        if (!entry || !holds_lock(data.realm.id, city_id)) {
            log_error("Imperium: not saving a shared city without its lock", 0, city_id);
            return 0;
        }
    } else if (!create_realm_directory(data.realm.id)) {
        return 0;
    }
    city->population = city_population();
    city->soldiers = formation_legion_count_alive_soldiers_by_type(FIGURE_FORT_STANDARD);
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        city->production[r] = campaign_provinces_monthly_production(r);
    }
    city->year = game_time_year();
    city->month = game_time_month();
    if (entry) {
        snprintf(city->last_player, IMPERIUM_PLAYER_NAME_MAX, "%s", data.shared.player);
    }
    data.realm.current_city = city_id;
    // the realm's date is the newest date any of its cities has reached
    if (is_newer_date(game_time_year(), game_time_month(), data.realm.year, data.realm.month)) {
        data.realm.year = game_time_year();
        data.realm.month = game_time_month();
    }

    if (entry) {
        if (!write_shared_saved_game(entry, city_id)) {
            log_error("Imperium: unable to save the shared city", 0, city_id);
            return 0;
        }
    } else if (!game_file_io_write_saved_game(city_save_path(data.realm.id, city_id))) {
        log_error("Imperium: unable to save the city", 0, city_id);
        return 0;
    }
    if (!save_realm()) {
        return 0;
    }
    // what was sold to other cities of the realm leaves only now that the city is saved without it
    send_exports();
    if (entry) {
        remember_shared_city(city_id);
    }
    load_index();
    data.index.last_realm = data.realm.id;
    if (!data.realm.shared && data.index.next_realm <= data.realm.id) {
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

/**
 * In a shared realm we give up the lock of the city we play and take the lock of another one.
 * If that fails, we take our own city back.
 * @return 1 if we hold the lock of the other city
 */
static int move_lock(const shared_entry *entry, int from_city, int to_city)
{
    drop_lock();
    if (take_lock(entry, to_city) == IMPERIUM_SHARED_LOCK_OK) {
        return 1;
    }
    take_lock(entry, from_city);
    return 0;
}

/** After a failed attempt to leave a city of a shared realm: back to it, the money is given back. */
static void return_to_city(const shared_entry *entry, int city_id, int refund)
{
    if (entry && !holds_lock(entry->id, city_id)) {
        drop_lock();
        take_lock(entry, city_id);
    }
    if (load_city(city_id) && refund) {
        city_finance_treasury_add(refund);
        imperium_realm_save_current_city();
    }
}

/** The current city pays and sends settlers, then the new city is founded and started. */
static int found_city(imperium_region region, int cost, int settlers, imperium_city_status status)
{
    int home_city = get_variable(CITY_VARIABLE);
    const shared_entry *entry = data.realm.shared ? find_shared(data.realm.id) : 0;

    int new_id = 1;
    if (entry) {
        // ids that two players founding at the same time can never both choose
        new_id = SHARED_CITY_ID_BASE + region;
        if (find_city(new_id) ||
            imperium_shared_city_played_by_other(entry->folder, new_id, data.shared.player, 0)) {
            return 0;
        }
    } else {
        for (int i = 0; i < data.realm.num_cities; i++) {
            if (data.realm.cities[i].id >= new_id) {
                new_id = data.realm.cities[i].id + 1;
            }
        }
    }

    city_finance_treasury_add(-cost);
    city_population_remove_for_troop_request(settlers);
    if (!imperium_realm_save_current_city()) {
        city_finance_treasury_add(cost);
        return 0;
    }
    if (entry && !move_lock(entry, home_city, new_id)) {
        return_to_city(entry, home_city, cost);
        return 0;
    }
    int start_year = game_time_year();
    int start_month = game_time_month();
    // every city of a terrain gets the next landscape variant, so that no two look alike
    int variant = 0;
    for (int i = 0; i < data.realm.num_cities; i++) {
        if (data.realm.cities[i].terrain == imperium_region_terrain(region)) {
            variant++;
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
    if (!imperium_random_map_start(outpost->terrain, outpost->size, outpost->seed, variant, start_year,
        imperium_region_enemy(region))) {
        log_error("Imperium: unable to found the outpost", 0, region);
        data.realm.num_cities--;
        return_to_city(entry, home_city, cost);
        return 0;
    }
    imperium_random_map_remove_lacking_resources(region);
    // maps start in January, but the realm is already further on
    game_time_set_date_forward(start_year, start_month);
    data.loaded_realm_id = realm_id;
    mark_current_game(realm_id, outpost);
    imperium_outpost_init();
    if (status == IMPERIUM_CITY_WAR_CAMP) {
        imperium_war_init();
    }
    imperium_empire_map_sync();
    return imperium_realm_save_current_city();
}

int imperium_realm_found_outpost(imperium_region region)
{
    imperium_realm_refresh();
    if (imperium_realm_can_found_outpost(region) != IMPERIUM_FOUND_OK) {
        return 0;
    }
    return found_city(region, IMPERIUM_OUTPOST_COST, IMPERIUM_OUTPOST_SETTLERS, IMPERIUM_CITY_OUTPOST);
}

int imperium_realm_start_war(imperium_region region)
{
    imperium_realm_refresh();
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
    const shared_entry *entry = data.realm.shared ? find_shared(data.realm.id) : 0;
    if (entry && camp->id != home_city && camp->played_by[0]) {
        return 0;
    }
    city_finance_treasury_add(-IMPERIUM_WAR_COST);
    city_population_remove_for_troop_request(IMPERIUM_WAR_SETTLERS);
    if (camp->id == home_city) {
        camp->status = IMPERIUM_CITY_WAR_CAMP;
        imperium_war_init();
        return imperium_realm_save_current_city();
    }
    if (!imperium_realm_save_current_city()) {
        city_finance_treasury_add(IMPERIUM_WAR_COST);
        return 0;
    }
    if (entry) {
        if (!move_lock(entry, home_city, camp->id)) {
            return_to_city(entry, home_city, IMPERIUM_WAR_COST);
            return 0;
        }
        // the camp starts its campaign when it is loaded, see imperium_realm_on_game_loaded()
        int camp_id = camp->id;
        camp->status = IMPERIUM_CITY_WAR_CAMP;
        if (!load_city(camp_id)) {
            camp = find_city(camp_id);
            if (camp) {
                camp->status = IMPERIUM_CITY_OUTPOST;
            }
            return_to_city(entry, home_city, IMPERIUM_WAR_COST);
            return 0;
        }
        return imperium_realm_save_current_city();
    }
    // the camp starts its campaign when it is loaded, see imperium_realm_on_game_loaded()
    camp->status = IMPERIUM_CITY_WAR_CAMP;
    save_realm();
    if (!load_city(camp->id)) {
        camp->status = IMPERIUM_CITY_OUTPOST;
        save_realm();
        return_to_city(0, home_city, IMPERIUM_WAR_COST);
        return 0;
    }
    data.realm.current_city = camp->id;
    save_realm();
    return 1;
}

static void consume_entry(const char *path, const char *text)
{
    char type[16];
    if (imperium_shared_entry_text(text, "type", type, sizeof(type)) && strcmp(type, "crisis") == 0) {
        // the city is played again: its own numbers replace what the crisis did to the province
        imperium_shared_inbox_remove(path);
    }
}

/** Works through what other players sent to the city we just opened. */
static void consume_inbox(const shared_entry *entry, int city_id)
{
    imperium_shared_inbox_read(entry->folder, imperium_shared_city_box(city_id), consume_entry);
}

imperium_switch_result imperium_realm_switch_to_city(int city_id)
{
    if (!imperium_realm_get_current()) {
        return IMPERIUM_SWITCH_FAILED;
    }
    imperium_realm_refresh();
    const imperium_city *target = find_city(city_id);
    if (!target) {
        return IMPERIUM_SWITCH_FAILED;
    }
    int current = get_variable(CITY_VARIABLE);
    if (city_id == current) {
        return IMPERIUM_SWITCH_OK;
    }
    const shared_entry *entry = data.realm.shared ? find_shared(data.realm.id) : 0;
    if (entry && target->played_by[0]) {
        return IMPERIUM_SWITCH_TAKEN;
    }
    if (!imperium_realm_save_current_city()) {
        return IMPERIUM_SWITCH_FAILED;
    }
    if (entry && !move_lock(entry, current, city_id)) {
        return IMPERIUM_SWITCH_TAKEN;
    }
    if (!load_city(city_id)) {
        return_to_city(entry, current, 0);
        return IMPERIUM_SWITCH_FAILED;
    }
    if (entry) {
        remember_shared_city(city_id);
    } else {
        data.realm.current_city = city_id;
        save_realm();
    }
    return IMPERIUM_SWITCH_OK;
}

/** Cities founded with older versions got the wrong people as their enemy. */
static void correct_enemy(const imperium_city *city)
{
    int enemy_id = scenario_invasion_enemy_id_for_type(imperium_region_enemy(city->region));
    if (city->status == IMPERIUM_CITY_CAPITAL || city->region < 0 || scenario_property_enemy() == enemy_id ||
        city_figures_total_invading_enemies() > 0) {
        return;
    }
    scenario_editor_set_enemy(enemy_id);
    image_load_enemy(enemy_id);
}

void imperium_realm_on_game_loaded(void)
{
    // goods sold since the last save are back in the warehouses of the loaded game
    memset(&data.exports, 0, sizeof(data.exports));
    data.local_deliveries_pending = 0;
    data.notices.entries_waiting = 0;
    if (data.expected_realm_id && imperium_realm_is_active()) {
        set_variable(REALM_VARIABLE, data.expected_realm_id);
    }
    data.expected_realm_id = 0;
    if (!imperium_realm_get_current()) {
        return;
    }
    int city_id = get_variable(CITY_VARIABLE);
    const imperium_city *city = find_city(city_id);
    if (data.realm.shared) {
        const shared_entry *entry = find_shared(data.realm.id);
        if (data.lock.city_id && !holds_lock(data.realm.id, city_id)) {
            drop_lock();
        }
        if (!city || !entry || take_lock(entry, city_id) != IMPERIUM_SHARED_LOCK_OK) {
            // somebody else plays the city: this copy is played as an ordinary game
            log_info("Imperium: the city of the shared realm is played elsewhere, loaded as a normal game", 0, city_id);
            set_variable(REALM_VARIABLE, 0);
            set_variable(CITY_VARIABLE, 0);
            return;
        }
        remember_shared_city(city_id);
        consume_inbox(entry, city_id);
    }
    // the other cities lived on while this one was not played: catch up with the realm's date
    if (has_date(data.realm.year, data.realm.month)) {
        game_time_set_date_forward(data.realm.year, data.realm.month);
    }
    if (!data.realm.shared && city && data.realm.current_city != city_id) {
        data.realm.current_city = city_id;
        save_realm();
    }
    if (city) {
        correct_enemy(city);
        imperium_war_sync_with_realm();
        imperium_empire_map_sync();
        // the city is not fully set up yet: the goods are put into the warehouses on the first update
        data.local_deliveries_pending = !data.realm.shared;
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
    if (data.realm.shared) {
        // only the player of a city writes its file: the change goes into its inbox
        const shared_entry *entry = find_shared(data.realm.id);
        if (!entry || city->played_by[0]) {
            return;
        }
        char text[64];
        snprintf(text, sizeof(text), "type=crisis\npercent=%d\n", percent);
        if (imperium_shared_inbox_put(entry->folder, imperium_shared_city_box(city_id), data.shared.player, text)) {
            apply_percent(city, percent);
        }
        return;
    }
    apply_percent(city, percent);
    save_realm();
}

int imperium_realm_province_is_free(int city_id)
{
    if (!imperium_realm_get_current()) {
        return 0;
    }
    const imperium_city *city = find_city(city_id);
    return city && !city->played_by[0];
}

int imperium_realm_delivery_share(void)
{
    static time_t last_count;
    static int players = 1;
    if (!imperium_realm_get_current() || !data.realm.shared) {
        return 1;
    }
    const shared_entry *entry = find_shared(data.realm.id);
    if (entry && time(0) - last_count >= SHARED_CHECK_SECONDS) {
        players = imperium_shared_count_players(entry->folder);
        last_count = time(0);
    }
    return players > 0 ? players : 1;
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

// --- shared realms ---

const char *imperium_realm_player_name(void)
{
    load_shared_index();
    return data.shared.player;
}

void imperium_realm_set_player_name(const char *name_utf8)
{
    load_shared_index();
    snprintf(data.shared.player, IMPERIUM_PLAYER_NAME_MAX, "%s", name_utf8 ? name_utf8 : "");
    // the name is written into text files line by line
    data.shared.player[strcspn(data.shared.player, "\r\n")] = 0;
    save_shared_index();
}

int imperium_realm_last_is_shared(void)
{
    load_index();
    return data.index.last_realm > 0 && find_shared(data.index.last_realm) != 0;
}

// --- finding and preparing shared folders ---

static int has_realm_file(const char *folder)
{
    return imperium_shared_file_exists(imperium_shared_path(folder, REALM_FILE));
}

static struct {
    char base[FILE_NAME_MAX];
    char found[FILE_NAME_MAX];
    int realms;
    int entries;
} folder_search;

static int search_sub_folder(const char *name, long modified)
{
    (void) modified;
    char candidate[FILE_NAME_MAX];
    snprintf(candidate, FILE_NAME_MAX, "%s%s/", folder_search.base, name);
    if (has_realm_file(candidate)) {
        if (!folder_search.realms) {
            snprintf(folder_search.found, FILE_NAME_MAX, "%s", candidate);
        }
        folder_search.realms++;
    }
    return LIST_CONTINUE;
}

/** The folder above a folder that ends with a slash, or an empty text for the root. */
static void parent_folder(const char *folder, char *dst)
{
    snprintf(dst, FILE_NAME_MAX, "%s", folder);
    size_t length = strlen(dst);
    if (length && dst[length - 1] == '/') {
        dst[--length] = 0;
    }
    char *slash = strrchr(dst, '/');
    if (slash) {
        slash[1] = 0;
    } else {
        dst[0] = 0;
    }
}

/**
 * Finds the realm a player means when choosing a folder: the folder itself, the folder of the realm when a
 * folder inside it was chosen (e.g. "cities"), or the only realm in a folder below the chosen one.
 * @param dst Filled with the folder of the realm, normalized
 * @return The number of realms found: 0, 1 or more
 */
static int find_realm_folder(const char *chosen, char *dst)
{
    normalize_folder(chosen, dst);
    if (has_realm_file(dst)) {
        return 1;
    }
    char parent[FILE_NAME_MAX];
    parent_folder(dst, parent);
    if (parent[0] && has_realm_file(parent)) {
        snprintf(dst, FILE_NAME_MAX, "%s", parent);
        return 1;
    }
    snprintf(folder_search.base, FILE_NAME_MAX, "%s", dst);
    folder_search.realms = 0;
    platform_file_manager_list_directory_contents(dst, TYPE_DIR, 0, search_sub_folder);
    if (folder_search.realms == 1) {
        snprintf(dst, FILE_NAME_MAX, "%s", folder_search.found);
    }
    return folder_search.realms;
}

static int count_entry(const char *name, long modified)
{
    (void) modified;
    // files that the operating system puts into every folder do not count
    if (name[0] != '.' && platform_file_manager_compare_filename(name, "desktop.ini") != 0) {
        folder_search.entries++;
    }
    return LIST_CONTINUE;
}

static int folder_is_empty(const char *folder)
{
    folder_search.entries = 0;
    platform_file_manager_list_directory_contents(folder, TYPE_FILE | TYPE_DIR, 0, count_entry);
    return folder_search.entries == 0;
}

/** A name for the folder of the realm: its name without the characters that folder names cannot hold. */
static void realm_folder_name(char *dst, size_t dst_size)
{
    size_t length = 0;
    for (const char *c = data.realm.name; *c && length + 1 < dst_size; c++) {
        if ((unsigned char) *c >= 0x20 && !strchr("/\\:*?\"<>|", *c)) {
            dst[length++] = *c;
        }
    }
    // Windows does not allow spaces or dots at the end
    while (length && (dst[length - 1] == ' ' || dst[length - 1] == '.')) {
        length--;
    }
    dst[length] = 0;
    if (!length) {
        snprintf(dst, dst_size, "Imperium");
    }
}

/**
 * The folder the realm is shared in: the chosen folder if it is empty, otherwise a new folder inside it
 * that is named after the realm. So a realm never mixes with the other files of a cloud folder.
 * @param chosen Normalized folder chosen by the player
 * @return 1 if dst holds an empty folder that exists
 */
static int prepare_share_folder(const char *chosen, char *dst)
{
    if (folder_is_empty(chosen)) {
        snprintf(dst, FILE_NAME_MAX, "%s", chosen);
        return 1;
    }
    char base_name[IMPERIUM_NAME_MAX];
    realm_folder_name(base_name, sizeof(base_name));
    for (int number = 1; number < 100; number++) {
        char name[IMPERIUM_NAME_MAX + 8];
        if (number == 1) {
            snprintf(name, sizeof(name), "%s", base_name);
        } else {
            snprintf(name, sizeof(name), "%s %d", base_name, number);
        }
        char folder[FILE_NAME_MAX];
        snprintf(folder, FILE_NAME_MAX, "%s%s/", chosen, name);
        if (has_realm_file(folder)) {
            continue;
        }
        platform_file_manager_create_directory(name, chosen, 1);
        if (folder_is_empty(folder) && imperium_shared_create_folders(folder)) {
            snprintf(dst, FILE_NAME_MAX, "%s", folder);
            return 1;
        }
    }
    return 0;
}

static struct {
    const char *folder;
    int city_id;
    int failed;
} inbox_copy;

static void copy_inbox_entry(const char *path, const char *text)
{
    if (!imperium_shared_inbox_put(inbox_copy.folder, imperium_shared_city_box(inbox_copy.city_id),
        data.shared.player, text)) {
        log_error("Imperium: unable to share the delivery", path, inbox_copy.city_id);
        inbox_copy.failed = 1;
    }
}

/** Goods and soldiers that are still on their way to a city move along with it. */
static int copy_inbox(int realm_id, int city_id, const shared_entry *entry)
{
    char local_folder[FILE_NAME_MAX];
    snprintf(local_folder, FILE_NAME_MAX, "%s", realm_path(realm_id, ""));
    inbox_copy.folder = entry->folder;
    inbox_copy.city_id = city_id;
    inbox_copy.failed = 0;
    imperium_shared_inbox_read(local_folder, imperium_shared_city_box(city_id), copy_inbox_entry);
    return !inbox_copy.failed;
}

imperium_share_result imperium_realm_share(const char *folder)
{
    if (!imperium_realm_get_current() || data.realm.shared || !imperium_realm_player_name()[0]) {
        return IMPERIUM_SHARE_NOT_POSSIBLE;
    }
    char chosen[FILE_NAME_MAX];
    normalize_folder(folder, chosen);
    if (has_realm_file(chosen)) {
        return IMPERIUM_SHARE_FOLDER_IN_USE;
    }
    char normalized[FILE_NAME_MAX];
    if (!prepare_share_folder(chosen, normalized)) {
        log_error("Imperium: unable to create a folder for the realm in", chosen, 0);
        return IMPERIUM_SHARE_FAILED;
    }
    // the local realm gets the newest state of the current city first
    if (!imperium_realm_save_current_city() || !imperium_shared_create_folders(normalized)) {
        return IMPERIUM_SHARE_FAILED;
    }
    int old_id = data.realm.id;
    int current = get_variable(CITY_VARIABLE);
    shared_entry *entry = add_shared(new_shared_realm_id(), normalized);
    entry->last_city = current;
    if (!write_shared_realm_file(entry)) {
        return IMPERIUM_SHARE_FAILED;
    }
    for (int i = 0; i < data.realm.num_cities; i++) {
        imperium_city *city = &data.realm.cities[i];
        if (!city->year) {
            city->year = data.realm.year;
            city->month = data.realm.month;
        }
        char file[32];
        snprintf(file, sizeof(file), "city%d.svx", city->id);
        char src[FILE_NAME_MAX];
        char dst[FILE_NAME_MAX];
        snprintf(src, FILE_NAME_MAX, "%s", realm_path(old_id, file));
        snprintf(dst, FILE_NAME_MAX, "%s", shared_city_path(entry, city->id, "svx"));
        if (!platform_file_manager_copy_file(src, dst) || !write_city_file(entry, city)) {
            log_error("Imperium: unable to share the city", src, city->id);
            return IMPERIUM_SHARE_FAILED;
        }
        if (!copy_inbox(old_id, city->id, entry)) {
            return IMPERIUM_SHARE_FAILED;
        }
    }
    save_shared_index();

    // from now on the shared copy is played
    data.realm.id = entry->id;
    data.realm.shared = 1;
    data.loaded_realm_id = entry->id;
    set_variable(REALM_VARIABLE, entry->id);
    if (take_lock(entry, current) != IMPERIUM_SHARED_LOCK_OK) {
        return IMPERIUM_SHARE_FAILED;
    }
    return imperium_realm_save_current_city() ? IMPERIUM_SHARE_OK : IMPERIUM_SHARE_FAILED;
}

imperium_open_result imperium_realm_open_shared(const char *folder)
{
    char normalized[FILE_NAME_MAX];
    int realms = find_realm_folder(folder, normalized);
    if (realms > 1) {
        return IMPERIUM_OPEN_SEVERAL_REALMS;
    }
    if (!realms) {
        log_error("Imperium: no shared realm in", normalized, 0);
        return IMPERIUM_OPEN_NO_REALM;
    }
    log_info("Imperium: opening the shared realm in", normalized, 0);
    memset(&data.realm, 0, sizeof(data.realm));
    data.loaded_realm_id = 0;
    if (!parse_file(imperium_shared_path(normalized, REALM_FILE), REALM_ELEMENTS, 3) || data.realm.id <= 0) {
        return IMPERIUM_OPEN_NO_REALM;
    }
    shared_entry *entry = add_shared(data.realm.id, normalized);
    save_shared_index();
    load_index();
    data.index.last_realm = entry->id;
    save_index();
    if (!load_shared_realm(entry) || !data.realm.num_cities) {
        return IMPERIUM_OPEN_NO_REALM;
    }
    return strcmp(data.shared_version, system_version()) == 0 ? IMPERIUM_OPEN_OK : IMPERIUM_OPEN_OTHER_VERSION;
}

int imperium_realm_open_last_shared(void)
{
    load_index();
    const shared_entry *entry = find_shared(data.index.last_realm);
    return entry && load_shared_realm(entry) && data.realm.num_cities > 0;
}

const char *imperium_realm_shared_folder(void)
{
    const shared_entry *entry = data.realm.shared ? find_shared(data.realm.id) : 0;
    return entry ? entry->folder : "";
}

// --- list of all realms ---

static struct {
    int ids[IMPERIUM_MAX_LISTED_REALMS];
    int count;
} local_listing;

static int list_local_realm(const char *name, long modified)
{
    (void) modified;
    int id = 0;
    char rest = 0;
    if (local_listing.count < IMPERIUM_MAX_LISTED_REALMS && sscanf(name, "realm%d%c", &id, &rest) == 1 && id > 0) {
        local_listing.ids[local_listing.count++] = id;
    }
    return LIST_CONTINUE;
}

static void fill_summary(imperium_realm_summary *summary, int id, int shared)
{
    memset(summary, 0, sizeof(imperium_realm_summary));
    summary->id = id;
    summary->shared = shared;
    summary->reachable = 1;
    snprintf(summary->name, IMPERIUM_NAME_MAX, "%s", data.realm.name);
    summary->num_cities = data.realm.num_cities;
    summary->year = data.realm.year;
    summary->month = data.realm.month;
}

static int compare_summaries(const void *a, const void *b)
{
    const imperium_realm_summary *sa = a;
    const imperium_realm_summary *sb = b;
    if (sa->last_played != sb->last_played) {
        return sb->last_played - sa->last_played;
    }
    int names = strcmp(sa->name, sb->name);
    if (names) {
        return names;
    }
    return sa->id < sb->id ? -1 : sa->id > sb->id;
}

int imperium_realm_list(imperium_realm_summary *list, int max_realms)
{
    // reading the realms goes through the realm in memory
    static imperium_realm backup;
    backup = data.realm;
    int backup_loaded = data.loaded_realm_id;
    load_index();

    int count = 0;
    local_listing.count = 0;
    char dir[FILE_NAME_MAX];
    snprintf(dir, FILE_NAME_MAX, "%simperium", savegame_dir());
    platform_file_manager_list_directory_contents(dir, TYPE_DIR, 0, list_local_realm);
    for (int i = 0; i < local_listing.count && count < max_realms; i++) {
        int id = local_listing.ids[i];
        memset(&data.realm, 0, sizeof(data.realm));
        if (find_shared(id) || !parse_file(realm_path(id, REALM_FILE), REALM_ELEMENTS, 3) ||
            !data.realm.num_cities) {
            continue;
        }
        fill_summary(&list[count++], id, 0);
    }
    for (int i = 0; i < data.shared.num_realms && count < max_realms; i++) {
        const shared_entry *entry = &data.shared.realms[i];
        imperium_realm_summary *summary = &list[count++];
        if (load_shared_realm(entry) && data.realm.num_cities) {
            fill_summary(summary, entry->id, 1);
            continue;
        }
        // the folder is gone or not reachable right now: show its name
        memset(summary, 0, sizeof(imperium_realm_summary));
        summary->id = entry->id;
        summary->shared = 1;
        char folder[FILE_NAME_MAX];
        snprintf(folder, FILE_NAME_MAX, "%s", entry->folder);
        size_t length = strlen(folder);
        if (length && folder[length - 1] == '/') {
            folder[length - 1] = 0;
        }
        const char *slash = strrchr(folder, '/');
        snprintf(summary->name, IMPERIUM_NAME_MAX, "%s", slash ? slash + 1 : folder);
    }
    for (int i = 0; i < count; i++) {
        list[i].last_played = list[i].id == data.index.last_realm;
    }
    qsort(list, count, sizeof(imperium_realm_summary), compare_summaries);

    data.realm = backup;
    data.loaded_realm_id = backup_loaded;
    return count;
}

int imperium_realm_rename(int realm_id, const char *name_utf8)
{
    if (!name_utf8 || !*name_utf8 || realm_id <= 0) {
        return 0;
    }
    // renaming goes through the realm in memory, like listing
    static imperium_realm backup;
    backup = data.realm;
    int backup_loaded = data.loaded_realm_id;
    int result = 0;
    const shared_entry *entry = find_shared(realm_id);
    memset(&data.realm, 0, sizeof(data.realm));
    data.loaded_realm_id = 0;
    if (entry) {
        // the name of a shared realm lives in its realm.xml, which only renaming writes after sharing
        if (load_shared_realm(entry)) {
            snprintf(data.realm.name, IMPERIUM_NAME_MAX, "%s", name_utf8);
            result = write_shared_realm_file(entry);
        }
    } else if (parse_file(realm_path(realm_id, REALM_FILE), REALM_ELEMENTS, 3) && data.realm.num_cities) {
        data.realm.id = realm_id;
        snprintf(data.realm.name, IMPERIUM_NAME_MAX, "%s", name_utf8);
        result = save_realm();
    }
    data.realm = backup;
    data.loaded_realm_id = backup_loaded;
    if (result && backup.id == realm_id) {
        snprintf(data.realm.name, IMPERIUM_NAME_MAX, "%s", name_utf8);
    }
    if (!result) {
        log_error("Imperium: unable to rename the realm", name_utf8, realm_id);
    }
    return result;
}

int imperium_realm_delete(int realm_id)
{
    if (realm_id <= 0) {
        return 0;
    }
    if (data.lock.realm_id == realm_id) {
        drop_lock();
    }
    load_index();
    int result;
    shared_entry *entry = find_shared(realm_id);
    if (entry) {
        // the shared folder belongs to every player of the realm: only this computer forgets the realm
        int index = (int) (entry - data.shared.realms);
        memmove(entry, entry + 1, (data.shared.num_realms - index - 1) * sizeof(shared_entry));
        data.shared.num_realms--;
        save_shared_index();
        result = 1;
    } else {
        char path[FILE_NAME_MAX];
        snprintf(path, FILE_NAME_MAX, "%simperium/realm%d", savegame_dir(), realm_id);
        result = platform_file_manager_remove_directory(path);
    }
    if (data.realm.id == realm_id || data.loaded_realm_id == realm_id) {
        memset(&data.realm, 0, sizeof(data.realm));
        data.loaded_realm_id = 0;
    }
    if (data.index.last_realm == realm_id) {
        data.index.last_realm = 0;
        save_index();
    }
    if (result) {
        log_info("Imperium: deleted the realm", 0, realm_id);
    } else {
        log_error("Imperium: unable to delete the realm", 0, realm_id);
    }
    return result;
}

void imperium_realm_select(int realm_id)
{
    load_index();
    data.index.last_realm = realm_id;
    save_index();
}

const imperium_realm *imperium_realm_get_shared(void)
{
    return data.realm.shared && data.loaded_realm_id ? &data.realm : 0;
}

void imperium_realm_refresh(void)
{
    if (!data.realm.shared || !data.loaded_realm_id) {
        return;
    }
    const shared_entry *entry = find_shared(data.realm.id);
    if (!entry) {
        return;
    }
    static imperium_realm backup;
    backup = data.realm;
    // the city we play is newer in memory than in its file
    const imperium_city *own = holds_lock(data.realm.id, data.lock.city_id) ? find_city(data.lock.city_id) : 0;
    imperium_city own_city;
    if (own) {
        own_city = *own;
    }
    if (!load_shared_realm(entry)) {
        data.realm = backup;
        data.loaded_realm_id = backup.id;
        return;
    }
    if (own) {
        imperium_city *city = find_city(own_city.id);
        if (city) {
            *city = own_city;
        } else if (data.realm.num_cities < IMPERIUM_MAX_CITIES) {
            data.realm.cities[data.realm.num_cities++] = own_city;
            qsort(data.realm.cities, data.realm.num_cities, sizeof(imperium_city), compare_city_ids);
        }
        if (is_newer_date(own_city.year, own_city.month, data.realm.year, data.realm.month)) {
            data.realm.year = own_city.year;
            data.realm.month = own_city.month;
        }
    }
    data.realm.current_city = backup.current_city;
}

imperium_switch_result imperium_realm_play_shared_city(int city_id)
{
    if (!data.realm.shared || !data.loaded_realm_id) {
        return IMPERIUM_SWITCH_FAILED;
    }
    const shared_entry *entry = find_shared(data.realm.id);
    imperium_realm_refresh();
    if (!entry || !find_city(city_id)) {
        return IMPERIUM_SWITCH_FAILED;
    }
    // a city that is still in memory from before is saved and let go
    imperium_realm_leave_city();
    imperium_shared_lock_result result = take_lock(entry, city_id);
    if (result == IMPERIUM_SHARED_LOCK_TAKEN) {
        return IMPERIUM_SWITCH_TAKEN;
    }
    if (result != IMPERIUM_SHARED_LOCK_OK) {
        return IMPERIUM_SWITCH_FAILED;
    }
    if (!load_city(city_id)) {
        drop_lock();
        return IMPERIUM_SWITCH_FAILED;
    }
    return IMPERIUM_SWITCH_OK;
}

void imperium_realm_break_lock(int city_id)
{
    const shared_entry *entry = data.realm.shared ? find_shared(data.realm.id) : 0;
    if (entry) {
        imperium_shared_lock_break(entry->folder, city_id, data.shared.player);
        imperium_realm_refresh();
    }
}

const char *imperium_realm_lost_to(void)
{
    return data.lock.lost_to;
}

// --- deliveries and messages between players ---

/** Whether another notice fits. If not, the entry has to stay in the inbox until the player has read the others. */
static int has_room_for_notice(void)
{
    if (data.notices.count < (int) (sizeof(data.notices.items) / sizeof(imperium_notice))) {
        return 1;
    }
    data.notices.entries_waiting = 1;
    return 0;
}

static imperium_notice *add_notice(imperium_notice_type type, const char *text)
{
    imperium_notice *notice = &data.notices.items[data.notices.count++];
    memset(notice, 0, sizeof(imperium_notice));
    notice->type = type;
    imperium_shared_entry_text(text, "from", notice->from, sizeof(notice->from));
    imperium_shared_entry_text(text, "from_city", notice->from_city, sizeof(notice->from_city));
    if (type == IMPERIUM_NOTICE_MESSAGE) {
        imperium_shared_entry_text(text, "text", notice->text, sizeof(notice->text));
    }
    return notice;
}

static void append_utf8(char *dst, size_t dst_size, const char *text)
{
    size_t length = strlen(dst);
    if (length < dst_size) {
        snprintf(dst + length, dst_size - length, "%s", text);
    }
}

static const char *goods_key(resource_type r)
{
    static char key[48];
    snprintf(key, sizeof(key), "goods.%s", resource_get_data(r)->xml_attr_name);
    return key;
}

/**
 * The folder that holds the inboxes of the cities: the shared folder of a shared realm, the folder of the realm
 * on this computer otherwise.
 */
static const char *delivery_folder(void)
{
    static char folder[FILE_NAME_MAX];
    if (data.realm.shared) {
        const shared_entry *entry = find_shared(data.realm.id);
        if (!entry) {
            return 0;
        }
        snprintf(folder, FILE_NAME_MAX, "%s", entry->folder);
    } else {
        snprintf(folder, FILE_NAME_MAX, "%s", realm_path(data.realm.id, ""));
    }
    return folder;
}

static void receive_entry(const char *path, const char *text)
{
    char type[16];
    if (!imperium_shared_entry_text(text, "type", type, sizeof(type))) {
        return;
    }
    if (strcmp(type, "crisis") == 0) {
        imperium_shared_inbox_remove(path);
        return;
    }
    if (strcmp(type, "delivery") != 0 || !has_room_for_notice()) {
        return;
    }
    const char *folder = delivery_folder();
    char summary[IMPERIUM_NOTICE_TEXT_MAX] = { 0 };
    char rest[INBOX_REST_MAX];
    int rest_length = 0;
    int has_rest = 0;

    int money = imperium_shared_entry_int(text, "money", 0);
    if (money > 0) {
        city_finance_treasury_add_miscellaneous(money);
        snprintf(summary, sizeof(summary), "%d Dn", money);
    }
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (!resource_get_data(r)->xml_attr_name) {
            continue;
        }
        int loads = imperium_shared_entry_int(text, goods_key(r), 0);
        if (loads <= 0) {
            continue;
        }
        int delivered = campaign_provinces_deliver_goods(r, loads);
        if (delivered > 0) {
            char part[96];
            char name[64];
            encoding_to_utf8(resource_get_data(r)->text, name, sizeof(name), 0);
            snprintf(part, sizeof(part), "%s%d %s", summary[0] ? ", " : "", delivered, name);
            append_utf8(summary, sizeof(summary), part);
        }
        if (loads > delivered && rest_length < INBOX_REST_MAX - 64) {
            // no room in the warehouses: the rest waits for next month
            rest_length += snprintf(rest + rest_length, INBOX_REST_MAX - rest_length, "%s=%d\n",
                goods_key(r), loads - delivered);
            has_rest = 1;
        }
    }
    int soldiers = imperium_shared_entry_int(text, "soldiers", 0);
    if (soldiers > 0) {
        // the soldiers walk to legions with room; the others wait until there is room
        int arrived = campaign_provinces_send_recruits(soldiers);
        if (arrived > 0) {
            char part[96];
            char name[64];
            encoding_to_utf8(translation_for(TR_IMPERIUM_NOTICE_SOLDIERS), name, sizeof(name), 0);
            snprintf(part, sizeof(part), "%s%d %s", summary[0] ? ", " : "", arrived, name);
            append_utf8(summary, sizeof(summary), part);
        }
        if (soldiers > arrived && rest_length < INBOX_REST_MAX - 32) {
            rest_length += snprintf(rest + rest_length, INBOX_REST_MAX - rest_length, "soldiers=%d\n",
                soldiers - arrived);
            has_rest = 1;
        }
    }
    imperium_shared_inbox_remove(path);
    if (summary[0]) {
        data.deliveries_received = 1;
    }
    if (has_rest && folder) {
        char from[IMPERIUM_PLAYER_NAME_MAX] = { 0 };
        char from_city[IMPERIUM_NAME_MAX] = { 0 };
        imperium_shared_entry_text(text, "from", from, sizeof(from));
        imperium_shared_entry_text(text, "from_city", from_city, sizeof(from_city));
        char waiting[INBOX_REST_MAX + 256];
        snprintf(waiting, sizeof(waiting), "type=delivery\nfrom=%s\nfrom_city=%s\n%s", from, from_city, rest);
        imperium_shared_inbox_put(folder, imperium_shared_city_box(get_variable(CITY_VARIABLE)), data.shared.player,
            waiting);
    }
    if (summary[0]) {
        imperium_notice *notice = add_notice(IMPERIUM_NOTICE_DELIVERY, text);
        snprintf(notice->text, IMPERIUM_NOTICE_TEXT_MAX, "%s", summary);
    }
}

static void receive_message(const char *path, const char *text)
{
    char type[16];
    if (imperium_shared_entry_text(text, "type", type, sizeof(type)) && strcmp(type, "message") == 0) {
        if (!has_room_for_notice()) {
            return;
        }
        add_notice(IMPERIUM_NOTICE_MESSAGE, text);
    }
    imperium_shared_inbox_remove(path);
}

/** Works through what other players sent to the city we play and to us. */
static void receive_inbox(void)
{
    const shared_entry *entry = find_shared(data.lock.realm_id);
    if (!entry || get_variable(REALM_VARIABLE) != data.lock.realm_id ||
        get_variable(CITY_VARIABLE) != data.lock.city_id) {
        return;
    }
    data.deliveries_received = 0;
    imperium_shared_inbox_read(entry->folder, imperium_shared_city_box(data.lock.city_id), receive_entry);
    imperium_shared_inbox_read(entry->folder, imperium_shared_player_box(data.shared.player), receive_message);
    if (data.deliveries_received) {
        // the entries are gone: without saving, the goods would be lost if the game ended now
        data.lock.save_requested = 1;
    }
}

/**
 * A city of a realm on this computer is not played while others send it goods: what arrived waits in its inbox
 * until it is loaded. The city is saved right away, so nothing arrives twice.
 */
static void receive_local_deliveries(void)
{
    const char *folder = delivery_folder();
    if (!folder) {
        return;
    }
    data.deliveries_received = 0;
    imperium_shared_inbox_read(folder, imperium_shared_city_box(get_variable(CITY_VARIABLE)), receive_entry);
    if (data.deliveries_received) {
        imperium_realm_save_current_city();
    }
}

void imperium_realm_record_export(int city_id, resource_type resource, int loads)
{
    if (!imperium_realm_get_current() || city_id == get_variable(CITY_VARIABLE) || !find_city(city_id) ||
        resource < RESOURCE_MIN || resource >= RESOURCE_MAX || loads <= 0) {
        return;
    }
    int slot = -1;
    for (int i = 0; i < IMPERIUM_MAX_CITIES; i++) {
        if (data.exports.city_id[i] == city_id) {
            slot = i;
            break;
        }
        if (slot < 0 && !data.exports.city_id[i]) {
            slot = i;
        }
    }
    if (slot < 0) {
        return;
    }
    data.exports.city_id[slot] = city_id;
    data.exports.loads[slot][resource] += loads;
}

/** The goods sold to other cities of the realm go into their inboxes, as deliveries. */
static void send_exports(void)
{
    const char *folder = delivery_folder();
    const imperium_city *from_city = find_city(get_variable(CITY_VARIABLE));
    if (!folder || !from_city) {
        return;
    }
    for (int i = 0; i < IMPERIUM_MAX_CITIES; i++) {
        if (!data.exports.city_id[i]) {
            continue;
        }
        char text[INBOX_REST_MAX + 256];
        int length = snprintf(text, sizeof(text), "type=delivery\nfrom=%s\nfrom_city=%s\n",
            data.realm.shared ? data.shared.player : "", from_city->name);
        int has_goods = 0;
        for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
            int loads = data.exports.loads[i][r];
            if (loads > 0 && resource_get_data(r)->xml_attr_name && length < (int) sizeof(text) - 64) {
                length += snprintf(text + length, sizeof(text) - length, "%s=%d\n", goods_key(r), loads);
                has_goods = 1;
            }
        }
        if (has_goods && !imperium_shared_inbox_put(folder, imperium_shared_city_box(data.exports.city_id[i]),
            data.realm.shared ? data.shared.player : "", text)) {
            log_error("Imperium: unable to send the sold goods to the city", 0, data.exports.city_id[i]);
            continue;
        }
        data.exports.city_id[i] = 0;
        memset(data.exports.loads[i], 0, sizeof(data.exports.loads[i]));
    }
}

/** Removes characters that would break the key=value lines of an inbox entry. */
static void clean_line(char *text)
{
    for (char *c = text; *c; c++) {
        if (*c == '\n' || *c == '\r') {
            *c = ' ';
        }
    }
}

static int can_send_soldiers_of(const formation *m)
{
    return m->in_use && m->is_legion && !m->in_distant_battle;
}

int imperium_realm_available_soldiers(void)
{
    int soldiers = 0;
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        if (can_send_soldiers_of(m)) {
            soldiers += formation_legion_count_alive_soldiers(m->id);
        }
    }
    return soldiers;
}

/** The soldiers leave their legions, taken from the fullest legion first; the forts recruit new ones. */
static void remove_soldiers(int soldiers)
{
    while (soldiers > 0) {
        formation *fullest = 0;
        int most = 0;
        for (int i = 1; i < formation_count(); i++) {
            formation *m = formation_get(i);
            int alive = can_send_soldiers_of(m) ? formation_legion_count_alive_soldiers(m->id) : 0;
            if (alive > most) {
                most = alive;
                fullest = m;
            }
        }
        if (!fullest) {
            break;
        }
        int removed = 0;
        for (int i = 0; i < MAX_FORMATION_FIGURES && !removed; i++) {
            figure *f = fullest->figures[i] > 0 ? figure_get(fullest->figures[i]) : 0;
            if (f && !figure_is_dead(f)) {
                // the next soldier comes from the legion that is fullest then
                f->state = FIGURE_STATE_DEAD;
                soldiers--;
                removed = 1;
            }
        }
        formation_calculate_figures();
        if (!removed) {
            break;
        }
    }
}

int imperium_realm_send_shipment(int city_id, const imperium_shipment *shipment)
{
    if (!imperium_realm_get_current() || !data.realm.shared || !shipment) {
        return 0;
    }
    const shared_entry *entry = find_shared(data.realm.id);
    int current = get_variable(CITY_VARIABLE);
    const imperium_city *from_city = find_city(current);
    if (!entry || !from_city || city_id == current || !find_city(city_id) || !holds_lock(entry->id, current)) {
        return 0;
    }
    if (shipment->money < 0 || shipment->money > city_finance_treasury() ||
        shipment->soldiers < 0 || shipment->soldiers > imperium_realm_available_soldiers()) {
        return 0;
    }
    for (int i = 0; i < IMPERIUM_SHIPMENT_GOODS; i++) {
        int r = shipment->resource[i];
        if (shipment->loads[i] <= 0) {
            continue;
        }
        if (r < RESOURCE_MIN || r >= RESOURCE_MAX || !resource_get_data(r)->xml_attr_name ||
            building_warehouses_count_available_resource(r, 0, 0) < shipment->loads[i]) {
            return 0;
        }
    }

    char text[INBOX_REST_MAX + 256];
    char player[IMPERIUM_PLAYER_NAME_MAX];
    char city_name[IMPERIUM_NAME_MAX];
    snprintf(player, sizeof(player), "%s", data.shared.player);
    snprintf(city_name, sizeof(city_name), "%s", from_city->name);
    clean_line(player);
    clean_line(city_name);
    int length = snprintf(text, sizeof(text), "type=delivery\nfrom=%s\nfrom_city=%s\nmoney=%d\n",
        player, city_name, shipment->money);
    int has_content = shipment->money > 0;
    if (shipment->soldiers > 0) {
        length += snprintf(text + length, sizeof(text) - length, "soldiers=%d\n", shipment->soldiers);
        has_content = 1;
    }
    for (int i = 0; i < IMPERIUM_SHIPMENT_GOODS; i++) {
        if (shipment->loads[i] > 0 && length < (int) sizeof(text) - 64) {
            length += snprintf(text + length, sizeof(text) - length, "%s=%d\n",
                goods_key(shipment->resource[i]), shipment->loads[i]);
            has_content = 1;
        }
    }
    if (!has_content) {
        return 0;
    }
    if (!imperium_shared_inbox_put(entry->folder, imperium_shared_city_box(city_id), data.shared.player, text)) {
        return 0;
    }
    // the delivery is on its way: it leaves the city and the city is saved, so nothing arrives twice
    if (shipment->money > 0) {
        city_finance_process_sundry(shipment->money);
    }
    for (int i = 0; i < IMPERIUM_SHIPMENT_GOODS; i++) {
        if (shipment->loads[i] > 0) {
            building_warehouses_remove_resource(shipment->resource[i], shipment->loads[i]);
        }
    }
    remove_soldiers(shipment->soldiers);
    imperium_realm_save_current_city();
    return 1;
}

int imperium_realm_send_message(const char *player, const char *text_utf8)
{
    if (!imperium_realm_get_current() || !data.realm.shared || !player || !*player || !text_utf8 || !*text_utf8) {
        return 0;
    }
    const shared_entry *entry = find_shared(data.realm.id);
    const imperium_city *from_city = find_city(get_variable(CITY_VARIABLE));
    if (!entry) {
        return 0;
    }
    char from[IMPERIUM_PLAYER_NAME_MAX];
    char city_name[IMPERIUM_NAME_MAX] = { 0 };
    char message[IMPERIUM_NOTICE_TEXT_MAX];
    snprintf(from, sizeof(from), "%s", data.shared.player);
    if (from_city) {
        snprintf(city_name, sizeof(city_name), "%s", from_city->name);
    }
    snprintf(message, sizeof(message), "%s", text_utf8);
    clean_line(from);
    clean_line(city_name);
    clean_line(message);
    char text[IMPERIUM_NOTICE_TEXT_MAX + 256];
    snprintf(text, sizeof(text), "type=message\nfrom=%s\nfrom_city=%s\ntext=%s\n", from, city_name, message);
    return imperium_shared_inbox_put(entry->folder, imperium_shared_player_box(player), data.shared.player, text);
}

static int add_player_name(char names[][IMPERIUM_PLAYER_NAME_MAX], int count, int max_names, const char *name)
{
    if (!name[0] || count >= max_names || strcmp(name, data.shared.player) == 0) {
        return count;
    }
    for (int i = 0; i < count; i++) {
        if (strcmp(names[i], name) == 0) {
            return count;
        }
    }
    snprintf(names[count], IMPERIUM_PLAYER_NAME_MAX, "%s", name);
    return count + 1;
}

int imperium_realm_other_players(char names[][IMPERIUM_PLAYER_NAME_MAX], int max_names)
{
    if (!imperium_realm_get_current() || !data.realm.shared) {
        return 0;
    }
    int count = 0;
    for (int i = 0; i < data.realm.num_cities; i++) {
        count = add_player_name(names, count, max_names, data.realm.cities[i].played_by);
        count = add_player_name(names, count, max_names, data.realm.cities[i].last_player);
    }
    return count;
}

int imperium_realm_take_notice(imperium_notice *notice)
{
    if (!data.notices.count) {
        return 0;
    }
    *notice = data.notices.items[0];
    data.notices.count--;
    memmove(&data.notices.items[0], &data.notices.items[1], data.notices.count * sizeof(imperium_notice));
    if (!data.notices.count && data.notices.entries_waiting) {
        data.notices.entries_waiting = 0;
        data.lock.inbox_requested = data.lock.city_id != 0;
        data.local_deliveries_pending = 1;
    }
    return 1;
}

imperium_update_result imperium_realm_update(void)
{
    if (data.local_deliveries_pending) {
        data.local_deliveries_pending = 0;
        if (imperium_realm_get_current() && !data.realm.shared) {
            receive_local_deliveries();
        }
    }
    if (!data.lock.city_id) {
        return IMPERIUM_UPDATE_NONE;
    }
    if (data.lock.inbox_requested) {
        data.lock.inbox_requested = 0;
        receive_inbox();
    }
    if (data.lock.save_requested) {
        data.lock.save_requested = 0;
        imperium_realm_save_current_city();
        imperium_realm_refresh();
    }
    time_t now = time(0);
    if (now - data.lock.last_check < SHARED_CHECK_SECONDS) {
        return IMPERIUM_UPDATE_NONE;
    }
    data.lock.last_check = now;
    const shared_entry *entry = find_shared(data.lock.realm_id);
    if (!entry || get_variable(REALM_VARIABLE) != data.lock.realm_id ||
        get_variable(CITY_VARIABLE) != data.lock.city_id) {
        // another game was started without us noticing
        drop_lock();
        return IMPERIUM_UPDATE_NONE;
    }
    int city_id = data.lock.city_id;
    if (imperium_shared_lock_keep(entry->folder, city_id, data.shared.player)) {
        return IMPERIUM_UPDATE_NONE;
    }
    // another player took the city at the same time: keep our state as a conflict copy and leave
    imperium_shared_lock other;
    data.lock.lost_to[0] = 0;
    if (imperium_shared_city_played_by_other(entry->folder, city_id, data.shared.player, &other)) {
        snprintf(data.lock.lost_to, IMPERIUM_PLAYER_NAME_MAX, "%s", other.player);
    }
    char player_file[IMPERIUM_PLAYER_NAME_MAX];
    imperium_shared_player_file_name(data.shared.player, player_file, sizeof(player_file));
    char file[96];
    snprintf(file, sizeof(file), "cities/city%d-conflict-%s.svx", city_id, player_file);
    game_file_io_write_saved_game(imperium_shared_path(entry->folder, file));
    imperium_shared_lock_release(entry->folder, city_id, data.shared.player);
    data.lock.city_id = 0;
    data.lock.realm_id = 0;
    return IMPERIUM_UPDATE_CITY_LOST;
}

void imperium_realm_update_monthly(void)
{
    // in a shared realm other players found cities while this one is played
    imperium_empire_map_sync();
    if (data.lock.city_id) {
        data.lock.inbox_requested = 1;
        data.lock.save_requested = 1;
    }
    // goods that found no room in the warehouses try again
    data.local_deliveries_pending = 1;
}

void imperium_realm_leave_city(void)
{
    if (!data.lock.city_id || data.loading_city) {
        return;
    }
    if (get_variable(REALM_VARIABLE) == data.lock.realm_id && get_variable(CITY_VARIABLE) == data.lock.city_id) {
        imperium_realm_save_current_city();
    }
    drop_lock();
}
