#ifndef GAME_IMPERIUM_MAP_NOISE_H
#define GAME_IMPERIUM_MAP_NOISE_H

/**
 * Imperium: deterministic random numbers and noise for the map generator.
 * Only own code, so the same seed gives the same map on every platform.
 */

#include <stdint.h>

typedef struct {
    uint32_t state;
} mapgen_random;

uint32_t mapgen_noise_hash(uint32_t seed, int x, int y);

/** Smooth noise between 0 and 1 with features of about one unit. */
float mapgen_noise_value(uint32_t seed, float x, float y);

/** Noise between 0 and 1 of four octaves, with the largest features about `scale` units wide. */
float mapgen_noise_fractal(uint32_t seed, float x, float y, float scale);

void mapgen_random_init(mapgen_random *r, uint32_t seed);
uint32_t mapgen_random_next(mapgen_random *r);

/** 0 to max - 1, or 0 when max <= 0 */
int mapgen_random_below(mapgen_random *r, int max);

/** 0 (included) to 1 (excluded) */
float mapgen_random_unit(mapgen_random *r);

float mapgen_random_range(mapgen_random *r, float low, float high);

#endif // GAME_IMPERIUM_MAP_NOISE_H
