#include "map_generator.h"

#include <stdlib.h>
#include <string.h>

#define MAX_TILES (MAP_GENERATOR_MAX_SIZE * MAP_GENERATOR_MAX_SIZE)
#define MAX_ATTEMPTS 8
#define WATER_DISTANCE_MAX 6
#define NO_COMPONENT 0

/** Parameters of a terrain type. Fractions are shares of all tiles of the map. */
typedef struct {
    float noise_scale;          /**< Size of hills and forests in tiles */
    float water;                /**< Lakes: share of the lowest tiles that become water */
    float rock;                 /**< Share of the highest land tiles that become rocks */
    float tree;                 /**< Share of land tiles that become forest */
    float meadow;               /**< Share of land tiles that become meadow (farm land) */
    float shrub;                /**< Share of land tiles that become shrubs */
    float marsh;                /**< Chance that land next to water becomes marsh */
    float fertility_near_water; /**< How strongly meadows gather at water, 0 to 1 */
    float trees_near_water;     /**< How strongly trees gather at water, 0 to 1 */
    int invasion_points;
    int fish_points;
    int fish_radius;            /**< Water tiles around a fishing point */
    int herd_points;
} terrain_spec;

static const terrain_spec SPECS[IMPERIUM_TERRAIN_MAX] = {
    //                             scale  water  rock   tree   meadow shrub  marsh  fertW  treeW  inv fish rad herd
    [IMPERIUM_TERRAIN_PLAIN]    = { 28.0f, 0.04f, 0.02f, 0.14f, 0.26f, 0.04f, 0.20f, 0.20f, 0.10f, 6, 2, 1, 2 },
    [IMPERIUM_TERRAIN_RIVER]    = { 26.0f, 0.00f, 0.02f, 0.14f, 0.20f, 0.03f, 0.35f, 0.60f, 0.20f, 6, 3, 1, 1 },
    [IMPERIUM_TERRAIN_COAST]    = { 26.0f, 0.00f, 0.03f, 0.13f, 0.17f, 0.04f, 0.10f, 0.20f, 0.10f, 6, 6, 2, 1 },
    [IMPERIUM_TERRAIN_ISLAND]   = { 22.0f, 0.00f, 0.04f, 0.08f, 0.07f, 0.05f, 0.05f, 0.20f, 0.10f, 2, 6, 2, 1 },
    [IMPERIUM_TERRAIN_FOREST]   = { 24.0f, 0.05f, 0.03f, 0.42f, 0.12f, 0.05f, 0.25f, 0.20f, 0.00f, 6, 2, 1, 2 },
    [IMPERIUM_TERRAIN_MOUNTAIN] = { 18.0f, 0.02f, 0.30f, 0.16f, 0.08f, 0.05f, 0.00f, 0.30f, 0.00f, 4, 1, 1, 2 },
    [IMPERIUM_TERRAIN_DESERT]   = { 30.0f, 0.02f, 0.07f, 0.02f, 0.05f, 0.05f, 0.00f, 1.00f, 1.00f, 6, 1, 1, 1 },
    [IMPERIUM_TERRAIN_STEPPE]   = { 34.0f, 0.015f, 0.02f, 0.03f, 0.40f, 0.10f, 0.05f, 0.20f, 0.30f, 6, 1, 1, 4 }
};

static struct {
    map_generator_result *r;
    const terrain_spec *spec;
    imperium_terrain_type type;
    int w;
    int h;
    uint32_t seed;
    uint32_t rng;
    float height[MAX_TILES];
    float moisture[MAX_TILES];
    float fertility[MAX_TILES];
    float sort_buffer[MAX_TILES];
    float score[MAX_TILES];
    int water_distance[MAX_TILES];
    int component[MAX_TILES];
    int component_size[MAX_TILES + 1];
    int queue[MAX_TILES];
    int candidates[MAX_TILES];
} g;

// --- random numbers and noise ---

static uint32_t hash3(uint32_t seed, int x, int y)
{
    uint32_t h = seed * 0x9E3779B1u ^ (uint32_t) x * 0x85EBCA77u ^ (uint32_t) y * 0xC2B2AE3Du;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return h;
}

static uint32_t next_random(void)
{
    uint32_t x = g.rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g.rng = x;
    return x;
}

static int random_below(int max)
{
    return max > 0 ? (int) (next_random() % (uint32_t) max) : 0;
}

static float random_unit(void)
{
    return (next_random() & 0xffffff) / (float) 0x1000000;
}

static float lattice(uint32_t seed, int x, int y)
{
    return (hash3(seed, x, y) & 0xffffff) / (float) 0x1000000;
}

static float smoothstep(float t)
{
    return t * t * (3.0f - 2.0f * t);
}

static float value_noise(uint32_t seed, float x, float y)
{
    int x0 = (int) x;
    int y0 = (int) y;
    float fx = smoothstep(x - x0);
    float fy = smoothstep(y - y0);
    float a = lattice(seed, x0, y0);
    float b = lattice(seed, x0 + 1, y0);
    float c = lattice(seed, x0, y0 + 1);
    float d = lattice(seed, x0 + 1, y0 + 1);
    float top = a + (b - a) * fx;
    float bottom = c + (d - c) * fx;
    return top + (bottom - top) * fy;
}

static float fractal_noise(uint32_t seed, int x, int y, float scale)
{
    float sum = 0.0f;
    float total = 0.0f;
    float amplitude = 1.0f;
    float frequency = 1.0f / scale;
    for (int octave = 0; octave < 4; octave++) {
        sum += amplitude * value_noise(seed + octave * 1013u, x * frequency, y * frequency);
        total += amplitude;
        amplitude *= 0.5f;
        frequency *= 2.0f;
    }
    return sum / total;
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

static int compare_floats_descending(const void *a, const void *b)
{
    float fa = *(const float *) a;
    float fb = *(const float *) b;
    return (fa < fb) - (fa > fb);
}

/**
 * Turns the best scoring GEN_TILE_LAND tiles into `type`, so that `share` of all map tiles are selected.
 * Ties at the threshold are only taken until the wanted number is reached.
 */
static void set_tiles_above(const float *score, float share, map_generator_tile type)
{
    int count = 0;
    for (int i = 0; i < g.w * g.h; i++) {
        if (g.r->tiles[i] == GEN_TILE_LAND) {
            g.sort_buffer[count++] = score[i];
        }
    }
    int wanted = (int) (share * g.w * g.h);
    if (wanted <= 0 || count == 0) {
        return;
    }
    if (wanted > count) {
        wanted = count;
    }
    qsort(g.sort_buffer, count, sizeof(float), compare_floats_descending);
    float threshold = g.sort_buffer[wanted - 1];
    int selected = 0;
    for (int i = 0; i < g.w * g.h; i++) {
        if (g.r->tiles[i] == GEN_TILE_LAND && score[i] > threshold) {
            g.r->tiles[i] = type;
            selected++;
        }
    }
    for (int i = 0; i < g.w * g.h && selected < wanted; i++) {
        if (g.r->tiles[i] == GEN_TILE_LAND && score[i] == threshold) {
            g.r->tiles[i] = type;
            selected++;
        }
    }
}

// --- terrain shapes ---

static void create_noise_fields(void)
{
    float scale = g.spec->noise_scale;
    for (int y = 0; y < g.h; y++) {
        for (int x = 0; x < g.w; x++) {
            int i = offset(x, y);
            g.height[i] = fractal_noise(g.seed, x, y, scale);
            g.moisture[i] = fractal_noise(g.seed + 7919u, x, y, scale * 0.8f);
            g.fertility[i] = fractal_noise(g.seed + 104729u, x, y, scale * 0.7f);
        }
    }
}

static void shape_coast(void)
{
    int side = random_below(4);
    for (int y = 0; y < g.h; y++) {
        for (int x = 0; x < g.w; x++) {
            float d;
            switch (side) {
                case 0: d = x / (float) g.w; break;
                case 1: d = (g.w - 1 - x) / (float) g.w; break;
                case 2: d = y / (float) g.h; break;
                default: d = (g.h - 1 - y) / (float) g.h; break;
            }
            int i = offset(x, y);
            if (0.65f * d + 0.35f * g.height[i] < 0.30f) {
                g.r->tiles[i] = GEN_TILE_WATER;
            }
        }
    }
}

static void shape_island(void)
{
    float cx = (g.w - 1) / 2.0f;
    float cy = (g.h - 1) / 2.0f;
    for (int y = 0; y < g.h; y++) {
        for (int x = 0; x < g.w; x++) {
            float dx = (x - cx) / cx;
            float dy = (y - cy) / cy;
            float r2 = dx * dx + dy * dy;
            int i = offset(x, y);
            if (0.55f * (1.0f - r2) + 0.45f * g.height[i] < 0.42f) {
                g.r->tiles[i] = GEN_TILE_WATER;
            }
        }
    }
}

static void shape_lakes(void)
{
    if (g.spec->water <= 0.0f) {
        return;
    }
    // lakes in the lowest places: invert the height so the lowest tiles score highest
    for (int i = 0; i < g.w * g.h; i++) {
        g.score[i] = 1.0f - g.height[i];
    }
    set_tiles_above(g.score, g.spec->water, GEN_TILE_WATER);
}

static void carve_river(void)
{
    int horizontal = random_below(2);
    int length = horizontal ? g.w : g.h;
    int across = horizontal ? g.h : g.w;
    uint32_t seed = g.seed + 31337u;
    int previous_center = -1;
    for (int t = 0; t < length; t++) {
        float wave = value_noise(seed, t / 32.0f, 0.5f);
        int center = (int) (across * (0.25f + 0.5f * wave));
        int width = 3 + (int) (3.0f * value_noise(seed + 1u, t / 18.0f, 0.5f));
        int from = center - width / 2;
        int to = from + width - 1;
        // close gaps when the river bends quickly
        if (previous_center >= 0) {
            if (previous_center < from) {
                from = previous_center;
            } else if (previous_center > to) {
                to = previous_center;
            }
        }
        for (int a = from; a <= to; a++) {
            int x = horizontal ? t : a;
            int y = horizontal ? a : t;
            if (is_inside(x, y)) {
                *tile(x, y) = GEN_TILE_WATER;
            }
        }
        previous_center = center;
    }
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

static float closeness_to_water(int i)
{
    return (WATER_DISTANCE_MAX - g.water_distance[i]) / (float) WATER_DISTANCE_MAX;
}

static void place_land_features(void)
{
    const terrain_spec *spec = g.spec;
    set_tiles_above(g.height, spec->rock, GEN_TILE_ROCK);

    float *score = g.score;
    for (int i = 0; i < g.w * g.h; i++) {
        score[i] = (1.0f - spec->trees_near_water) * g.moisture[i] + spec->trees_near_water * closeness_to_water(i);
    }
    set_tiles_above(score, spec->tree, GEN_TILE_TREE);

    for (int i = 0; i < g.w * g.h; i++) {
        score[i] = (1.0f - spec->fertility_near_water) * g.fertility[i] +
            spec->fertility_near_water * closeness_to_water(i);
    }
    set_tiles_above(score, spec->meadow, GEN_TILE_MEADOW);

    for (int i = 0; i < g.w * g.h; i++) {
        score[i] = 1.0f - g.moisture[i];
    }
    set_tiles_above(score, spec->shrub, GEN_TILE_SHRUB);

    if (spec->marsh > 0.0f) {
        for (int i = 0; i < g.w * g.h; i++) {
            uint8_t t = g.r->tiles[i];
            if (g.water_distance[i] == 1 && (t == GEN_TILE_LAND || t == GEN_TILE_MEADOW) &&
                random_unit() < spec->marsh) {
                g.r->tiles[i] = GEN_TILE_MARSH;
            }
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

static void edge_point_for_side(int side, int *x, int *y)
{
    switch (side) {
        case 0: *x = 0; *y = g.h / 2; break;
        case 1: *x = g.w - 1; *y = g.h / 2; break;
        case 2: *x = g.w / 2; *y = 0; break;
        default: *x = g.w / 2; *y = g.h - 1; break;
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
    int entry = g.candidates[random_below(count)];
    g.r->entry = point_from_offset(entry);
    g.r->exit = point_from_offset(farthest_candidate(count, entry % g.w, entry / g.w));
    clear_around(g.r->entry);
    clear_around(g.r->exit);

    map_generator_point avoid[2] = { g.r->entry, g.r->exit };
    int min_distance = g.type == IMPERIUM_TERRAIN_ISLAND ? 2 : 12;
    int max_invasion = g.spec->invasion_points;
    if (max_invasion > MAP_GENERATOR_MAX_INVASION_POINTS) {
        max_invasion = MAP_GENERATOR_MAX_INVASION_POINTS;
    }
    g.r->num_invasion = choose_spread_points(count, g.r->invasion, max_invasion, min_distance, avoid, 2,
        g.type == IMPERIUM_TERRAIN_ISLAND ? 0 : 10);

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
    create_noise_fields();
    switch (g.type) {
        case IMPERIUM_TERRAIN_COAST:
            shape_coast();
            break;
        case IMPERIUM_TERRAIN_ISLAND:
            shape_island();
            break;
        case IMPERIUM_TERRAIN_RIVER:
            carve_river();
            break;
        default:
            break;
    }
    shape_lakes();
    smooth_water();
    calculate_water_distance();
    place_land_features();

    if (g.type == IMPERIUM_TERRAIN_ISLAND) {
        // a narrow land bridge connects the island with the mainland at the map edge
        int x, y;
        edge_point_for_side(random_below(4), &x, &y);
        carve_land_band(g.w / 2, g.h / 2, x, y, 2);
    }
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

int map_generator_generate(imperium_terrain_type type, uint32_t seed, int width, int height,
    map_generator_result *result)
{
    if (!result || type < 0 || type >= IMPERIUM_TERRAIN_MAX ||
        width < 40 || height < 40 || width > MAP_GENERATOR_MAX_SIZE || height > MAP_GENERATOR_MAX_SIZE) {
        return 0;
    }
    g.r = result;
    g.type = type;
    g.spec = &SPECS[type];
    g.w = width;
    g.h = height;
    for (int attempt = 0; attempt < MAX_ATTEMPTS; attempt++) {
        g.seed = seed + attempt * 2654435761u;
        g.rng = hash3(g.seed, width, height) | 1u;
        if (generate_attempt(attempt == MAX_ATTEMPTS - 1)) {
            return 1;
        }
    }
    return 0;
}
