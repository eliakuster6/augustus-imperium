# Imperium: raiders and mutinous praetorians in finished cities

Approved by the user ("passt so, leg los"), 2026-12-30.

## Intent
Rome and pacified cities never see an enemy while they are played. They should stay slightly threatened so the
army keeps a job there, on a much smaller scale than outposts and campaigns.

## Design
- **Raiders**: random, every 24–36 months. 4 + 1 per 1000 inhabitants, at most 10, scaled by the terrain's attack
  size and interval bonus and by the difficulty (as outpost attacks). They are the people whose sprites the map has
  loaded (the scenario's enemy: barbarians in Rome, the region's people in a pacified outpost). The usual
  barbarian/enemy attack message announces them.
- **Mutinous praetorians**: when favor < 30 or city sentiment < 30, at most once every 12 months, 1 in 3 chance per
  month while the condition holds. 6 + 1 per 2000 inhabitants, at most 12, Caesar's soldiers, from the map entry.
  Own message. They do not count as Caesar's punitive army: no retreat or pause by favor, no "Caesar respects you"
  bonus, and no mutiny while Caesar's army is coming or in the city.
- **No penalty beyond the damage**: pacification stays. Driving them off rewards: raiders 50 Dn per raider as loot,
  praetorians +2 favor. Own messages for both.
- **Where**: Imperium games only, in Rome and pacified cities while they are played. Unpacified outposts and war
  camps keep their own attacks.
- State in hidden scenario variables (`imperium_raid_*`), so the save format stays unchanged.
- Windows and macOS (CLAUDE.md).

## Approaches
1. **New module `game/imperium/raid.c`, monthly tick next to the outpost update (chosen).** Pure size/condition
   functions tested by a harness; invasion start through `scenario_invasion_start_from_action` (raiders) and a new
   `scenario_invasion_start_praetorians` (Caesar's soldiers without the emperor's bookkeeping).
2. Reuse Caesar's punitive army with a small size. Rejected: it brings favor retreats, a year's warning and the
   +10 favor respect bonus.
3. Scenario events in each generated map. Rejected: maps are generated, events are per scenario and not saved
   per realm city.

## Execution plan (one PR)
1. `src/game/imperium/raid.c/.h`: pure `imperium_raid_raider_size(population, terrain_size_bonus)`,
   `imperium_raid_praetorian_size(population)`, `imperium_raid_mutiny_wanted(favor, sentiment)`,
   `imperium_raid_interval(random_months, terrain_interval_bonus)`; harness first (zig).
2. `imperium_raid_update_monthly()` (tick.c after `imperium_outpost_update_monthly`), `imperium_raid_mutiny_active()`.
3. `scenario_invasion_start_praetorians(size)` in `scenario/invasion.c`; `city/emperor.c` skips its Caesar logic and
   kill counting while a mutiny is active.
4. Messages 180 (mutiny), 181 (raiders driven off), 182 (mutiny crushed): `city/message.h/.c`, `core/lang.c`, EN/DE.
5. `raid.c` in `CMakeLists.txt`; zig check on all touched files; PR, merge after both CI builds are green.

## Execution record
- PR #30, merged as 89cef23. Pure rules in `raid_rules.c` (harness, 17 asserts), monthly logic in `raid.c`, state in
  hidden custom variables (`imperium_raid_*`, `imperium_mutiny_*`).
- Review fix: an attack is only recorded once its army is on the map (`scenario_invasion_start_raid` /
  `_praetorians` return success). Before that, an army beaten within its first month paid no reward, and a failed raid
  could take credit for other attackers.
- Deferred: loot uses the size before the difficulty adjustment; while praetorians are in the city the debt penalties
  pause and the advisors call them "Caesar's army"; the raid counts all enemies in the city, not only its own army.

## Playtest list (open)
1. A pacified city runs 2–3 years: raid message, raiders arrive, "raiders driven off" and loot after the last one.
2. Raiders killed within days at the entry still pay loot.
3. Sentiment or favor below 30: mutiny message, praetorians from the map entry, +2 favor and message when crushed,
   no Caesar retreat or respect messages.
4. No raids or mutiny in outposts still being conquered, nor outside Imperium games.
5. An old save loads; the first raid comes a full interval later.
