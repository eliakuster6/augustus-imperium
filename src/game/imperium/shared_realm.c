#include "shared_realm.h"

#include "core/file.h"
#include "core/log.h"
#include "platform/file_manager.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define LOCK_FOLDER "locks"
#define CITY_FOLDER "cities"
#define INBOX_FOLDER "inbox"
#define MAX_INBOX_ENTRIES 512
#define INBOX_ENTRY_MAX 2048
#define MAX_OBSERVED_LOCKS 64
#define CLOCK_TOLERANCE_SECONDS 600
#define LOCK_FILE_MAX 160

typedef struct {
    char file[LOCK_FILE_MAX];
    unsigned int beat;
    long long written;
    long long seen_change; /**< Local time when the heartbeat was last seen to change */
} observed_lock;

static struct {
    observed_lock observed[MAX_OBSERVED_LOCKS];
    int num_observed;
    struct {
        int city_id;
        long long acquired;
        unsigned int beat;
        long long last_write;
    } own;
} data;

// --- paths and files ---

const char *imperium_shared_path(const char *folder, const char *file)
{
    static char paths[4][FILE_NAME_MAX];
    static int next;
    char *path = paths[next];
    next = (next + 1) % 4;
    snprintf(path, FILE_NAME_MAX, "%s%s", folder, file);
    return path;
}

int imperium_shared_create_folders(const char *folder)
{
    // relative to the shared folder, which exists: creating "C:" on Windows would fail
    int ok = platform_file_manager_create_directory(CITY_FOLDER, folder, 1);
    ok = platform_file_manager_create_directory(LOCK_FOLDER, folder, 1) && ok;
    return ok;
}

int imperium_shared_replace_file(const char *tmp_path, const char *path)
{
    if (!platform_file_manager_rename_file(tmp_path, path)) {
        log_error("Imperium: unable to move into place", path, 0);
        platform_file_manager_remove_file(tmp_path);
        return 0;
    }
    return 1;
}

int imperium_shared_write_file(const char *path, const uint8_t *data_to_write, size_t length)
{
    char tmp_path[FILE_NAME_MAX];
    snprintf(tmp_path, FILE_NAME_MAX, "%s.tmp", path);
    FILE *fp = file_open(tmp_path, "wb");
    if (!fp) {
        log_error("Imperium: unable to write", tmp_path, 0);
        return 0;
    }
    size_t written = fwrite(data_to_write, 1, length, fp);
    file_close(fp);
    if (written != length) {
        platform_file_manager_remove_file(tmp_path);
        return 0;
    }
    return imperium_shared_replace_file(tmp_path, path);
}

int imperium_shared_file_exists(const char *path)
{
    FILE *fp = file_open(path, "rb");
    if (!fp) {
        return 0;
    }
    file_close(fp);
    return 1;
}

void imperium_shared_player_file_name(const char *player, char *dst, size_t dst_size)
{
    size_t length = 0;
    for (const char *c = player; *c && length + 1 < dst_size; c++) {
        char ch = *c;
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_') {
            dst[length++] = ch;
        } else if ((unsigned char) ch < 0x80 || ((unsigned char) ch & 0xC0) == 0xC0) {
            // other characters (and the first byte of every UTF-8 sequence) become one underscore
            dst[length++] = '_';
        }
    }
    if (!length && dst_size > 1) {
        dst[length++] = '_';
    }
    if (dst_size) {
        dst[length] = 0;
    }
}

// --- listing ---

static struct {
    void (*city_callback)(int city_id);
    char prefix[48];
    size_t prefix_length;
    char names[MAX_OBSERVED_LOCKS][LOCK_FILE_MAX];
    int num_names;
} listing;

static int list_city_file(const char *name, long modified)
{
    (void) modified;
    int city_id = 0;
    char extension[8] = { 0 };
    if (sscanf(name, "city%d.%7s", &city_id, extension) == 2 && strcmp(extension, "xml") == 0 && city_id > 0) {
        listing.city_callback(city_id);
    }
    return LIST_CONTINUE;
}

void imperium_shared_list_cities(const char *folder, void (*callback)(int city_id))
{
    listing.city_callback = callback;
    char path[FILE_NAME_MAX];
    snprintf(path, FILE_NAME_MAX, "%s%s", folder, CITY_FOLDER);
    platform_file_manager_list_directory_contents(path, TYPE_FILE, "xml", list_city_file);
}

static int list_lock_file(const char *name, long modified)
{
    (void) modified;
    if (listing.num_names < MAX_OBSERVED_LOCKS && strncmp(name, listing.prefix, listing.prefix_length) == 0 &&
        strlen(name) < LOCK_FILE_MAX) {
        snprintf(listing.names[listing.num_names++], LOCK_FILE_MAX, "%s", name);
    }
    return LIST_CONTINUE;
}

/** Lists the lock files whose name starts with the prefix. */
static void list_locks(const char *folder, const char *prefix)
{
    listing.num_names = 0;
    snprintf(listing.prefix, sizeof(listing.prefix), "%s", prefix);
    listing.prefix_length = strlen(listing.prefix);
    char path[FILE_NAME_MAX];
    snprintf(path, FILE_NAME_MAX, "%s%s", folder, LOCK_FOLDER);
    platform_file_manager_list_directory_contents(path, TYPE_FILE, "lock", list_lock_file);
}

// --- lock files ---

static const char *lock_file_name(int city_id, const char *player)
{
    static char name[LOCK_FILE_MAX];
    char player_file[IMPERIUM_PLAYER_NAME_MAX];
    imperium_shared_player_file_name(player, player_file, sizeof(player_file));
    snprintf(name, LOCK_FILE_MAX, "city%d.%s.lock", city_id, player_file);
    return name;
}

static const char *lock_path(const char *folder, const char *file_name)
{
    char relative[FILE_NAME_MAX];
    snprintf(relative, FILE_NAME_MAX, "%s/%s", LOCK_FOLDER, file_name);
    return imperium_shared_path(folder, relative);
}

static int read_lock(const char *path, imperium_shared_lock *lock, long long *written)
{
    FILE *fp = file_open(path, "rb");
    if (!fp) {
        return 0;
    }
    memset(lock, 0, sizeof(imperium_shared_lock));
    *written = 0;
    char line[128];
    while (fgets(line, sizeof(line), fp)) {
        line[strcspn(line, "\r\n")] = 0;
        if (strncmp(line, "player=", 7) == 0) {
            snprintf(lock->player, IMPERIUM_PLAYER_NAME_MAX, "%s", line + 7);
        } else if (strncmp(line, "acquired=", 9) == 0) {
            lock->acquired = strtoll(line + 9, 0, 10);
        } else if (strncmp(line, "written=", 8) == 0) {
            *written = strtoll(line + 8, 0, 10);
        } else if (strncmp(line, "beat=", 5) == 0) {
            lock->beat = (unsigned int) strtoul(line + 5, 0, 10);
        }
    }
    file_close(fp);
    return lock->player[0] != 0;
}

static int write_own_lock(const char *folder, int city_id, const char *player)
{
    long long now = (long long) time(0);
    char text[256];
    int length = snprintf(text, sizeof(text), "player=%s\nacquired=%lld\nwritten=%lld\nbeat=%u\n",
        player, data.own.acquired, now, data.own.beat);
    if (length <= 0 || length >= (int) sizeof(text)) {
        return 0;
    }
    if (!imperium_shared_write_file(lock_path(folder, lock_file_name(city_id, player)),
        (const uint8_t *) text, (size_t) length)) {
        return 0;
    }
    data.own.last_write = now;
    return 1;
}

static observed_lock *observe(const char *file_name)
{
    for (int i = 0; i < data.num_observed; i++) {
        if (strcmp(data.observed[i].file, file_name) == 0) {
            return &data.observed[i];
        }
    }
    observed_lock *o;
    if (data.num_observed < MAX_OBSERVED_LOCKS) {
        o = &data.observed[data.num_observed++];
    } else {
        // forget the lock that was seen changing longest ago
        o = &data.observed[0];
        for (int i = 1; i < MAX_OBSERVED_LOCKS; i++) {
            if (data.observed[i].seen_change < o->seen_change) {
                o = &data.observed[i];
            }
        }
    }
    memset(o, 0, sizeof(observed_lock));
    snprintf(o->file, LOCK_FILE_MAX, "%s", file_name);
    o->seen_change = -1;
    return o;
}

/** Whether a lock of another player still counts: its heartbeat changes, or it was seen only recently. */
static int is_alive(const char *file_name, const imperium_shared_lock *lock, long long written)
{
    long long now = (long long) time(0);
    if (written > 0 && now - written > IMPERIUM_SHARED_LOCK_STALE_SECONDS + CLOCK_TOLERANCE_SECONDS) {
        return 0;
    }
    observed_lock *o = observe(file_name);
    if (o->seen_change < 0 || o->beat != lock->beat || o->written != written) {
        o->beat = lock->beat;
        o->written = written;
        o->seen_change = now;
        return 1;
    }
    return now - o->seen_change <= IMPERIUM_SHARED_LOCK_STALE_SECONDS;
}

/** Whether lock a was taken before lock b. Every computer comes to the same answer. */
static int is_older(const imperium_shared_lock *a, const imperium_shared_lock *b)
{
    if (a->acquired != b->acquired) {
        return a->acquired < b->acquired;
    }
    return strcmp(a->player, b->player) < 0;
}

/**
 * Finds the oldest living lock of another player on the city.
 * @return 1 if there is one
 */
static int find_other_lock(const char *folder, int city_id, const char *player, imperium_shared_lock *result)
{
    char prefix[32];
    snprintf(prefix, sizeof(prefix), "city%d.", city_id);
    list_locks(folder, prefix);
    char own_file[LOCK_FILE_MAX];
    snprintf(own_file, LOCK_FILE_MAX, "%s", lock_file_name(city_id, player));

    int found = 0;
    for (int i = 0; i < listing.num_names; i++) {
        const char *name = listing.names[i];
        if (strcmp(name, own_file) == 0) {
            continue;
        }
        imperium_shared_lock lock;
        long long written;
        if (!read_lock(lock_path(folder, name), &lock, &written) || !is_alive(name, &lock, written)) {
            continue;
        }
        if (!found || is_older(&lock, result)) {
            *result = lock;
            found = 1;
        }
    }
    return found;
}

int imperium_shared_city_played_by_other(const char *folder, int city_id, const char *player,
    imperium_shared_lock *lock)
{
    imperium_shared_lock other;
    if (!find_other_lock(folder, city_id, player, &other)) {
        return 0;
    }
    if (lock) {
        *lock = other;
    }
    return 1;
}

imperium_shared_lock_result imperium_shared_lock_acquire(const char *folder, int city_id, const char *player)
{
    if (imperium_shared_city_played_by_other(folder, city_id, player, 0)) {
        return IMPERIUM_SHARED_LOCK_TAKEN;
    }
    if (!imperium_shared_create_folders(folder)) {
        return IMPERIUM_SHARED_LOCK_ERROR;
    }
    data.own.city_id = city_id;
    data.own.acquired = (long long) time(0);
    data.own.beat = 0;
    if (!write_own_lock(folder, city_id, player)) {
        data.own.city_id = 0;
        return IMPERIUM_SHARED_LOCK_ERROR;
    }
    return IMPERIUM_SHARED_LOCK_OK;
}

int imperium_shared_lock_keep(const char *folder, int city_id, const char *player)
{
    if (data.own.city_id != city_id) {
        return 0;
    }
    imperium_shared_lock own;
    own.acquired = data.own.acquired;
    snprintf(own.player, IMPERIUM_PLAYER_NAME_MAX, "%s", player);
    own.beat = data.own.beat;

    imperium_shared_lock other;
    int own_exists = imperium_shared_file_exists(lock_path(folder, lock_file_name(city_id, player)));
    if (find_other_lock(folder, city_id, player, &other)) {
        // the older lock wins; a player who broke our lock plays the city now
        if (!own_exists || is_older(&other, &own)) {
            log_info("Imperium: another player took the city", other.player, city_id);
            data.own.city_id = 0;
            return 0;
        }
    }
    long long now = (long long) time(0);
    if (!own_exists || now - data.own.last_write >= IMPERIUM_SHARED_HEARTBEAT_SECONDS) {
        data.own.beat++;
        write_own_lock(folder, city_id, player);
    }
    return 1;
}

void imperium_shared_lock_release(const char *folder, int city_id, const char *player)
{
    platform_file_manager_remove_file(lock_path(folder, lock_file_name(city_id, player)));
    if (data.own.city_id == city_id) {
        data.own.city_id = 0;
    }
}

void imperium_shared_lock_break(const char *folder, int city_id, const char *player)
{
    char prefix[32];
    snprintf(prefix, sizeof(prefix), "city%d.", city_id);
    list_locks(folder, prefix);
    char own_file[LOCK_FILE_MAX];
    snprintf(own_file, LOCK_FILE_MAX, "%s", lock_file_name(city_id, player));
    for (int i = 0; i < listing.num_names; i++) {
        if (strcmp(listing.names[i], own_file) != 0) {
            log_info("Imperium: breaking the lock", listing.names[i], city_id);
            platform_file_manager_remove_file(lock_path(folder, listing.names[i]));
        }
    }
}

int imperium_shared_count_players(const char *folder)
{
    list_locks(folder, "city");
    char players[MAX_OBSERVED_LOCKS][IMPERIUM_PLAYER_NAME_MAX];
    int num_players = 0;
    char names[MAX_OBSERVED_LOCKS][LOCK_FILE_MAX];
    int num_names = listing.num_names;
    memcpy(names, listing.names, sizeof(names));
    for (int i = 0; i < num_names; i++) {
        imperium_shared_lock lock;
        long long written;
        if (!read_lock(lock_path(folder, names[i]), &lock, &written)) {
            continue;
        }
        if (!is_alive(names[i], &lock, written)) {
            continue;
        }
        int known = 0;
        for (int p = 0; p < num_players; p++) {
            if (strcmp(players[p], lock.player) == 0) {
                known = 1;
                break;
            }
        }
        if (!known) {
            snprintf(players[num_players++], IMPERIUM_PLAYER_NAME_MAX, "%s", lock.player);
        }
    }
    return num_players > 0 ? num_players : 1;
}

// --- inbox ---

static struct {
    char names[MAX_INBOX_ENTRIES][LOCK_FILE_MAX];
    int num_names;
    unsigned int counter;
} inbox;

static int list_inbox_file(const char *name, long modified)
{
    (void) modified;
    if (inbox.num_names < MAX_INBOX_ENTRIES && strlen(name) < LOCK_FILE_MAX) {
        snprintf(inbox.names[inbox.num_names++], LOCK_FILE_MAX, "%s", name);
    }
    return LIST_CONTINUE;
}

static int compare_names(const void *a, const void *b)
{
    return strcmp((const char *) a, (const char *) b);
}

const char *imperium_shared_city_box(int city_id)
{
    static char box[32];
    snprintf(box, sizeof(box), "city%d", city_id);
    return box;
}

const char *imperium_shared_player_box(const char *player)
{
    static char box[IMPERIUM_PLAYER_NAME_MAX + 8];
    char player_file[IMPERIUM_PLAYER_NAME_MAX];
    imperium_shared_player_file_name(player, player_file, sizeof(player_file));
    snprintf(box, sizeof(box), "player-%s", player_file);
    return box;
}

int imperium_shared_inbox_put(const char *folder, const char *box, const char *player, const char *text)
{
    char relative[96];
    snprintf(relative, sizeof(relative), "%s/%s", INBOX_FOLDER, box);
    if (!platform_file_manager_create_directory(relative, folder, 1)) {
        log_error("Imperium: unable to create the inbox", relative, 0);
        return 0;
    }
    char player_file[IMPERIUM_PLAYER_NAME_MAX];
    imperium_shared_player_file_name(player, player_file, sizeof(player_file));
    char file[LOCK_FILE_MAX + 96];
    // the time first, so the names sort from old to new
    snprintf(file, sizeof(file), "%s/%012lld-%s-%u.txt", relative, (long long) time(0), player_file, ++inbox.counter);
    return imperium_shared_write_file(imperium_shared_path(folder, file), (const uint8_t *) text, strlen(text));
}

void imperium_shared_inbox_read(const char *folder, const char *box, void (*callback)(const char *path, const char *text))
{
    char relative[96];
    snprintf(relative, sizeof(relative), "%s/%s", INBOX_FOLDER, box);
    char dir[FILE_NAME_MAX];
    snprintf(dir, FILE_NAME_MAX, "%s", imperium_shared_path(folder, relative));
    inbox.num_names = 0;
    platform_file_manager_list_directory_contents(dir, TYPE_FILE, "txt", list_inbox_file);
    qsort(inbox.names, inbox.num_names, LOCK_FILE_MAX, compare_names);
    int num_names = inbox.num_names;
    static char names[MAX_INBOX_ENTRIES][LOCK_FILE_MAX];
    memcpy(names, inbox.names, sizeof(names));
    for (int i = 0; i < num_names; i++) {
        char path[FILE_NAME_MAX];
        snprintf(path, FILE_NAME_MAX, "%s/%s", dir, names[i]);
        FILE *fp = file_open(path, "rb");
        if (!fp) {
            continue;
        }
        char text[INBOX_ENTRY_MAX];
        size_t length = fread(text, 1, sizeof(text) - 1, fp);
        file_close(fp);
        text[length] = 0;
        callback(path, text);
    }
}

void imperium_shared_inbox_remove(const char *path)
{
    platform_file_manager_remove_file(path);
}

static const char *find_entry_value(const char *text, const char *key)
{
    size_t key_length = strlen(key);
    const char *line = text;
    while (line && *line) {
        if (strncmp(line, key, key_length) == 0 && line[key_length] == '=') {
            return line + key_length + 1;
        }
        line = strchr(line, '\n');
        if (line) {
            line++;
        }
    }
    return 0;
}

int imperium_shared_entry_int(const char *text, const char *key, int default_value)
{
    const char *value = find_entry_value(text, key);
    return value ? (int) strtol(value, 0, 10) : default_value;
}

int imperium_shared_entry_text(const char *text, const char *key, char *dst, size_t dst_size)
{
    const char *value = find_entry_value(text, key);
    if (!value || !dst_size) {
        return 0;
    }
    size_t length = strcspn(value, "\r\n");
    if (length >= dst_size) {
        length = dst_size - 1;
    }
    memcpy(dst, value, length);
    dst[length] = 0;
    return 1;
}
