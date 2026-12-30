# Imperium Battle Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Combat classes with strengths/weaknesses, formations with real effect, two own unit specializations and three new enemy types, all with existing sprites.

**Architecture:** A pure module `src/figure/combat_class.c` holds the class mapping, the class matrix and the formation modifiers; `combat.c` and `missile.c` add its results next to the existing equipment/general modifiers. New enemy figure types (100–102) borrow the action/image code of an existing type of their nation. Legion specialization lives in the formation's reserved save byte.

**Tech Stack:** C99, SDL2, CMake. No local full build: local check is `python-zig cc`, CI builds Windows MinGW x64 + macOS.

**Spec:** `plans/archive/imperium-schlacht.md`

## Global Constraints
- Windows **and** macOS: CI `.github/workflows/main.yml` must be green on both before each merge (`gh pr checks <n> -R eliakuster6/augustus-imperium`).
- All PRs/runs against `-R eliakuster6/augustus-imperium`, created with `gh pr create --head <branch>`.
- Work only in the worktree `/home/coder/projects/augustus-schlacht`; check `git branch --show-current` before each commit.
- Every new `.c` file is listed in `CMakeLists.txt` (zig only compiles, never links).
- Save format: no new bytes; old saves load with specialization 0 (none).
- No new graphics, sounds or buildings. Texts EN + DE (`src/translation/english.c`, `german.c`, keys in `translation.h`).
- Every touched file compiles warning-free:
  `S=<scratchpad>; python-zig cc -c -Wall -Wextra -Isrc -Iext -Iext/SDL2 <file> -o $S/x.o` (no output = pass).
- Comments on Imperium changes start with `// Imperium:`.

## Review Focus
1. Enemy figures of new types on every nation must have a valid sprite (never image 0 / invisible) — checked per nation in Task 2 via the table test.
2. Old save games: legions load with specialization 0 and new enemy types never appear in old saves' invasion tables mid-invasion — Task 3 reads the reserved byte as 0 → none.
3. Net damage never goes below 0 and tortoise missile damage stays 1 after all modifiers — Task 1 harness asserts it.
4. Everything that treats enemies by type range (`figure_is_enemy`, figure info window `FIGURE_NEW_TYPES` range, names, sounds, targeting) accepts 100–102 — Task 2 grep step.
5. Caesar's legions (enemy legionaries using `FORMATION_*` layouts) do not accidentally get own-legion formation bonuses — Task 1 harness: modifiers only when `is_legion`.

---

### Task 1: Combat classes, matrix and formation modifiers (PR 1)

**Files:**
- Create: `src/figure/combat_class.c`, `src/figure/combat_class.h`
- Modify: `src/figure/combat.c` (`hit_opponent`), `src/figuretype/missile.c` (`missile_hit_target`), `CMakeLists.txt`
- Test: throwaway harness `<scratchpad>/combat_class_test.c` (not committed)

**Interfaces (Produces):**
```c
typedef enum {
    COMBAT_CLASS_NONE = 0, COMBAT_CLASS_FOOT, COMBAT_CLASS_SPEAR,
    COMBAT_CLASS_CAVALRY, COMBAT_CLASS_RANGED, COMBAT_CLASS_LARGE
} combat_class;
// specialization: legion_specialization from Task 3 (0 = none); pass 0 for enemies
combat_class combat_class_for(figure_type type, int specialization);
int combat_class_melee_modifier(combat_class attacker, combat_class defender);
// own legions only: is_legion = formation->is_legion
int combat_class_formation_attack_modifier(int is_legion, int layout, int is_halted,
                                          combat_class defender, int defender_low_morale);
int combat_class_formation_defense_modifier(int is_legion, int layout, int is_halted,
                                           combat_class attacker, int from_flank);
int combat_class_missile_modifier(combat_class target, int target_is_legion, int target_layout, int target_halted);
```
Mapping: FOOT = legionary, auxiliary infantry, enemy 44/45/49/50/53/54, Caesar legionary; SPEAR = enemy 43/51; CAVALRY = mounted, Caesar mounted, enemy 52; RANGED = javelin, archer, tower sentry, Caesar javelin; LARGE = enemy 46/47/48. Others NONE (all modifiers 0). New types and specializations are added in Tasks 2/3.

Values (spec): melee spear→cavalry/large +5, cavalry→ranged +5, foot→spear +3, large→foot +4, cavalry→spear −4.
Formation attack: single/double line vs foot +2; tortoise −3 (all); mop up vs low-morale defender +3.
Formation defense: single/double line vs foot +2; single line vs cavalry/large from flank −3; double line vs cavalry/large +3; mop up −2.
Missile: target foot +2 (more damage); target large +3; target own legion in tortoise while halted: handled by the existing "damage = 1" rule (keep it last).

- [ ] **Step 1: Find out which layout is the in-game tortoise.** Read `src/window/building/military.c` (buttons, title ids 12/13) and the C3 text group 138 entries 12/13 (via `lang_get_string` usage or the game text documentation). Record in the PR body which constant is "Schildkröte". If `missile.c:157` checks the wrong constant, fix it to the tortoise one in Step 5.
- [ ] **Step 2: Write the harness** `combat_class_test.c` including `combat_class.c` directly, with asserts:
  `combat_class_for(FIGURE_FORT_MOUNTED,0)==COMBAT_CLASS_CAVALRY`; `combat_class_for(FIGURE_ENEMY47_ELEPHANT,0)==COMBAT_CLASS_LARGE`;
  `combat_class_melee_modifier(SPEAR,CAVALRY)==5`; `(CAVALRY,SPEAR)==-4`; `(FOOT,FOOT)==0`; `(NONE,x)==0`;
  `formation_attack_modifier(0, FORMATION_DOUBLE_LINE_1,1,FOOT,0)==0` (not a legion);
  `formation_attack_modifier(1, FORMATION_DOUBLE_LINE_1,1,FOOT,0)==2`; `formation_defense_modifier(1,FORMATION_DOUBLE_LINE_1,1,CAVALRY,0)==3`;
  `formation_defense_modifier(1,FORMATION_SINGLE_LINE_1,1,CAVALRY,1)==-3`; `formation_attack_modifier(1,FORMATION_MOP_UP,0,FOOT,1)==3`;
  all formation modifiers 0 when `is_halted==0` except mop up.
- [ ] **Step 3: Compile and run the harness; expect link/compile failure** (module missing):
  `python-zig cc -Isrc -Iext <scratchpad>/combat_class_test.c -o <scratchpad>/t && <scratchpad>/t`
- [ ] **Step 4: Implement `combat_class.c/.h`** as pure functions (switch on type, small 6×6 table for the matrix). Add to `CMakeLists.txt` next to `formation_legion.c`.
- [ ] **Step 5: Wire into `combat.c` and `missile.c`.** In `hit_opponent`, after the general bonus: `figure_attack += melee_modifier + formation_attack_modifier(m...)`; after the general defense: `opponent_defense += formation_defense_modifier(opponent_formation..., from_flank = !attack_is_same_direction(opponent->attack_direction, opponent_formation->direction))`. Classes via `combat_class_for(type, 0)` for now. In `missile_hit_target`, add `combat_class_missile_modifier` before the `< 0` clamp; the tortoise "= 1" rule stays after it.
- [ ] **Step 6: Run harness → all asserts pass; compile `combat.c`, `missile.c`, `combat_class.c` with the zig check → no output.**
- [ ] **Step 7: Commit** `Imperium: unit classes and formations decide battles` and open PR 1; merge when both CI builds are green.

### Task 2: New enemy types (PR 2)

**Files:**
- Modify: `src/figure/type.h` (`FIGURE_ENEMY_SHIELD_WALL = 100`, `FIGURE_ENEMY_CATAPHRACT = 101`, `FIGURE_ENEMY_SLINGER = 102`, `FIGURE_TYPE_MAX = 103`), `src/figure/properties.c`, `src/figure/action.c` (table entries), `src/figuretype/enemy.c/.h`, `src/scenario/invasion.c` (table), `src/figure/figure.c` (`figure_is_enemy`, `figure_is_melee_enemy`), `src/figure/name.c`, `src/figure/sound.c`, `src/window/building/figures.c`, `src/figure/combat_class.c` (classes), translations.

**Interfaces:**
- Consumes: `combat_class_for` (Task 1) — add SHIELD_WALL→FOOT, CATAPHRACT→CAVALRY, SLINGER→RANGED.
- Produces: `figure_type figure_enemy_look_alike(figure_type type, int enemy_type);` in `enemy.h` — the existing type whose sprite/behaviour the new type borrows for that nation (identity for old types).

Look-alike per nation (only types that exist in the nation's sprite set; ranged only where the nation has a missile sprite):
| Nation | Shield wall | Cataphract | Slinger | Third slot |
|---|---|---|---|---|
| Barbarian | 49 | | | shield wall 25 % (49: 75) |
| Numidian | | | 51 | slinger 20 % (49: 40, 51: 40) |
| Gaul | 50 | | | shield wall 20 % (50: 40, 53: 40) |
| Celt | 50 | | | shield wall 20 % (50: 60, 48: 20) |
| Goth | | 52 | | cataphract 20 % (49: 50, 52: 30) |
| Pergamum | | | 43 | slinger 20 % (44: 30, 43: 50) |
| Seleucid | | | 43 | slinger 20 % (44: 40, 43: 40) |
| Etruscan | 45 | | | shield wall 20 % (45: 40, 43: 40) |
| Greek | 45 | | | shield wall 20 % (45: 60, 43: 20) |
| Egyptian | | 46 | | cataphract 20 % (44: 70, 46: 10) |
| Carthaginian | 45 | | | shield wall 20 % (45: 70, 47: 10) |
Caesar unchanged.

Properties: shield wall `max_damage 110, attack 8, defense 3, missile_defense 6`; cataphract `max_damage 140, attack 12, defense 5, missile_defense 4`; slinger `max_damage 60, attack 3, missile_attack 6, missile_delay 60`. Speed: shield wall `speed_multiplier 1`, cataphract as its look-alike, slinger as its look-alike.

- [ ] **Step 1: Harness asserts** (extend the Task 1 harness, including `invasion.c`'s table is not possible — instead assert in the harness a copy of the rule): for every nation 0–10 and each new type in its table, `figure_enemy_look_alike(t, nation) != t` and is one of the nation's two original types; percentages of each nation sum to 100.
- [ ] **Step 2: Implement `figure_enemy_look_alike`** and one action `figure_enemy_variant_action(figure *f)`: save `f->type`, set it to the look-alike, call that type's action function, restore the type, then apply the variant's `speed_multiplier` override if any. Register it for 100–102 in `action.c`.
- [ ] **Step 3: Accept the new types everywhere.** `grep -rn "FIGURE_ENEMY_CAESAR_LEGIONARY\|FIGURE_ENEMY53_AXE\|FIGURE_NEW_TYPES" src` and handle each site: `figure_is_enemy` (add 100–102), `figure_is_melee_enemy` (shield wall, cataphract), `enemy_initial` missile check (slinger), names, sounds (as look-alike), figure info window (`draw_enemy` uses look-alike for the portrait; the `FIGURE_NEW_TYPES` range check must not treat 100–102 as citizens).
- [ ] **Step 4: Fill the third slot of the invasion table** with the percentages above.
- [ ] **Step 5: Texts:** `TR_FIGURE_ENEMY_SHIELD_WALL` "Shield wall warrior"/"Schildwall-Krieger", `TR_FIGURE_ENEMY_CATAPHRACT` "Cataphract"/"Panzerreiter", `TR_FIGURE_ENEMY_SLINGER` "Slinger"/"Schleuderer".
- [ ] **Step 6: Harness passes; zig check on every touched file → no output.**
- [ ] **Step 7: Commit** `Imperium: shield walls, cataphracts and slingers among the enemies`, PR 2, merge when both CI builds are green.

### Task 3: Legion specialization (PR 3)

**Files:**
- Modify: `src/figure/formation.h` (field `int specialization; /**< Imperium: legion_specialization */`), `src/figure/formation.c` (write/read the reserved byte at lines ~984/1110), `src/figure/formation_legion.c/.h`, `src/figure/combat_class.c`, `src/figuretype/soldier.c` (range), `src/figure/combat.c`/`missile.c` (pass specialization), `src/window/building/military.c` (button), translations.

**Interfaces:**
- Produces: `typedef enum { LEGION_SPEC_NONE = 0, LEGION_SPEC_TRIARII = 1, LEGION_SPEC_SLINGERS = 2 } legion_specialization;` in `formation.h`;
  `int formation_legion_specialization_available(const formation *m);` (returns the one spec allowed: TRIARII for `FIGURE_FORT_LEGIONARY`, SLINGERS for `FIGURE_FORT_JAVELIN`, else NONE);
  `void formation_legion_toggle_specialization(formation *m);` (NONE ↔ available; resets `has_military_training = 0` and morale to the new-legion value).
- Consumes: `combat_class_for(type, specialization)`: legionary + TRIARII → SPEAR; javelin + SLINGERS → RANGED.

Values: Triarii melee −2 vs foot (in `combat_class_melee_modifier` via SPEAR class: foot→spear +3 already makes them weaker; no extra). Slingers: missile attack +2, range 8 (javelin default 10, `soldier.c:120`), melee attack −2.

- [ ] **Step 1: Harness asserts:** `combat_class_for(FIGURE_FORT_LEGIONARY, LEGION_SPEC_TRIARII)==COMBAT_CLASS_SPEAR`; `combat_class_for(FIGURE_FORT_LEGIONARY, LEGION_SPEC_NONE)==COMBAT_CLASS_FOOT`; `combat_class_for(FIGURE_FORT_MOUNTED, LEGION_SPEC_TRIARII)==COMBAT_CLASS_CAVALRY` (spec ignored where not available).
- [ ] **Step 2: Save:** write `f->specialization` instead of `0` at the reserved byte; read it instead of `buffer_skip`; values > 2 read as NONE. Old saves already have 0 there.
- [ ] **Step 3: Implement toggle/available, class mapping, slinger range and attack, pass `m->specialization` in `combat.c`/`missile.c`.**
- [ ] **Step 4: Legion window button** in `military.c` below the equipment line, label "Train as Triarii"/"Als Triarier ausbilden" (or slingers; "Back to legionaries"/"Zurück zu Legionären", "Back to javelin throwers"/"Zurück zu Speerwerfern"), only shown when `formation_legion_specialization_available` ≠ NONE; the legion title shows the specialization name.
- [ ] **Step 5: Harness passes; zig check on every touched file → no output.**
- [ ] **Step 6: Commit** `Imperium: legions can train as triarii or slingers`, PR 3, merge when both CI builds are green.

### Task 4: Strengths and weaknesses on screen (PR 4)

**Files:** `src/window/building/military.c`, `src/window/building/figures.c`, `src/figure/combat_class.c/.h`, translations.

**Interfaces:**
- Produces: `translation_key combat_class_strength_text(combat_class c);` and `translation_key combat_class_weakness_text(combat_class c);`, `translation_key combat_class_formation_text(int layout);`.

Texts (EN/DE), one line each:
- Classes: Foot "Strong vs spearmen, weak vs elephants and archers" / "Stark gegen Speerträger, schwach gegen Elefanten und Schützen"; Spear "Strong vs cavalry and elephants, weak vs swordsmen" / "Stark gegen Reiter und Elefanten, schwach gegen Schwertkämpfer"; Cavalry "Strong vs archers, weak vs spearmen" / "Stark gegen Schützen, schwach gegen Speerträger"; Ranged "Strong vs foot soldiers, weak vs cavalry" / "Stark gegen Fussvolk, schwach gegen Reiter"; Large "Breaks lines, weak vs spears and missiles" / "Durchbricht Linien, schwach gegen Speere und Geschosse".
- Formations: Line "Good vs foot soldiers, open flank vs cavalry" / "Gut gegen Fussvolk, offene Flanke gegen Reiter"; Double line "Holds charges of cavalry and elephants" / "Hält Angriffen von Reitern und Elefanten stand"; Tortoise "Almost immune to missiles, weak in melee" / "Fast immun gegen Geschosse, schwach im Nahkampf"; Mop up "Strong vs fleeing enemies, weak defense" / "Stark gegen fliehende Feinde, schwache Abwehr".

- [ ] **Step 1: Legion window:** under the existing formation description (title/text ids 12–22) draw the formation line for the focused/current layout and the legion's class line.
- [ ] **Step 2: Enemy info (`draw_enemy`):** draw the class line under the enemy name.
- [ ] **Step 3: zig check → no output.** Read the layout values once more in `military.c` to be sure text and panel sizes fit (panel at `y_offset + 270`, 5 blocks).
- [ ] **Step 4: Commit** `Imperium: show strengths and weaknesses of units and formations`, PR 4, merge when both CI builds are green.
- [ ] **Step 5: Move `plans/imperium-schlacht*.md` to `plans/archive/` with an execution record and a playtest list** (formation effects visible in a battle vs Gauls; Triarii vs Goth cataphracts; slingers' range; old save loads).
