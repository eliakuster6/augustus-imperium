#include "map_noise.h"

#include <math.h>

uint32_t map_noise_hash(uint32_t seed, int x, int y)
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
    return (map_noise_hash(seed, x, y) & 0xffffff) / (float) 0x1000000;
}

static float smoothstep(float t)
{
    return t * t * (3.0f - 2.0f * t);
}

float map_noise_value(uint32_t seed, float x, float y)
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

float map_noise_fractal(uint32_t seed, float x, float y, float scale)
{
    float sum = 0.0f;
    float total = 0.0f;
    float amplitude = 1.0f;
    float frequency = 1.0f / scale;
    for (int octave = 0; octave < 4; octave++) {
        sum += amplitude * map_noise_value(seed + octave * 1013u, x * frequency, y * frequency);
        total += amplitude;
        amplitude *= 0.5f;
        frequency *= 2.0f;
    }
    return sum / total;
}

void map_random_init(map_random *r, uint32_t seed)
{
    r->state = map_noise_hash(seed, 17, 29) | 1u;
}

uint32_t map_random_next(map_random *r)
{
    uint32_t x = r->state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    r->state = x;
    return x;
}

int map_random_below(map_random *r, int max)
{
    return max > 0 ? (int) (map_random_next(r) % (uint32_t) max) : 0;
}

float map_random_unit(map_random *r)
{
    return (map_random_next(r) & 0xffffff) / (float) 0x1000000;
}

float map_random_range(map_random *r, float low, float high)
{
    return low + (high - low) * map_random_unit(r);
}
