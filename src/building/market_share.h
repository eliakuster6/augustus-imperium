#ifndef BUILDING_MARKET_SHARE_H
#define BUILDING_MARKET_SHARE_H

/**
 * Imperium: splits a market stock over houses that are short of a good.
 * If the stock covers every shortfall, everyone gets their shortfall. Otherwise everyone gets the same share
 * of their shortfall, and the units left over by rounding go one at a time to the largest shortfalls.
 * @param stock units the market can hand out
 * @param shortfall units each house is missing (values <= 0 get nothing)
 * @param given output: units handed to each house
 * @param count number of houses
 * @return units handed out in total
 */
int building_market_share(int stock, const int *shortfall, int *given, int count);

#endif // BUILDING_MARKET_SHARE_H
