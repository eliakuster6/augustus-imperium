#include "map_generator.h"

#include "game/imperium/map_blueprints.h"
#include "game/imperium/map_noise.h"

#include <stdlib.h>
#include <string.h>

#define MAX_TILES (MAP_GENERATOR_MAX_SIZE * MAP_GENERATOR_MAX_SIZE)
#define MAX_ATTEMPTS 8
#define WATER_DISTANCE_MAX 6
#define NO_COMPONENT 0

/** Parameters of a terrain type that the blueprints leave open. */
typedef struct {
    float marsh;                /**< Chance that land next to water becomes marsh */
    int bank_width;             /**< Meadows reach this many tiles from the water */
    int invasion_points;
    int fish_points;
    int fish_radius;            /**< Water tiles around a fishing point */
    int herd_points;
} terrain_spec;

static const terrain_spec SPECS[IMPERIUM_TERRAIN_MAX] = {
    //                             marsh  bank inv fish rad herd
    [IMPERIUM_TERRAIN_PLAIN]    = { 0.20f, 3, 6, 2, 1, 3 },
    [IMPERIUM_TERRAIN_RIVER]    = { 0.30f, 4, 6, 3, 1, 2 },
    [IMPERIUM_TERRAIN_COAST]    = { 0.10f, 2, 6, 6, 2, 2 },
    [IMPERIUM_TERRAIN_ISLAND]   = { 0.05f, 2, 2, 6, 2, 2 },
    [IMPERIUM_TERRAIN_FOREST]   = { 0.25f, 2, 6, 2, 1, 4 },
    [IMPERIUM_TERRAIN_MOUNTAIN] = { 0.00f, 2, 4, 1, 1, 3 },
    [IMPERIUM_TERRAIN_DESERT]   = { 0.00f, 3, 6, 1, 1, 2 },
    [IMPERIUM_TERRAIN_STEPPE]   = { 0.05f, 3, 6, 1, 1, 4 }
};

static struct {
    map_generator_result *r;
    const terrain_spec *spec;
    imperium_terrain_type type;
    int w;
    int h;
    uint32_t seed;
    int blueprint;
    int orientation;
    mapgen_random rng;
    int water_distance[MAX_TILES];
    int component[MAX_TILES];
    int component_size[MAX_TILES + 1];
    int queue[MAX_TILES];
    int candidates[MAX_TILES];
    int visit_mark[MAX_TILES];
    int visit_round;
    int way_cost[MAX_TILES];
    int previous[MAX_TILES];
} g;

// --- random numbers ---

static int random_below(int max)
{
    return mapgen_random_below(&g.rng, max);
}

static float random_unit(void)
{
    return mapgen_random_unit(&g.rng);
}

// --- grid helpers ---

static int offset(int x, int y)
{
    return y * g.w + x;
}

static int is_inside(int x, int y)
{
    return x >= 0 && y >= 0 && x < g.w && y < g.h;
}

static int is_edge(int x, int y)
{
    return x == 0 || y == 0 || x == g.w - 1 || y == g.h - 1;
}

static int distance_squared(int x1, int y1, int x2, int y2)
{
    return (x1 - x2) * (x1 - x2) + (y1 - y2) * (y1 - y2);
}

static uint8_t *tile(int x, int y)
{
    return &g.r->tiles[offset(x, y)];
}

static int is_passable(int t)
{
    return t != GEN_TILE_WATER && t != GEN_TILE_ROCK;
}

/** Whether the game lets people walk over the tile. Trees, shrubs and marsh have to be cleared first. */
static int is_open(int t)
{
    return t == GEN_TILE_LAND || t == GEN_TILE_MEADOW;
}

static int count_water_neighbours(int x, int y)
{
    int count = 0;
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            if ((dx || dy) && is_inside(x + dx, y + dy) && *tile(x + dx, y + dy) == GEN_TILE_WATER) {
                count++;
            }
        }
    }
    return count;
}

/** Removes single water tiles and fills single land holes so that water graphics fit together. */
static void smooth_water(void)
{
    for (int pass = 0; pass < 2; pass++) {
        for (int y = 0; y < g.h; y++) {
            for (int x = 0; x < g.w; x++) {
                int water = count_water_neighbours(x, y);
                uint8_t *t = tile(x, y);
                if (*t == GEN_TILE_WATER && water < 3) {
                    *t = GEN_TILE_LAND;
                } else if (*t != GEN_TILE_WATER && water >= 6) {
                    *t = GEN_TILE_WATER;
                }
            }
        }
    }
}

static void calculate_water_distance(void)
{
    int head = 0;
    int tail = 0;
    for (int i = 0; i < g.w * g.h; i++) {
        if (g.r->tiles[i] == GEN_TILE_WATER) {
            g.water_distance[i] = 0;
            g.queue[tail++] = i;
        } else {
            g.water_distance[i] = WATER_DISTANCE_MAX;
        }
    }
    while (head < tail) {
        int i = g.queue[head++];
        int x = i % g.w;
        int y = i / g.w;
        int next = g.water_distance[i] + 1;
        if (next >= WATER_DISTANCE_MAX) {
            continue;
        }
        static const int DX[4] = { 1, -1, 0, 0 };
        static const int DY[4] = { 0, 0, 1, -1 };
        for (int d = 0; d < 4; d++) {
            int nx = x + DX[d];
            int ny = y + DY[d];
            if (is_inside(nx, ny) && g.water_distance[offset(nx, ny)] > next) {
                g.water_distance[offset(nx, ny)] = next;
                g.queue[tail++] = offset(nx, ny);
            }
        }
    }
}

/** Meadows on the banks and marsh at the water's edge. */
static void place_banks(void)
{
    uint32_t salt = g.seed + 104729u;
    for (int i = 0; i < g.w * g.h; i++) {
        uint8_t *t = &g.r->tiles[i];
        if (*t != GEN_TILE_LAND && *t != GEN_TILE_SHRUB) {
            continue;
        }
        int d = g.water_distance[i];
        if (d == 1 && random_unit() < g.spec->marsh) {
            *t = GEN_TILE_MARSH;
        } else if (d <= g.spec->bank_width &&
            mapgen_noise_fractal(salt, (float) (i % g.w), (float) (i / g.w), 4.0f) > 0.35f + 0.05f * d) {
            *t = GEN_TILE_MEADOW;
        }
    }
}

/** Clears a straight band of land from (x1, y1) to (x2, y2). */
static void carve_land_band(int x1, int y1, int x2, int y2, int half_width)
{
    int steps = abs(x2 - x1) > abs(y2 - y1) ? abs(x2 - x1) : abs(y2 - y1);
    if (steps == 0) {
        steps = 1;
    }
    for (int s = 0; s <= steps; s++) {
        int cx = x1 + (x2 - x1) * s / steps;
        int cy = y1 + (y2 - y1) * s / steps;
        for (int dy = -half_width; dy <= half_width; dy++) {
            for (int dx = -half_width; dx <= half_width; dx++) {
                if (is_inside(cx + dx, cy + dy)) {
                    *tile(cx + dx, cy + dy) = GEN_TILE_LAND;
                }
            }
        }
    }
}

// --- connectivity ---

/**
 * Labels connected areas of tiles that match `want_water` (water, or passable land).
 * @return id of the largest area, or NO_COMPONENT
 */
static int label_components(int want_water, int prefer_edge)
{
    memset(g.component, 0, sizeof(int) * g.w * g.h);
    int next_id = 1;
    int best_id = NO_COMPONENT;
    int best_score = 0;
    for (int start = 0; start < g.w * g.h; start++) {
        uint8_t t = g.r->tiles[start];
        int matches = want_water ? t == GEN_TILE_WATER : is_passable(t);
        if (!matches || g.component[start]) {
            continue;
        }
        int id = next_id++;
        int head = 0;
        int tail = 0;
        int size = 0;
        int edge_tiles = 0;
        g.queue[tail++] = start;
        g.component[start] = id;
        while (head < tail) {
            int i = g.queue[head++];
            int x = i % g.w;
            int y = i / g.w;
            size++;
            if (is_edge(x, y)) {
                edge_tiles++;
            }
            static const int DX[4] = { 1, -1, 0, 0 };
            static const int DY[4] = { 0, 0, 1, -1 };
            for (int d = 0; d < 4; d++) {
                int nx = x + DX[d];
                int ny = y + DY[d];
                if (!is_inside(nx, ny)) {
                    continue;
                }
                int n = offset(nx, ny);
                uint8_t nt = g.r->tiles[n];
                int n_matches = want_water ? nt == GEN_TILE_WATER : is_passable(nt);
                if (n_matches && !g.component[n]) {
                    g.component[n] = id;
                    g.queue[tail++] = n;
                }
            }
        }
        g.component_size[id] = size;
        int score = prefer_edge ? edge_tiles : size;
        if (score > best_score) {
            best_score = score;
            best_id = id;
        }
    }
    return best_id;
}

/** Collects the edge tiles of a component into g.candidates. */
static int collect_edge_tiles(int component)
{
    int count = 0;
    for (int y = 0; y < g.h; y++) {
        for (int x = 0; x < g.w; x++) {
            if (is_edge(x, y) && g.component[offset(x, y)] == component) {
                g.candidates[count++] = offset(x, y);
            }
        }
    }
    return count;
}

static int farthest_candidate(int count, int from_x, int from_y)
{
    int best = 0;
    int best_distance = -1;
    for (int c = 0; c < count; c++) {
        int x = g.candidates[c] % g.w;
        int y = g.candidates[c] / g.w;
        int d = distance_squared(x, y, from_x, from_y);
        if (d > best_distance) {
            best_distance = d;
            best = c;
        }
    }
    return g.candidates[best];
}

static map_generator_point point_from_offset(int i)
{
    map_generator_point p = { i % g.w, i / g.w };
    return p;
}

static void clear_around(map_generator_point p)
{
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            if (is_inside(p.x + dx, p.y + dy) && is_passable(*tile(p.x + dx, p.y + dy))) {
                *tile(p.x + dx, p.y + dy) = GEN_TILE_LAND;
            }
        }
    }
}

/**
 * Where the game will put the flag of a point: like map_tiles_add_entry_exit_flags(), the first clear tile
 * (land or meadow) in growing squares around the point, row by row. Returns -1 if there is none.
 */
static int flag_offset(int x, int y)
{
    for (int radius = 1; radius < 10; radius++) {
        for (int yy = y - radius; yy <= y + radius; yy++) {
            for (int xx = x - radius; xx <= x + radius; xx++) {
                if (!is_inside(xx, yy) || (xx == x && yy == y)) {
                    continue;
                }
                uint8_t t = *tile(xx, yy);
                if (t == GEN_TILE_LAND || t == GEN_TILE_MEADOW) {
                    return offset(xx, yy);
                }
            }
        }
    }
    return -1;
}

/** Counts the passable tiles reachable from a tile through direct neighbours, stopping at the limit. */
static int count_reachable(int start, int limit)
{
    static const int DX[4] = { 1, -1, 0, 0 };
    static const int DY[4] = { 0, 0, 1, -1 };
    if (++g.visit_round == 0) {
        memset(g.visit_mark, 0, sizeof(g.visit_mark));
        g.visit_round = 1;
    }
    int head = 0;
    int tail = 0;
    g.queue[tail++] = start;
    g.visit_mark[start] = g.visit_round;
    while (head < tail && tail < limit) {
        int i = g.queue[head++];
        int x = i % g.w;
        int y = i / g.w;
        for (int d = 0; d < 4; d++) {
            int nx = x + DX[d];
            int ny = y + DY[d];
            if (!is_inside(nx, ny)) {
                continue;
            }
            int n = offset(nx, ny);
            if (g.visit_mark[n] != g.visit_round && is_passable(g.r->tiles[n])) {
                g.visit_mark[n] = g.visit_round;
                g.queue[tail++] = n;
            }
        }
    }
    return tail;
}

/**
 * Whether a point stays connected to its land once the game has put its flag, which blocks its tile like rock,
 * next to it. clear_around() runs first, as it will for the chosen points.
 */
static int stays_open(int candidate, int land_size)
{
    int x = candidate % g.w;
    int y = candidate / g.w;
    uint8_t saved[9];
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            if (is_inside(x + dx, y + dy)) {
                saved[(dy + 1) * 3 + dx + 1] = *tile(x + dx, y + dy);
            }
        }
    }
    map_generator_point p = { x, y };
    clear_around(p);
    int flag = flag_offset(x, y);
    uint8_t flag_tile = 0;
    if (flag >= 0) {
        flag_tile = g.r->tiles[flag];
        g.r->tiles[flag] = GEN_TILE_ROCK;
    }
    int needed = land_size / 2;
    int open = count_reachable(candidate, needed + 1) > needed;
    if (flag >= 0) {
        g.r->tiles[flag] = flag_tile;
    }
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            if (is_inside(x + dx, y + dy)) {
                *tile(x + dx, y + dy) = saved[(dy + 1) * 3 + dx + 1];
            }
        }
    }
    return open;
}

/**
 * Returns the chosen candidate if its flag cannot wall it in, otherwise the nearest candidate that stays open.
 * Draws no random numbers, so maps whose points were open keep their layout.
 */
static int open_candidate(int count, int chosen, int land_size)
{
    if (stays_open(chosen, land_size)) {
        return chosen;
    }
    int chosen_x = chosen % g.w;
    int chosen_y = chosen / g.w;
    int best = chosen;
    int best_distance = -1;
    for (int c = 0; c < count; c++) {
        int x = g.candidates[c] % g.w;
        int y = g.candidates[c] / g.w;
        int d = distance_squared(x, y, chosen_x, chosen_y);
        if ((best_distance < 0 || d < best_distance) && stays_open(g.candidates[c], land_size)) {
            best_distance = d;
            best = g.candidates[c];
        }
    }
    return best;
}

/**
 * Clears a way through trees, shrubs and marsh between two points of the same land, along the route with the
 * fewest tiles to clear. The way is three tiles wide where there is no water or rock.
 */
static void open_way(int from, int to)
{
    static const int DX[4] = { 1, -1, 0, 0 };
    static const int DY[4] = { 0, 0, 1, -1 };
    // shortest path where only blocked tiles cost something: the open ones go to the current list, blocked ones to
    // the list of the next round
    static int next_round[MAX_TILES];
    for (int i = 0; i < g.w * g.h; i++) {
        g.previous[i] = -1;
        g.way_cost[i] = MAX_TILES;
    }
    int current = 0;
    int count = 1;
    int next_count = 0;
    g.queue[0] = from;
    g.previous[from] = from;
    g.way_cost[from] = 0;
    for (int cost = 0; count > 0; cost++) {
        for (current = 0; current < count; current++) {
            int i = g.queue[current];
            if (g.way_cost[i] != cost) {
                continue;
            }
            for (int d = 0; d < 4; d++) {
                int nx = i % g.w + DX[d];
                int ny = i / g.w + DY[d];
                if (!is_inside(nx, ny)) {
                    continue;
                }
                int n = offset(nx, ny);
                int t = g.r->tiles[n];
                int n_cost = cost + !is_open(t);
                if (!is_passable(t) || g.way_cost[n] <= n_cost) {
                    continue;
                }
                g.way_cost[n] = n_cost;
                g.previous[n] = i;
                if (n_cost == cost) {
                    g.queue[count++] = n;
                } else {
                    next_round[next_count++] = n;
                }
            }
        }
        memcpy(g.queue, next_round, sizeof(int) * next_count);
        count = next_count;
        next_count = 0;
    }
    if (g.previous[to] < 0 || g.way_cost[to] == 0) {
        return;
    }
    for (int i = to; ; i = g.previous[i]) {
        // only where something is in the way: meadows next to an open way stay
        for (int dy = -1; dy <= 1; dy++) {
            for (int dx = -1; dx <= 1; dx++) {
                int x = i % g.w + dx;
                int y = i / g.w + dy;
                if (is_inside(x, y) && is_passable(*tile(x, y)) && !is_open(*tile(x, y))) {
                    *tile(x, y) = GEN_TILE_LAND;
                }
            }
        }
        if (i == from) {
            break;
        }
    }
}

/**
 * Makes sure that people can walk from the entry to the exit and enemies from their invasion points to the entry,
 * also with the flags of entry and exit on the map.
 */
static void open_ways(void)
{
    int entry = offset(g.r->entry.x, g.r->entry.y);
    int exit_point = offset(g.r->exit.x, g.r->exit.y);
    // clearing tiles can move a flag that had no place right next to its point: then look again
    for (int pass = 0; pass < 4; pass++) {
        int entry_flag = flag_offset(g.r->entry.x, g.r->entry.y);
        uint8_t entry_tile = entry_flag >= 0 ? g.r->tiles[entry_flag] : 0;
        if (entry_flag >= 0) {
            g.r->tiles[entry_flag] = GEN_TILE_ROCK;
        }
        int exit_flag = flag_offset(g.r->exit.x, g.r->exit.y);
        uint8_t exit_tile = exit_flag >= 0 ? g.r->tiles[exit_flag] : 0;
        if (exit_flag >= 0) {
            g.r->tiles[exit_flag] = GEN_TILE_ROCK;
        }
        open_way(entry, exit_point);
        for (int i = 0; i < g.r->num_invasion; i++) {
            open_way(offset(g.r->invasion[i].x, g.r->invasion[i].y), entry);
        }
        if (exit_flag >= 0) {
            g.r->tiles[exit_flag] = exit_tile;
        }
        if (entry_flag >= 0) {
            g.r->tiles[entry_flag] = entry_tile;
        }
        if (flag_offset(g.r->entry.x, g.r->entry.y) == entry_flag &&
            flag_offset(g.r->exit.x, g.r->exit.y) == exit_flag) {
            break;
        }
    }
}

static void shuffle_candidates(int count)
{
    for (int i = count - 1; i > 0; i--) {
        int j = random_below(i + 1);
        int tmp = g.candidates[i];
        g.candidates[i] = g.candidates[j];
        g.candidates[j] = tmp;
    }
}

static int is_far_from(int x, int y, const map_generator_point *points, int num_points, int min_distance)
{
    for (int p = 0; p < num_points; p++) {
        if (points[p].x >= 0 && distance_squared(x, y, points[p].x, points[p].y) < min_distance * min_distance) {
            return 0;
        }
    }
    return 1;
}

/**
 * Picks up to `max` spread out points from g.candidates.
 * Points keep `min_distance` to each other and to the `avoid` points.
 */
static int choose_spread_points(int count, map_generator_point *out, int max, int min_distance,
    const map_generator_point *avoid, int num_avoid, int min_avoid_distance)
{
    shuffle_candidates(count);
    int chosen = 0;
    for (int c = 0; c < count && chosen < max; c++) {
        int x = g.candidates[c] % g.w;
        int y = g.candidates[c] / g.w;
        if (is_far_from(x, y, out, chosen, min_distance) &&
            is_far_from(x, y, avoid, num_avoid, min_avoid_distance)) {
            out[chosen++] = point_from_offset(g.candidates[c]);
        }
    }
    return chosen;
}

static int all_water_around(int x, int y, int radius)
{
    for (int dy = -radius; dy <= radius; dy++) {
        for (int dx = -radius; dx <= radius; dx++) {
            if (!is_inside(x + dx, y + dy) || *tile(x + dx, y + dy) != GEN_TILE_WATER) {
                return 0;
            }
        }
    }
    return 1;
}

static void place_water_points(void)
{
    int has_sea_or_river = g.type == IMPERIUM_TERRAIN_RIVER || g.type == IMPERIUM_TERRAIN_COAST ||
        g.type == IMPERIUM_TERRAIN_ISLAND;
    int water = label_components(1, has_sea_or_river);
    if (water == NO_COMPONENT) {
        return;
    }
    if (has_sea_or_river) {
        int count = collect_edge_tiles(water);
        if (count >= 2) {
            int entry = g.candidates[random_below(count)];
            g.r->river_entry = point_from_offset(entry);
            g.r->river_exit = point_from_offset(farthest_candidate(count, entry % g.w, entry / g.w));
        }
    }
    int count = 0;
    int radius = g.spec->fish_radius;
    for (int y = 0; y < g.h; y++) {
        for (int x = 0; x < g.w; x++) {
            if (g.component[offset(x, y)] == water && all_water_around(x, y, radius)) {
                g.candidates[count++] = offset(x, y);
            }
        }
    }
    map_generator_point avoid[2] = { g.r->river_entry, g.r->river_exit };
    g.r->num_fish = choose_spread_points(count, g.r->fish, g.spec->fish_points, 8, avoid, 2, 4);
}

static int place_land_points(void)
{
    int land = label_components(0, 0);
    if (land == NO_COMPONENT) {
        return 0;
    }
    int min_size = g.type == IMPERIUM_TERRAIN_ISLAND ? g.w * g.h / 8 : g.w * g.h / 5;
    if (g.component_size[land] < min_size) {
        return 0;
    }
    int count = collect_edge_tiles(land);
    if (count < 2) {
        return 0;
    }
    // two sweeps: the farthest tile from a random one, then the farthest from that
    int start = g.candidates[random_below(count)];
    int land_size = g.component_size[land];
    int entry = open_candidate(count, farthest_candidate(count, start % g.w, start / g.w), land_size);
    g.r->entry = point_from_offset(entry);
    g.r->exit = point_from_offset(open_candidate(count, farthest_candidate(count, entry % g.w, entry / g.w),
        land_size));
    clear_around(g.r->entry);
    clear_around(g.r->exit);

    map_generator_point avoid[2] = { g.r->entry, g.r->exit };
    int min_distance = g.type == IMPERIUM_TERRAIN_ISLAND ? 2 : 12;
    int max_invasion = g.spec->invasion_points;
    if (max_invasion > MAP_GENERATOR_MAX_INVASION_POINTS) {
        max_invasion = MAP_GENERATOR_MAX_INVASION_POINTS;
    }
    g.r->num_invasion = choose_spread_points(count, g.r->invasion, max_invasion, min_distance, avoid, 2,
        g.type == IMPERIUM_TERRAIN_ISLAND ? 3 : 10);
    for (int i = 0; i < g.r->num_invasion; i++) {
        clear_around(g.r->invasion[i]);
    }
    open_ways();

    count = 0;
    for (int i = 0; i < g.w * g.h; i++) {
        uint8_t t = g.r->tiles[i];
        if (g.component[i] == land && (t == GEN_TILE_MEADOW || t == GEN_TILE_LAND || t == GEN_TILE_SHRUB)) {
            g.candidates[count++] = i;
        }
    }
    g.r->num_herd = choose_spread_points(count, g.r->herd, g.spec->herd_points, 15, avoid, 2, 25);
    return 1;
}

static void reset_result(void)
{
    static const map_generator_point NONE = { -1, -1 };
    memset(g.r->tiles, GEN_TILE_LAND, sizeof(g.r->tiles));
    g.r->width = g.w;
    g.r->height = g.h;
    g.r->entry = g.r->exit = g.r->river_entry = g.r->river_exit = NONE;
    for (int i = 0; i < MAP_GENERATOR_MAX_INVASION_POINTS; i++) {
        g.r->invasion[i] = NONE;
    }
    for (int i = 0; i < MAP_GENERATOR_MAX_FISH_POINTS; i++) {
        g.r->fish[i] = NONE;
    }
    for (int i = 0; i < MAP_GENERATOR_MAX_HERD_POINTS; i++) {
        g.r->herd[i] = NONE;
    }
    g.r->num_invasion = g.r->num_fish = g.r->num_herd = 0;
}

static int generate_attempt(int last_attempt)
{
    reset_result();
    map_blueprints_paint(g.type, g.blueprint, g.orientation, g.seed, g.w, g.h, g.r->tiles);
    smooth_water();
    calculate_water_distance();
    place_banks();
    if (last_attempt) {
        // make sure the map can be crossed
        carve_land_band(0, g.h / 2, g.w - 1, g.h / 2, 1);
    }
    if (!place_land_points()) {
        return 0;
    }
    place_water_points();
    return 1;
}

int map_generator_num_variants(imperium_terrain_type type)
{
    return map_blueprints_count(type) * MAP_BLUEPRINT_ORIENTATIONS;
}

int map_generator_generate(imperium_terrain_type type, uint32_t seed, int variant, int width, int height,
    map_generator_result *result)
{
    if (!result || type < 0 || type >= IMPERIUM_TERRAIN_MAX ||
        width < 40 || height < 40 || width > MAP_GENERATOR_MAX_SIZE || height > MAP_GENERATOR_MAX_SIZE) {
        return 0;
    }
    int num_variants = map_generator_num_variants(type);
    if (variant < 0) {
        variant = (int) (mapgen_noise_hash(seed, 3, 5) % (uint32_t) num_variants);
    }
    variant %= num_variants;
    g.r = result;
    g.type = type;
    g.spec = &SPECS[type];
    g.w = width;
    g.h = height;
    g.blueprint = variant % map_blueprints_count(type);
    g.orientation = variant / map_blueprints_count(type);
    for (int attempt = 0; attempt < MAX_ATTEMPTS; attempt++) {
        g.seed = seed + attempt * 2654435761u;
        mapgen_random_init(&g.rng, g.seed ^ (uint32_t) (width * 7919 + height));
        if (generate_attempt(attempt == MAX_ATTEMPTS - 1)) {
            return 1;
        }
    }
    return 0;
}
