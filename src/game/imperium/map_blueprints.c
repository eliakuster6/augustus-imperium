#include "map_blueprints.h"

#include "game/imperium/map_generator.h"
#include "game/imperium/map_noise.h"

#include <math.h>

#define MAX_TILES (MAP_GENERATOR_MAX_SIZE * MAP_GENERATOR_MAX_SIZE)
#define MAX_CONTROL_POINTS 12
#define PATH_STEPS 10
#define MAX_PATH_POINTS (MAX_CONTROL_POINTS * PATH_STEPS + 1)
#define BLUEPRINTS_PER_TERRAIN 3
/** How far the edges of all shapes wander, as a share of the map */
#define WARP 0.07f

/** Which tiles a shape may paint over */
typedef enum {
    ON_LAND,  /**< plain land, meadow and shrubs */
    ON_DRY,   /**< every tile but water */
    ON_ANY    /**< every tile */
} paint_mode;

static struct {
    int w;
    int h;
    uint8_t *tiles;
    uint32_t seed;
    uint32_t salt;
    mapgen_random rnd;
    float u[MAX_TILES]; /**< Position of the tile in blueprint space (0 to 1), turned and with wavy edges */
    float v[MAX_TILES];
} c;

typedef struct {
    float x[MAX_PATH_POINTS];
    float y[MAX_PATH_POINTS];
    int n;
} path;

// --- basics ---

static float R(float low, float high)
{
    return mapgen_random_range(&c.rnd, low, high);
}

static int chance(float p)
{
    return mapgen_random_unit(&c.rnd) < p;
}

static uint32_t next_salt(void)
{
    c.salt += 7919u;
    return c.seed + c.salt;
}

/** Noise of about -0.3 to 0.3 at a tile, with features of `scale` tiles. */
static float noise_at(int i, uint32_t salt, float scale)
{
    return mapgen_noise_fractal(salt, (float) (i % c.w), (float) (i / c.w), scale) - 0.5f;
}

static int is_land(uint8_t t)
{
    return t == GEN_TILE_LAND || t == GEN_TILE_MEADOW || t == GEN_TILE_SHRUB;
}

static void put(int i, map_generator_tile tile, paint_mode mode)
{
    if (mode == ON_ANY || is_land(c.tiles[i]) || (mode == ON_DRY && c.tiles[i] != GEN_TILE_WATER)) {
        c.tiles[i] = (uint8_t) tile;
    }
}

/** Distance from an ellipse centre, 1 on its border. */
static float ellipse(int i, float cx, float cy, float rx, float ry)
{
    float du = (c.u[i] - cx) / rx;
    float dv = (c.v[i] - cy) / ry;
    return sqrtf(du * du + dv * dv);
}

static void setup(int orientation)
{
    uint32_t warp_u = next_salt();
    uint32_t warp_v = next_salt();
    float scale = c.w * 0.22f;
    for (int y = 0; y < c.h; y++) {
        for (int x = 0; x < c.w; x++) {
            int i = y * c.w + x;
            float a = (x + 0.5f) / c.w;
            float b = (y + 0.5f) / c.h;
            if (orientation & 1) {
                float t = a;
                a = b;
                b = t;
            }
            if (orientation & 2) {
                a = 1.0f - a;
            }
            if (orientation & 4) {
                b = 1.0f - b;
            }
            c.u[i] = a + WARP * 2.0f * noise_at(i, warp_u, scale);
            c.v[i] = b + WARP * 2.0f * noise_at(i, warp_v, scale);
        }
    }
}

// --- paths: smooth lines through control points ---

static void path_build(path *p, const float *points, int n)
{
    p->n = 0;
    for (int s = 0; s < n - 1; s++) {
        int i0 = s > 0 ? s - 1 : s;
        int i3 = s + 2 < n ? s + 2 : s + 1;
        float x0 = points[2 * i0], y0 = points[2 * i0 + 1];
        float x1 = points[2 * s], y1 = points[2 * s + 1];
        float x2 = points[2 * s + 2], y2 = points[2 * s + 3];
        float x3 = points[2 * i3], y3 = points[2 * i3 + 1];
        for (int k = 0; k < PATH_STEPS; k++) {
            float t = k / (float) PATH_STEPS;
            float t2 = t * t;
            float t3 = t2 * t;
            // Catmull-Rom spline
            p->x[p->n] = 0.5f * (2 * x1 + (-x0 + x2) * t + (2 * x0 - 5 * x1 + 4 * x2 - x3) * t2 +
                (-x0 + 3 * x1 - 3 * x2 + x3) * t3);
            p->y[p->n] = 0.5f * (2 * y1 + (-y0 + y2) * t + (2 * y0 - 5 * y1 + 4 * y2 - y3) * t2 +
                (-y0 + 3 * y1 - 3 * y2 + y3) * t3);
            p->n++;
        }
    }
    p->x[p->n] = points[2 * (n - 1)];
    p->y[p->n] = points[2 * (n - 1) + 1];
    p->n++;
}

/**
 * Builds a winding line from (x0, y0) to (x1, y1) with `bends` bends of `amplitude` to alternating sides.
 * @return number of control points written to `points`
 */
static int meander(float *points, float x0, float y0, float x1, float y1, int bends, float amplitude)
{
    if (bends > MAX_CONTROL_POINTS - 2) {
        bends = MAX_CONTROL_POINTS - 2;
    }
    float dx = x1 - x0;
    float dy = y1 - y0;
    float length = sqrtf(dx * dx + dy * dy);
    float nx = length > 0 ? -dy / length : 0;
    float ny = length > 0 ? dx / length : 0;
    float side = chance(0.5f) ? 1.0f : -1.0f;
    int n = 0;
    points[n++] = x0;
    points[n++] = y0;
    for (int b = 1; b <= bends; b++) {
        float t = (b + R(-0.2f, 0.2f)) / (bends + 1);
        float offset = side * amplitude * R(0.6f, 1.2f);
        points[n++] = x0 + dx * t + nx * offset;
        points[n++] = y0 + dy * t + ny * offset;
        side = -side;
    }
    points[n++] = x1;
    points[n++] = y1;
    return n / 2;
}

/** Distance of a tile from a path in tiles, and where along the path (0 to 1) it is closest. */
static float path_distance(const path *p, int i, float *along)
{
    float best = 1e9f;
    float best_t = 0.0f;
    for (int s = 0; s < p->n - 1; s++) {
        float ax = p->x[s], ay = p->y[s];
        float bx = p->x[s + 1] - ax, by = p->y[s + 1] - ay;
        float len2 = bx * bx + by * by;
        float t = len2 > 0 ? ((c.u[i] - ax) * bx + (c.v[i] - ay) * by) / len2 : 0;
        if (t < 0) {
            t = 0;
        } else if (t > 1) {
            t = 1;
        }
        float ex = c.u[i] - (ax + bx * t);
        float ey = c.v[i] - (ay + by * t);
        float d = ex * ex + ey * ey;
        if (d < best) {
            best = d;
            best_t = (s + t) / (p->n - 1);
        }
    }
    if (along) {
        *along = best_t;
    }
    return sqrtf(best) * c.w;
}

// --- shapes ---

static void rough_blob(float cx, float cy, float rx, float ry, float roughness, float grain, map_generator_tile tile,
    paint_mode mode)
{
    uint32_t salt = next_salt();
    for (int i = 0; i < c.w * c.h; i++) {
        if (ellipse(i, cx, cy, rx, ry) + roughness * noise_at(i, salt, grain) < 1.0f) {
            put(i, tile, mode);
        }
    }
}

/** A filled shape with a rough border. */
static void blob(float cx, float cy, float rx, float ry, float roughness, map_generator_tile tile, paint_mode mode)
{
    rough_blob(cx, cy, rx, ry, roughness, 9.0f, tile, mode);
}

/** A forest: dense inside, loose groves and single trees towards its edge. */
static void forest(float cx, float cy, float rx, float ry, float density)
{
    uint32_t salt = next_salt();
    uint32_t clump_salt = next_salt();
    for (int i = 0; i < c.w * c.h; i++) {
        float d = ellipse(i, cx, cy, rx, ry) + 0.6f * noise_at(i, salt, 12.0f);
        if (d >= 1.3f) {
            continue;
        }
        float clump = noise_at(i, clump_salt, 3.5f) + 0.5f;
        float need = 0.2f + (d > 0.55f ? (d - 0.55f) * 0.9f : 0.0f) + (1.0f - density) * 0.35f;
        if (clump > need) {
            put(i, GEN_TILE_TREE, ON_LAND);
        }
    }
}

/** Scattered patches of a tile type in an area, e.g. meadows or shrubs. */
static void patches(float cx, float cy, float rx, float ry, float cover, map_generator_tile tile)
{
    uint32_t salt = next_salt();
    uint32_t patch_salt = next_salt();
    for (int i = 0; i < c.w * c.h; i++) {
        float d = ellipse(i, cx, cy, rx, ry) + 0.4f * noise_at(i, salt, 10.0f);
        if (d < 1.0f && noise_at(i, patch_salt, 6.0f) + 0.5f < cover + 0.2f * (1.0f - d)) {
            put(i, tile, ON_LAND);
        }
    }
}

/** Water along a path, `min_width` to `max_width` tiles wide. */
static void river(const float *points, int n, float min_width, float max_width)
{
    path p;
    path_build(&p, points, n);
    uint32_t salt = next_salt();
    for (int i = 0; i < c.w * c.h; i++) {
        float along;
        float d = path_distance(&p, i, &along);
        float width = min_width + (max_width - min_width) * mapgen_noise_value(salt, along * 7.0f, 0.5f);
        if (d < width * 0.5f) {
            put(i, GEN_TILE_WATER, ON_ANY);
        }
    }
}

/** Land along a path over water, e.g. a sandbar to the mainland. */
static void causeway(const float *points, int n, float width)
{
    path p;
    path_build(&p, points, n);
    for (int i = 0; i < c.w * c.h; i++) {
        if (path_distance(&p, i, 0) < width * 0.5f && c.tiles[i] == GEN_TILE_WATER) {
            c.tiles[i] = GEN_TILE_LAND;
        }
    }
}

/** A mountain ridge along a path: a chain of rocky peaks of different size, with shrubs and loose stones on
 * its slopes. Widths are in tiles. */
static void ridge(const float *points, int n, float min_width, float max_width)
{
    path p;
    path_build(&p, points, n);
    float step = 0.5f * min_width / c.w;
    float travelled = 0.0f;
    for (int s = 0; s < p.n - 1; s++) {
        float dx = p.x[s + 1] - p.x[s];
        float dy = p.y[s + 1] - p.y[s];
        travelled += sqrtf(dx * dx + dy * dy);
        if (travelled < step) {
            continue;
        }
        travelled = 0.0f;
        float r = 0.5f * R(min_width, max_width) / c.w;
        float ox = p.x[s] + R(-0.4f, 0.4f) * r;
        float oy = p.y[s] + R(-0.4f, 0.4f) * r;
        rough_blob(ox, oy, r * 1.7f, r * 1.6f, 1.2f, 4.0f, GEN_TILE_SHRUB, ON_LAND);
        rough_blob(ox, oy, r, r * R(0.7f, 1.2f), 1.3f, 4.0f, GEN_TILE_ROCK, ON_DRY);
        step = R(0.5f, 1.2f) * r;
    }
    uint32_t salt = next_salt();
    for (int i = 0; i < c.w * c.h; i++) {
        if (c.tiles[i] == GEN_TILE_SHRUB && noise_at(i, salt, 1.5f) > 0.2f) {
            c.tiles[i] = GEN_TILE_ROCK;
        }
    }
}

/** A rocky hill: a rock core with a ring of shrubs. */
static void outcrop(float cx, float cy, float r)
{
    if (r < 0.035f) {
        r = 0.035f;
    }
    blob(cx, cy, r * 1.6f, r * 1.5f, 0.6f, GEN_TILE_SHRUB, ON_LAND);
    blob(cx, cy, r, r * 0.9f, 0.7f, GEN_TILE_ROCK, ON_DRY);
}

/**
 * Sea along the top edge (v = 0) of blueprint space. The coast lies at `depth`; around `feature_u` the sea
 * reaches `feature_depth` further inland (a bay) or less far (a cape, when negative).
 */
static void sea(float depth, float feature_u, float feature_depth, float feature_width)
{
    uint32_t salt = next_salt();
    for (int i = 0; i < c.w * c.h; i++) {
        float f = (c.u[i] - feature_u) / feature_width;
        float coast = depth + feature_depth * expf(-f * f) + 0.06f * noise_at(i, salt, 14.0f);
        if (c.v[i] < coast) {
            put(i, GEN_TILE_WATER, ON_ANY);
        }
    }
}

static void fill(map_generator_tile tile)
{
    for (int i = 0; i < c.w * c.h; i++) {
        c.tiles[i] = (uint8_t) tile;
    }
}

/** Puts a few groves in the corners and along the edges of the map, away from the centre. */
static void edge_groves(int count, float size, float density)
{
    for (int k = 0; k < count; k++) {
        float a = R(0.0f, 6.2832f);
        float r = R(0.33f, 0.45f);
        forest(0.5f + r * cosf(a), 0.5f + r * sinf(a), size * R(0.7f, 1.3f), size * R(0.7f, 1.3f), density);
    }
}

// --- blueprints: plain ---

static void plain_hills_and_lake(void)
{
    blob(R(0.25f, 0.4f), R(0.25f, 0.4f), R(0.08f, 0.12f), R(0.06f, 0.1f), 0.5f, GEN_TILE_WATER, ON_ANY);
    forest(R(0.7f, 0.85f), R(0.15f, 0.3f), R(0.12f, 0.18f), R(0.1f, 0.16f), 0.9f);
    forest(R(0.1f, 0.25f), R(0.7f, 0.85f), R(0.1f, 0.15f), R(0.1f, 0.15f), 0.8f);
    outcrop(R(0.75f, 0.9f), R(0.7f, 0.9f), R(0.04f, 0.06f));
    outcrop(R(0.55f, 0.7f), R(0.85f, 0.95f), R(0.025f, 0.04f));
    patches(0.5f, 0.55f, 0.4f, 0.35f, 0.35f, GEN_TILE_MEADOW);
    edge_groves(2, 0.06f, 0.6f);
}

static void plain_brook_meadows(void)
{
    float points[2 * MAX_CONTROL_POINTS];
    int n = meander(points, R(0.2f, 0.4f), -0.1f, R(0.6f, 0.8f), 1.1f, 4, 0.08f);
    river(points, n, 2.0f, 4.0f);
    patches(0.5f, 0.5f, 0.5f, 0.5f, 0.3f, GEN_TILE_MEADOW);
    forest(R(0.05f, 0.2f), R(0.1f, 0.3f), R(0.1f, 0.15f), R(0.12f, 0.2f), 0.85f);
    forest(R(0.8f, 0.95f), R(0.6f, 0.85f), R(0.1f, 0.15f), R(0.1f, 0.15f), 0.85f);
    blob(R(0.7f, 0.85f), R(0.2f, 0.35f), R(0.04f, 0.06f), R(0.03f, 0.05f), 0.4f, GEN_TILE_WATER, ON_ANY);
    outcrop(R(0.1f, 0.25f), R(0.75f, 0.9f), R(0.035f, 0.05f));
    outcrop(R(0.75f, 0.9f), R(0.05f, 0.15f), R(0.03f, 0.045f));
    edge_groves(2, 0.05f, 0.6f);
}

static void plain_open_with_groves(void)
{
    for (int k = 0; k < 6; k++) {
        float a = k * 1.047f + R(-0.3f, 0.3f);
        float r = R(0.28f, 0.42f);
        forest(0.5f + r * cosf(a), 0.5f + r * sinf(a), R(0.04f, 0.08f), R(0.04f, 0.08f), R(0.6f, 0.9f));
    }
    blob(R(0.6f, 0.75f), R(0.55f, 0.7f), R(0.04f, 0.06f), R(0.03f, 0.05f), 0.4f, GEN_TILE_WATER, ON_ANY);
    blob(R(0.15f, 0.3f), R(0.4f, 0.55f), R(0.03f, 0.05f), R(0.03f, 0.04f), 0.4f, GEN_TILE_WATER, ON_ANY);
    ridge((const float[]) { R(0.75f, 0.85f), -0.05f, R(0.88f, 0.95f), R(0.15f, 0.25f), 1.05f, R(0.25f, 0.35f) },
        3, 3.0f, 7.0f);
    patches(0.5f, 0.5f, 0.45f, 0.45f, 0.4f, GEN_TILE_MEADOW);
    patches(R(0.2f, 0.8f), R(0.2f, 0.8f), 0.15f, 0.15f, 0.3f, GEN_TILE_SHRUB);
}

// --- blueprints: river ---

static void river_valley(void)
{
    float points[2 * MAX_CONTROL_POINTS];
    int n = meander(points, R(0.35f, 0.65f), -0.1f, R(0.35f, 0.65f), 1.1f, 5, 0.1f);
    river(points, n, 5.0f, 9.0f);
    forest(R(0.0f, 0.12f), R(0.0f, 0.3f), R(0.15f, 0.22f), R(0.2f, 0.3f), 0.95f);
    forest(R(0.88f, 1.0f), R(0.7f, 1.0f), R(0.15f, 0.22f), R(0.2f, 0.3f), 0.95f);
    edge_groves(3, 0.05f, 0.6f);
    outcrop(R(0.05f, 0.15f), R(0.8f, 0.92f), R(0.025f, 0.04f));
    patches(0.5f, 0.5f, 0.45f, 0.45f, 0.25f, GEN_TILE_MEADOW);
}

static void river_fork(void)
{
    float cx = R(0.4f, 0.6f);
    float cy = R(0.45f, 0.6f);
    float points[2 * MAX_CONTROL_POINTS];
    int n = meander(points, R(0.4f, 0.6f), -0.1f, cx, cy, 2, 0.07f);
    river(points, n, 5.0f, 8.0f);
    n = meander(points, cx, cy, R(0.3f, 0.7f), 1.1f, 3, 0.07f);
    river(points, n, 6.0f, 9.0f);
    n = meander(points, -0.1f, R(0.2f, 0.45f), cx, cy, 3, 0.06f);
    river(points, n, 3.0f, 5.0f);
    forest(R(0.75f, 0.95f), R(0.1f, 0.3f), R(0.12f, 0.18f), R(0.12f, 0.18f), 0.9f);
    forest(R(0.05f, 0.2f), R(0.75f, 0.95f), R(0.1f, 0.16f), R(0.1f, 0.16f), 0.85f);
    edge_groves(2, 0.05f, 0.6f);
    patches(0.6f, 0.6f, 0.4f, 0.4f, 0.25f, GEN_TILE_MEADOW);
}

static void river_bend(void)
{
    float reach = R(0.68f, 0.8f);
    float points[] = {
        -0.1f, R(0.15f, 0.25f),
        R(0.3f, 0.45f), R(0.12f, 0.2f),
        reach, R(0.3f, 0.4f),
        reach + R(-0.04f, 0.04f), R(0.6f, 0.7f),
        R(0.3f, 0.45f), R(0.8f, 0.88f),
        -0.1f, R(0.75f, 0.85f)
    };
    river(points, 6, 5.0f, 8.0f);
    // an oxbow lake left behind by the river
    blob(reach + R(0.08f, 0.12f), R(0.45f, 0.55f), R(0.03f, 0.04f), R(0.06f, 0.08f), 0.3f, GEN_TILE_WATER, ON_ANY);
    forest(R(0.85f, 1.0f), R(0.0f, 0.2f), R(0.12f, 0.2f), R(0.12f, 0.2f), 0.9f);
    forest(R(0.85f, 1.0f), R(0.8f, 1.0f), R(0.1f, 0.18f), R(0.1f, 0.18f), 0.9f);
    forest(R(0.0f, 0.15f), R(0.4f, 0.6f), R(0.06f, 0.1f), R(0.08f, 0.12f), 0.7f);
    patches(0.4f, 0.5f, 0.3f, 0.25f, 0.4f, GEN_TILE_MEADOW);
}

// --- blueprints: coast ---

static void coast_bay(void)
{
    float bay = R(0.35f, 0.65f);
    float bay_depth = R(0.3f, 0.4f);
    sea(R(0.1f, 0.15f), bay, 0.0f, 1.0f);
    blob(bay, 0.0f, R(0.22f, 0.28f), bay_depth, 0.3f, GEN_TILE_WATER, ON_ANY);
    outcrop(R(0.05f, 0.2f), R(0.75f, 0.92f), R(0.04f, 0.06f));
    forest(bay - R(0.25f, 0.35f), R(0.2f, 0.35f), R(0.1f, 0.15f), R(0.1f, 0.14f), 0.85f);
    forest(R(0.75f, 0.95f), R(0.7f, 0.95f), R(0.12f, 0.2f), R(0.12f, 0.2f), 0.9f);
    ridge((const float[]) { bay + R(0.2f, 0.25f), R(0.12f, 0.2f), bay + R(0.3f, 0.4f), R(0.35f, 0.45f) },
        2, 3.0f, 6.0f);
    edge_groves(2, 0.05f, 0.6f);
    patches(0.5f, 0.65f, 0.4f, 0.3f, 0.3f, GEN_TILE_MEADOW);
}

static void coast_cape(void)
{
    float cape = R(0.35f, 0.65f);
    sea(R(0.28f, 0.34f), cape, -R(0.2f, 0.26f), R(0.12f, 0.16f));
    blob(cape + (chance(0.5f) ? 1 : -1) * R(0.22f, 0.3f), R(0.1f, 0.15f), R(0.04f, 0.07f), R(0.03f, 0.05f),
        0.5f, GEN_TILE_LAND, ON_ANY);
    forest(cape + R(-0.04f, 0.04f), R(0.15f, 0.22f), R(0.04f, 0.06f), R(0.04f, 0.06f), 0.7f);
    outcrop(R(0.05f, 0.2f), R(0.8f, 0.95f), R(0.04f, 0.06f));
    outcrop(R(0.45f, 0.6f), R(0.85f, 0.95f), R(0.03f, 0.04f));
    forest(R(0.7f, 0.95f), R(0.75f, 0.95f), R(0.14f, 0.2f), R(0.1f, 0.15f), 0.9f);
    edge_groves(2, 0.05f, 0.6f);
    patches(0.5f, 0.6f, 0.4f, 0.3f, 0.3f, GEN_TILE_MEADOW);
}

static void coast_estuary(void)
{
    sea(R(0.14f, 0.2f), R(0.3f, 0.7f), R(0.04f, 0.08f), 0.2f);
    float points[2 * MAX_CONTROL_POINTS];
    int n = meander(points, R(0.35f, 0.65f), 1.1f, R(0.35f, 0.65f), 0.1f, 4, 0.09f);
    river(points, n, 4.0f, 7.0f);
    blob(points[2 * (n - 1)], R(0.18f, 0.24f), R(0.08f, 0.1f), R(0.04f, 0.06f), 0.4f, GEN_TILE_WATER, ON_ANY);
    forest(R(0.0f, 0.15f), R(0.55f, 0.9f), R(0.12f, 0.18f), R(0.15f, 0.22f), 0.9f);
    forest(R(0.85f, 1.0f), R(0.45f, 0.8f), R(0.1f, 0.15f), R(0.15f, 0.2f), 0.9f);
    outcrop(R(0.75f, 0.9f), R(0.85f, 0.95f), R(0.03f, 0.05f));
    outcrop(R(0.1f, 0.25f), R(0.9f, 0.97f), R(0.03f, 0.04f));
    patches(0.5f, 0.45f, 0.4f, 0.2f, 0.4f, GEN_TILE_MEADOW);
}

// --- blueprints: island ---

/** Sandbars from the island to two opposite map edges, so that people can walk in and out. */
static void island_sandbars(float x, float y)
{
    float points[2 * MAX_CONTROL_POINTS];
    int n = meander(points, x, y, -0.1f, R(0.3f, 0.7f), 2, 0.06f);
    causeway(points, n, 4.0f);
    n = meander(points, x, y, 1.1f, R(0.3f, 0.7f), 2, 0.06f);
    causeway(points, n, 4.0f);
}

static void island_main_and_islets(void)
{
    fill(GEN_TILE_WATER);
    float cx = R(0.45f, 0.55f);
    float cy = R(0.45f, 0.55f);
    blob(cx, cy, R(0.32f, 0.38f), R(0.28f, 0.34f), 0.6f, GEN_TILE_LAND, ON_ANY);
    for (int k = 0; k < 3; k++) {
        float a = R(0.0f, 6.2832f);
        blob(0.5f + 0.42f * cosf(a), 0.5f + 0.42f * sinf(a), R(0.03f, 0.06f), R(0.03f, 0.05f), 0.5f,
            GEN_TILE_LAND, ON_ANY);
    }
    island_sandbars(cx, cy);
    forest(cx - R(0.12f, 0.2f), cy - R(0.05f, 0.15f), R(0.12f, 0.16f), R(0.1f, 0.13f), 0.9f);
    outcrop(cx + R(0.12f, 0.2f), cy + R(0.05f, 0.15f), R(0.045f, 0.06f));
    patches(cx, cy, 0.25f, 0.25f, 0.35f, GEN_TILE_MEADOW);
}

static void island_lagoon(void)
{
    fill(GEN_TILE_WATER);
    float cx = R(0.45f, 0.55f);
    float cy = R(0.45f, 0.55f);
    blob(cx, cy, R(0.36f, 0.4f), R(0.34f, 0.38f), 0.4f, GEN_TILE_LAND, ON_ANY);
    island_sandbars(cx, cy);
    float lx = cx + R(-0.05f, 0.05f);
    float ly = cy + R(0.0f, 0.06f);
    blob(lx, ly, R(0.12f, 0.15f), R(0.1f, 0.13f), 0.3f, GEN_TILE_WATER, ON_ANY);
    // the lagoon opens to the sea
    river((const float[]) { lx, ly, lx + R(-0.05f, 0.05f), 1.1f }, 2, 4.0f, 6.0f);
    forest(cx + R(0.15f, 0.25f), cy - R(0.15f, 0.25f), R(0.1f, 0.13f), R(0.08f, 0.11f), 0.9f);
    forest(cx - R(0.15f, 0.25f), cy + R(0.15f, 0.22f), R(0.06f, 0.08f), R(0.05f, 0.07f), 0.8f);
    outcrop(cx - R(0.2f, 0.26f), cy - R(0.1f, 0.18f), R(0.045f, 0.06f));
    patches(cx, cy, 0.35f, 0.35f, 0.35f, GEN_TILE_MEADOW);
}

static void island_twins(void)
{
    fill(GEN_TILE_WATER);
    float y1 = R(0.35f, 0.5f);
    float y2 = R(0.5f, 0.65f);
    blob(R(0.26f, 0.32f), y1, R(0.2f, 0.24f), R(0.24f, 0.3f), 0.5f, GEN_TILE_LAND, ON_ANY);
    blob(R(0.68f, 0.74f), y2, R(0.2f, 0.24f), R(0.24f, 0.3f), 0.5f, GEN_TILE_LAND, ON_ANY);
    // a ford between the two islands
    causeway((const float[]) { 0.3f, y1, 0.5f, (y1 + y2) * 0.5f + R(-0.05f, 0.05f), 0.7f, y2 }, 3, 6.0f);
    causeway((const float[]) { 0.25f, y1, -0.1f, y1 + R(-0.1f, 0.1f) }, 2, 4.0f);
    causeway((const float[]) { 0.75f, y2, 1.1f, y2 + R(-0.1f, 0.1f) }, 2, 4.0f);
    forest(R(0.2f, 0.3f), y1 - R(0.1f, 0.15f), R(0.08f, 0.12f), R(0.08f, 0.1f), 0.85f);
    outcrop(R(0.7f, 0.78f), y2 + R(0.1f, 0.15f), R(0.045f, 0.06f));
    patches(0.5f, 0.5f, 0.45f, 0.35f, 0.35f, GEN_TILE_MEADOW);
}

// --- blueprints: forest ---

static void forest_clearing(void)
{
    forest(0.5f, 0.5f, 0.85f, 0.85f, 1.0f);
    float cx = R(0.38f, 0.62f);
    float cy = R(0.38f, 0.62f);
    blob(cx, cy, R(0.34f, 0.4f), R(0.3f, 0.36f), 0.6f, GEN_TILE_LAND, ON_ANY);
    blob(cx + R(0.15f, 0.22f), cy - R(0.1f, 0.18f), R(0.05f, 0.07f), R(0.04f, 0.06f), 0.4f, GEN_TILE_WATER,
        ON_ANY);
    forest(cx - R(0.05f, 0.15f), cy + R(0.0f, 0.1f), R(0.04f, 0.06f), R(0.04f, 0.06f), 0.5f);
    outcrop(R(0.1f, 0.2f), R(0.1f, 0.2f), R(0.04f, 0.06f));
    outcrop(cx - R(0.2f, 0.25f), cy + R(0.15f, 0.2f), R(0.025f, 0.035f));
    patches(cx, cy, 0.25f, 0.22f, 0.35f, GEN_TILE_MEADOW);
}

static void forest_lake(void)
{
    forest(0.5f, 0.5f, 0.8f, 0.8f, 0.95f);
    float lx = R(0.25f, 0.35f);
    float ly = R(0.3f, 0.45f);
    blob(lx + 0.2f, ly + 0.17f, R(0.34f, 0.38f), R(0.3f, 0.36f), 0.6f, GEN_TILE_LAND, ON_ANY);
    blob(lx, ly, R(0.1f, 0.14f), R(0.08f, 0.12f), 0.5f, GEN_TILE_WATER, ON_ANY);
    outcrop(R(0.8f, 0.9f), R(0.8f, 0.9f), R(0.04f, 0.06f));
    outcrop(R(0.75f, 0.9f), R(0.1f, 0.25f), R(0.03f, 0.05f));
    forest(lx + R(0.25f, 0.35f), ly + R(0.2f, 0.3f), R(0.04f, 0.06f), R(0.04f, 0.06f), 0.5f);
    patches(lx + 0.18f, ly + 0.15f, 0.25f, 0.25f, 0.35f, GEN_TILE_MEADOW);
}

static void forest_brook(void)
{
    forest(0.5f, 0.5f, 0.8f, 0.8f, 0.95f);
    float points[2 * MAX_CONTROL_POINTS];
    int n = meander(points, -0.1f, R(0.25f, 0.4f), 1.1f, R(0.25f, 0.4f), 4, 0.08f);
    path p;
    path_build(&p, points, n);
    // a large clearing on one bank and smaller ones along the brook
    int middle = (int) (R(0.4f, 0.6f) * (p.n - 1));
    float side = 1.0f; // towards the larger part of the map
    blob(p.x[middle], p.y[middle] + side * R(0.26f, 0.3f), R(0.4f, 0.46f), R(0.27f, 0.31f), 0.6f, GEN_TILE_LAND,
        ON_ANY);
    for (int k = 0; k < 2; k++) {
        int s = (int) ((0.12f + 0.76f * k + R(-0.04f, 0.04f)) * (p.n - 1));
        blob(p.x[s], p.y[s], R(0.15f, 0.19f), R(0.15f, 0.19f), 0.6f, GEN_TILE_LAND, ON_ANY);
    }
    river(points, n, 3.0f, 5.0f);
    outcrop(R(0.1f, 0.25f), R(0.05f, 0.15f), R(0.04f, 0.06f));
    outcrop(R(0.75f, 0.9f), R(0.85f, 0.95f), R(0.03f, 0.05f));
    patches(0.5f, 0.5f, 0.5f, 0.4f, 0.4f, GEN_TILE_MEADOW);
}

// --- blueprints: mountain ---

static void mountain_pass(void)
{
    float points[2 * MAX_CONTROL_POINTS];
    int n = meander(points, -0.1f, R(0.08f, 0.16f), 1.1f, R(0.08f, 0.16f), 3, 0.05f);
    ridge(points, n, 6.0f, 22.0f);
    n = meander(points, -0.1f, R(0.84f, 0.92f), 1.1f, R(0.84f, 0.92f), 3, 0.05f);
    ridge(points, n, 6.0f, 22.0f);
    forest(R(0.1f, 0.3f), R(0.25f, 0.32f), R(0.12f, 0.18f), R(0.05f, 0.08f), 0.85f);
    forest(R(0.7f, 0.9f), R(0.68f, 0.75f), R(0.12f, 0.18f), R(0.05f, 0.08f), 0.85f);
    outcrop(R(0.4f, 0.6f), R(0.25f, 0.35f), R(0.03f, 0.04f));
    blob(R(0.6f, 0.8f), R(0.4f, 0.55f), R(0.045f, 0.06f), R(0.035f, 0.05f), 0.4f, GEN_TILE_WATER, ON_ANY);
    patches(0.5f, 0.5f, 0.45f, 0.25f, 0.35f, GEN_TILE_MEADOW);
}

static void mountain_plateau(void)
{
    float gap = R(0.4f, 0.6f);
    ridge((const float[]) { gap - 0.12f, -0.1f, R(0.1f, 0.18f), R(0.12f, 0.2f), R(0.08f, 0.14f), 0.5f,
        R(0.1f, 0.18f), R(0.8f, 0.88f), gap - 0.1f, 1.1f }, 5, 6.0f, 18.0f);
    ridge((const float[]) { gap + 0.12f, -0.1f, R(0.82f, 0.9f), R(0.15f, 0.25f), R(0.86f, 0.92f), 0.6f },
        3, 6.0f, 18.0f);
    outcrop(R(0.8f, 0.92f), R(0.82f, 0.94f), R(0.05f, 0.07f));
    forest(R(0.0f, 0.06f), R(0.3f, 0.7f), R(0.06f, 0.1f), R(0.2f, 0.3f), 0.9f);
    forest(R(0.94f, 1.0f), R(0.65f, 0.85f), R(0.06f, 0.08f), R(0.1f, 0.15f), 0.85f);
    forest(R(0.4f, 0.6f), R(0.75f, 0.85f), R(0.06f, 0.09f), R(0.04f, 0.06f), 0.7f);
    blob(R(0.55f, 0.7f), R(0.3f, 0.4f), R(0.045f, 0.055f), R(0.035f, 0.045f), 0.3f, GEN_TILE_WATER, ON_ANY);
    patches(0.5f, 0.5f, 0.3f, 0.35f, 0.35f, GEN_TILE_MEADOW);
}

static void mountain_tarn(void)
{
    ridge((const float[]) { -0.1f, R(0.2f, 0.3f), R(0.15f, 0.25f), R(0.08f, 0.15f), R(0.3f, 0.4f), -0.1f },
        3, 8.0f, 24.0f);
    ridge((const float[]) { 1.1f, R(0.55f, 0.7f), R(0.8f, 0.88f), R(0.75f, 0.85f), R(0.65f, 0.75f), 1.1f },
        3, 8.0f, 24.0f);
    outcrop(R(0.82f, 0.92f), R(0.08f, 0.18f), R(0.05f, 0.07f));
    float lx = R(0.4f, 0.5f);
    float ly = R(0.25f, 0.35f);
    blob(lx, ly, R(0.08f, 0.11f), R(0.06f, 0.08f), 0.5f, GEN_TILE_WATER, ON_ANY);
    forest(lx + R(0.12f, 0.18f), ly - R(0.05f, 0.1f), R(0.08f, 0.12f), R(0.06f, 0.09f), 0.85f);
    forest(R(0.1f, 0.25f), R(0.75f, 0.9f), R(0.1f, 0.14f), R(0.08f, 0.12f), 0.85f);
    patches(0.5f, 0.55f, 0.35f, 0.3f, 0.35f, GEN_TILE_MEADOW);
}

// --- blueprints: desert ---

static void desert_oasis(void)
{
    float ox = R(0.4f, 0.6f);
    float oy = R(0.35f, 0.5f);
    blob(ox, oy, R(0.2f, 0.24f), R(0.16f, 0.2f), 0.6f, GEN_TILE_MEADOW, ON_LAND);
    forest(ox, oy, R(0.11f, 0.13f), R(0.09f, 0.11f), 0.75f);
    blob(ox, oy, R(0.06f, 0.08f), R(0.05f, 0.07f), 0.4f, GEN_TILE_WATER, ON_ANY);
    ridge((const float[]) { -0.1f, R(0.75f, 0.9f), R(0.25f, 0.35f), R(0.8f, 0.92f), R(0.45f, 0.55f), 1.1f },
        3, 5.0f, 11.0f);
    for (int k = 0; k < 4; k++) {
        float a = k * 1.571f + R(-0.4f, 0.4f);
        outcrop(0.5f + R(0.3f, 0.42f) * cosf(a), 0.5f + R(0.3f, 0.42f) * sinf(a), R(0.025f, 0.05f));
    }
    patches(0.5f, 0.6f, 0.45f, 0.4f, 0.25f, GEN_TILE_SHRUB);
}

static void desert_wadi(void)
{
    float points[2 * MAX_CONTROL_POINTS];
    int n = meander(points, -0.1f, R(0.3f, 0.7f), 1.1f, R(0.3f, 0.7f), 4, 0.1f);
    path p;
    path_build(&p, points, n);
    // the dry riverbed: fertile ground with shrubs and a few pools
    uint32_t salt = next_salt();
    for (int i = 0; i < c.w * c.h; i++) {
        float d = path_distance(&p, i, 0) + 3.0f * noise_at(i, salt, 6.0f);
        if (d < 6.0f) {
            put(i, GEN_TILE_MEADOW, ON_LAND);
        } else if (d < 9.0f && noise_at(i, salt + 1u, 3.0f) > 0.0f) {
            put(i, GEN_TILE_SHRUB, ON_LAND);
        }
    }
    for (int k = 0; k < 3; k++) {
        int s = (int) ((0.2f + 0.3f * k + R(-0.05f, 0.05f)) * (p.n - 1));
        blob(p.x[s], p.y[s], R(0.035f, 0.05f), R(0.03f, 0.04f), 0.3f, GEN_TILE_WATER, ON_ANY);
        forest(p.x[s], p.y[s], 0.06f, 0.05f, 0.5f);
    }
    ridge((const float[]) { R(0.1f, 0.3f), -0.1f, R(0.2f, 0.4f), R(0.12f, 0.2f) }, 2, 6.0f, 10.0f);
    outcrop(R(0.7f, 0.9f), R(0.8f, 0.92f), R(0.04f, 0.06f));
}

static void desert_mesas(void)
{
    for (int k = 0; k < 5; k++) {
        float a = k * 1.257f + R(-0.3f, 0.3f);
        float r = R(0.22f, 0.4f);
        float size = R(0.04f, 0.08f);
        blob(0.5f + r * cosf(a), 0.5f + r * sinf(a), size * 1.3f, size, 0.3f, GEN_TILE_ROCK, ON_LAND);
    }
    float px = R(0.4f, 0.6f);
    float py = R(0.4f, 0.6f);
    blob(px, py, R(0.14f, 0.18f), R(0.12f, 0.15f), 0.6f, GEN_TILE_MEADOW, ON_LAND);
    forest(px, py, 0.08f, 0.07f, 0.6f);
    blob(px, py, R(0.045f, 0.06f), R(0.035f, 0.05f), 0.3f, GEN_TILE_WATER, ON_ANY);
    patches(0.5f, 0.5f, 0.45f, 0.45f, 0.22f, GEN_TILE_SHRUB);
}

// --- blueprints: steppe ---

static void steppe_grassland(void)
{
    float points[2 * MAX_CONTROL_POINTS];
    int n = meander(points, R(0.2f, 0.8f), -0.1f, R(0.2f, 0.8f), 1.1f, 5, 0.12f);
    river(points, n, 2.0f, 4.0f);
    patches(0.5f, 0.5f, 0.55f, 0.55f, 0.55f, GEN_TILE_MEADOW);
    forest(R(0.05f, 0.2f), R(0.05f, 0.2f), R(0.05f, 0.07f), R(0.05f, 0.07f), 0.7f);
    forest(R(0.8f, 0.95f), R(0.8f, 0.95f), R(0.04f, 0.06f), R(0.04f, 0.06f), 0.7f);
    outcrop(R(0.75f, 0.9f), R(0.1f, 0.25f), R(0.03f, 0.05f));
    outcrop(R(0.4f, 0.6f), R(0.85f, 0.95f), R(0.03f, 0.05f));
    patches(R(0.1f, 0.3f), R(0.6f, 0.9f), 0.15f, 0.15f, 0.35f, GEN_TILE_SHRUB);
    edge_groves(2, 0.05f, 0.75f);
}

static void steppe_lakes(void)
{
    for (int k = 0; k < 5; k++) {
        float a = k * 1.257f + R(-0.4f, 0.4f);
        float r = R(0.18f, 0.38f);
        blob(0.5f + r * cosf(a), 0.5f + r * sinf(a), R(0.03f, 0.06f), R(0.025f, 0.05f), 0.5f, GEN_TILE_WATER,
            ON_ANY);
    }
    patches(0.5f, 0.5f, 0.55f, 0.55f, 0.5f, GEN_TILE_MEADOW);
    forest(R(0.05f, 0.2f), R(0.4f, 0.6f), R(0.04f, 0.06f), R(0.05f, 0.08f), 0.7f);
    outcrop(R(0.4f, 0.6f), R(0.05f, 0.15f), R(0.03f, 0.05f));
    outcrop(R(0.85f, 0.95f), R(0.85f, 0.95f), R(0.03f, 0.05f));
    patches(R(0.6f, 0.9f), R(0.6f, 0.9f), 0.15f, 0.15f, 0.35f, GEN_TILE_SHRUB);
    edge_groves(3, 0.05f, 0.75f);
    outcrop(R(0.85f, 0.95f), R(0.4f, 0.6f), R(0.03f, 0.05f));
}

static void steppe_hills(void)
{
    for (int k = 0; k < 5; k++) {
        float a = k * 1.257f + R(-0.3f, 0.3f);
        float r = R(0.28f, 0.42f);
        outcrop(0.5f + r * cosf(a), 0.5f + r * sinf(a), R(0.025f, 0.05f));
    }
    patches(0.5f, 0.5f, 0.5f, 0.5f, 0.45f, GEN_TILE_MEADOW);
    patches(0.5f, 0.5f, 0.5f, 0.5f, 0.15f, GEN_TILE_SHRUB);
    blob(R(0.35f, 0.65f), R(0.35f, 0.65f), R(0.04f, 0.06f), R(0.03f, 0.05f), 0.4f, GEN_TILE_WATER, ON_ANY);
    forest(R(0.1f, 0.9f), R(0.85f, 0.95f), R(0.06f, 0.08f), R(0.04f, 0.05f), 0.7f);
    edge_groves(3, 0.06f, 0.8f);
}

// --- table ---

typedef void (*blueprint_function)(void);

static const blueprint_function BLUEPRINTS[IMPERIUM_TERRAIN_MAX][BLUEPRINTS_PER_TERRAIN] = {
    [IMPERIUM_TERRAIN_PLAIN] = { plain_hills_and_lake, plain_brook_meadows, plain_open_with_groves },
    [IMPERIUM_TERRAIN_RIVER] = { river_valley, river_fork, river_bend },
    [IMPERIUM_TERRAIN_COAST] = { coast_bay, coast_cape, coast_estuary },
    [IMPERIUM_TERRAIN_ISLAND] = { island_main_and_islets, island_lagoon, island_twins },
    [IMPERIUM_TERRAIN_FOREST] = { forest_clearing, forest_lake, forest_brook },
    [IMPERIUM_TERRAIN_MOUNTAIN] = { mountain_pass, mountain_plateau, mountain_tarn },
    [IMPERIUM_TERRAIN_DESERT] = { desert_oasis, desert_wadi, desert_mesas },
    [IMPERIUM_TERRAIN_STEPPE] = { steppe_grassland, steppe_lakes, steppe_hills }
};

int map_blueprints_count(imperium_terrain_type type)
{
    return type >= 0 && type < IMPERIUM_TERRAIN_MAX ? BLUEPRINTS_PER_TERRAIN : 0;
}

void map_blueprints_paint(imperium_terrain_type type, int blueprint, int orientation, uint32_t seed,
    int width, int height, uint8_t *tiles)
{
    if (type < 0 || type >= IMPERIUM_TERRAIN_MAX || width * height > MAX_TILES) {
        return;
    }
    c.w = width;
    c.h = height;
    c.tiles = tiles;
    c.seed = seed;
    c.salt = 0;
    mapgen_random_init(&c.rnd, seed);
    setup(orientation & (MAP_BLUEPRINT_ORIENTATIONS - 1));
    BLUEPRINTS[type][blueprint % BLUEPRINTS_PER_TERRAIN]();
}
