# Imperium: market supplies houses by algorithm

Approved by the user ("Ja, A"), 2026-12-30.

## Intent
Supplying houses with food and goods should be fair and predictable. Today a roaming market trader hands out
goods to whoever lies on her random route, first come first served. Instead the market distributes its stock
to every house in its area, evenly or by priority.

## Design
- Every house has a need per good. Same numbers as before: food 4 × highest population per food type,
  pottery/furniture/oil/wine 8 × model amount (12 with Venus grand temple), using the next house level's model
  so houses can evolve.
- The market lady (market supplier) still fetches goods from granaries and warehouses into the market. She no
  longer hands out goods on her way (only for markets; mess hall and others unchanged).
- The roaming market trader is gone. Markets no longer spawn her, old ones in saves vanish.
- Once per day each staffed market supplies all inhabited houses on the same road network within
  40 tiles (`MARKET_MAX_DISTANCE`, the market lady's fetch range).
- Per good: each house's shortfall = need − stock. If the market has enough, everyone is filled up.
- Mode **even**: if the stock is short, every house gets the same share of its shortfall.
- Mode **priority** (by house level): highest level filled first, the rest goes evenly to the next level, etc.
- Houses in range of two markets: each market only covers what is still missing, nothing is delivered twice.
- Fewer workers → less often: 100 % every day, ≥75 % every 2 days, ≥50 % every 3, ≥25 % every 5, else every 8.
- Goods only flow for goods the market accepts (special orders). Demand signalling (`accepted_goods = 11`)
  stays, so the market lady keeps fetching goods houses want.
- The market counts the houses in range as covered for labor allocation (`houses_covered`).
- Market window: a button switches "Verteilung: Gleichmässig / Nach Hausstufe", and a line shows
  "Versorgt N Häuser, Bedarf zu X % gedeckt".
- Mode saved with the building (1 byte at the end of the building state). Older saves load as "even".
- Ceres/Venus temple priests keep distributing as before. Taverns are unaffected (they fetch their own wine).

## Approaches
- **A (chosen): priority per house level, set per market in the market window.** One switch per market.
- B: priority per house in the house window. Finer, but tedious with hundreds of houses. Rejected by the user.

## Builder's calls
- Range fixed at 40 tiles even if the "market range" gameplay option is off.
- Markets are processed in building order; the first market in an overlap fills first.
- Remainders of the even split go one unit at a time to the houses with the largest shortfall.

## Execution plan
1. `src/building/market_share.c/.h`: pure `building_market_share(int stock, const int *shortfall, int *given, int count)`
   (proportional split, remainders to largest shortfall). Checked by a throwaway harness compiled with zig.
2. `src/building/market.c`: `building_market_distribute_to_houses()` (daily, game tick 10),
   `building_market_get_supply_info(building*, int *houses, int *percent)`, mode getter/toggle.
   Building field `market_distribution_mode` saved at the end of the building state.
3. Remove trader spawn (`building/figure.c`), kill existing traders (`figuretype/service.c`), stop market
   suppliers from distributing (`figure/service.c`).
4. Market window: mode button + supply line, EN/DE texts. Add new .c to CMakeLists.txt.
5. PR against the fork, merge after both CI builds are green.
