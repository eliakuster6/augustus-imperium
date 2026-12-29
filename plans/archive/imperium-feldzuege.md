# Imperium: campaigns against the great empires

Approved by the user ("alles ja"), 2026-12-29.

## Design
- Four great empires with three provinces each, conquered in order:
  - Persian Empire (Seleucid army): Armenia (mountain), Mesopotamia (river), Persis (desert)
  - Egypt: Cyrene (coast), Lower Egypt (river), Upper Egypt (desert)
  - Carthage: Sardinia (island), Numidia (steppe), Carthage (coast)
  - Germanic League (Goths): Rhenus (forest), Albis (plain), Scandia (coast)
- A campaign costs 5000 Dn and 200 settlers, needs at least one pacified city in the realm and no other
  running campaign. It founds a war camp (random 100×100 map in the province's terrain, the empire as enemy).
- The empire attacks the camp in 3 waves: the first after 12 months, then 8 months after a wave is repelled.
  Sizes are 16, 28 and 48 soldiers, +25 % per province stage, scaled by the terrain's attack bonus.
- All 3 waves repelled: the province is conquered, the camp becomes a pacified city and you get +3000 Dn loot.
  After the 3rd province the empire is defeated: favor +20 and a big message.
- Enemies in the camp for more than 6 months in a row: the campaign is lost. The camp stays as an
  unpacified outpost and a new campaign into the province is possible. Empire provinces never pacify normally.
- While at war, raids on the other realm cities are twice as likely, and their question names the empire.
- Max cities 13 → 25, and the realm window has pages of 13 cities.
- Out of scope: sieges, naval battles, diplomacy.

## Execution
- F1 (one PR): regions, `game/imperium/war.c`, realm start/retry, messages 177–179, war window, realm
  window paging, counterattacks, EN/DE texts.
- State lives in hidden scenario variables (`imperium_war*`), so the save format is unchanged.
- A campaign only advances while its camp is played. Inactive cities run abstractly, as before.

## Execution record
- PR #15 (hotfix): `outpost.c` was missing from `CMakeLists.txt` since PR #13. Windows had been failing at link time.
- PR #16: campaigns implemented as designed, merged 2026-12-29 with Windows green. The user agreed to merge
  without macOS because the macOS job kept getting cancelled without ever getting a runner.
- Follow-up: saved games are aligned with the realm file on load (`imperium_war_sync_with_realm`), so loading
  an older save of a camp cannot restart a lost or won campaign next to another one.

## Playtest checklist
1. Without a pacified city, "Feldzüge" refuses with a clear message.
2. Start Armenien from Rome: 5000 Dn and 200 settlers are taken, the camp has a mountain map with Seleucid enemies.
3. The realm window shows "Feldzug: Welle 1 von 3 kommt in N Monaten".
4. The waves come after 12 months, then 8 months after each repelled wave, and grow stronger.
5. After the 3rd wave: "Provinz erobert", +3000 Dn, the camp is pacified, Mesopotamien is open.
6. Leave enemies in the camp for 7 months: "Feldzug verloren", the province shows "Gescheitert, erneut".
7. While a campaign runs, raids on other cities name the empire.
8. With more than 13 cities, the realm window pages with < and >.
