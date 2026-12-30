#include "map_noise.h"

#include <math.h>

uint32_t mapgen_noise_hash(uint32_t seed, int x, int y)
{
    uint32_t h = seed * 0x9E3779B1u ^ (uint32_t) x * 0x85EBCA77u ^ (uint32_t) y * 0xC2B2AE3Du;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return h;
}

static float lattice(uint32_t seed, int x, int y)
{
    return (mapgen_noise_hash(seed, x, y) & 0xffffff) / (float) 0x1000000;
}

static float smoothstep(float t)
{
    return t * t * (3.0f - 2.0f * t);
}

float mapgen_noise_value(uint32_t seed, float x, float y)
{
    float fx0 = floorf(x);
    float fy0 = floorf(y);
    int x0 = (int) fx0;
    int y0 = (int) fy0;
    float fx = smoothstep(x - fx0);
    float fy = smoothstep(y - fy0);
    float a = lattice(seed, x0, y0);
    float b = lattice(seed, x0 + 1, y0);
    float c = lattice(seed, x0, y0 + 1);
    float d = lattice(seed, x0 + 1, y0 + 1);
    float top = a + (b - a) * fx;
    float bottom = c + (d - c) * fx;
    return top + (bottom - top) * fy;
}

float mapgen_noise_fractal(uint32_t seed, float x, float y, float scale)
{
    float sum = 0.0f;
    float total = 0.0f;
    float amplitude = 1.0f;
    float frequency = 1.0f / scale;
    for (int octave = 0; octave < 4; octave++) {
        sum += amplitude * mapgen_noise_value(seed + octave * 1013u, x * frequency, y * frequency);
        total += amplitude;
        amplitude *= 0.5f;
        frequency *= 2.0f;
    }
    return sum / total;
}

void mapgen_random_init(mapgen_random *r, uint32_t seed)
{
    r->state = mapgen_noise_hash(seed, 17, 29) | 1u;
}

uint32_t mapgen_random_next(mapgen_random *r)
{
    uint32_t x = r->state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    r->state = x;
    return x;
}

int mapgen_random_below(mapgen_random *r, int max)
{
    return max > 0 ? (int) (mapgen_random_next(r) % (uint32_t) max) : 0;
}

float mapgen_random_unit(mapgen_random *r)
{
    return (mapgen_random_next(r) & 0xffffff) / (float) 0x1000000;
}

float mapgen_random_range(mapgen_random *r, float low, float high)
{
    return low + (high - low) * mapgen_random_unit(r);
}
