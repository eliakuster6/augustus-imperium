#include "market_share.h"

int building_market_share(int stock, const int *shortfall, int *given, int count)
{
    long long total_shortfall = 0;
    for (int i = 0; i < count; i++) {
        given[i] = 0;
        if (shortfall[i] > 0) {
            total_shortfall += shortfall[i];
        }
    }
    if (stock <= 0 || total_shortfall <= 0) {
        return 0;
    }
    if (stock >= total_shortfall) {
        for (int i = 0; i < count; i++) {
            given[i] = shortfall[i] > 0 ? shortfall[i] : 0;
        }
        return (int) total_shortfall;
    }
    int handed_out = 0;
    for (int i = 0; i < count; i++) {
        if (shortfall[i] > 0) {
            given[i] = (int) ((long long) shortfall[i] * stock / total_shortfall);
            handed_out += given[i];
        }
    }
    // Rounding leaves fewer units than houses: hand them to the largest remaining shortfalls
    while (handed_out < stock) {
        int best = -1;
        int best_missing = 0;
        for (int i = 0; i < count; i++) {
            int missing = shortfall[i] - given[i];
            if (missing > best_missing) {
                best = i;
                best_missing = missing;
            }
        }
        if (best < 0) {
            break;
        }
        given[best]++;
        handed_out++;
    }
    return handed_out;
}
