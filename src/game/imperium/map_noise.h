#ifndef GAME_IMPERIUM_MAP_NOISE_H
#define GAME_IMPERIUM_MAP_NOISE_H

/**
 * Imperium: deterministic random numbers and noise for the map generator.
 * Only own code, so the same seed gives the same map on every platform.
 */

#include <stdint.h>

typedef struct {
    uint32_t state;
} map_random;

uint32_t map_noise_hash(uint32_t seed, int x, int y);

/** Smooth noise between 0 and 1 with features of about one unit. */
float map_noise_value(uint32_t seed, float x, float y);

/** Noise between 0 and 1 of four octaves, with the largest features about `scale` units wide. */
float map_noise_fractal(uint32_t seed, float x, float y, float scale);

void map_random_init(map_random *r, uint32_t seed);
uint32_t map_random_next(map_random *r);

/** 0 to max - 1, or 0 when max <= 0 */
int map_random_below(map_random *r, int max);

/** 0 (included) to 1 (excluded) */
float map_random_unit(map_random *r);

float map_random_range(map_random *r, float low, float high);

#endif // GAME_IMPERIUM_MAP_NOISE_H
