# Imperium: units, enemies and formations that matter in battle

Approved by the user ("Vorhandene Figuren reichen, mach es so wie vorgeschlagen"), 2026-12-30.

## Intent
Battles should be tactical: which unit and which formation you send against which enemy decides the
fight, not just raw strength. More own units and more enemies, each with clear strengths and weaknesses.
No new graphics: new units and enemies reuse existing figure sprites.

## Goals
- Combat classes with a rock-paper-scissors matrix, for own troops and enemies alike.
- Formations change attack and defense depending on the attacker's class.
- Two new own units, three new enemy types, spread over the nations.
- The legion window explains what each formation is good and bad against; enemy info shows the
  enemy's strengths and weaknesses.

## Non-goals / anti-goals
- No new sprites, sounds or buildings for their own sake.
- Existing nations must still play like themselves; no enemy may become unbeatable for a starting city.
- Save games stay loadable (old saves keep working, values default sensibly).
- Windows and macOS both (CLAUDE.md).

## Approaches
1. **Class matrix + formation modifiers on top of the existing hit formulas (chosen).** One small module
   maps every soldier/enemy figure type to a class and returns attack/defense modifiers for
   (attacker class, defender class, defender formation). `combat.c` and `missile.c` call it next to the
   existing equipment/general modifiers. Small, testable, keeps the original numbers as the base.
2. Rewrite combat into a data table per type pair. Rejected: huge, hard to balance, breaks original feel.
3. Only retune `properties.c` numbers. Rejected: cannot express "strong against X".

## Design

### Combat classes
| Class | Own | Enemy |
|-------|-----|-------|
| Foot (infantry) | legionary, auxiliary infantry | sword (44, 45, 49, 50), axe, gladiator, Caesar legionary, new shield wall |
| Spear | new Triarii | spear (43, 51) when in melee |
| Cavalry | mounted | Caesar mounted, mounted archer (in melee), new cataphract |
| Ranged | javelin, archer, tower sentry | spear throwers when shooting, mounted archer when shooting, new slinger |
| Large | – | elephant, chariot, camel |

Matrix (melee attack bonus of attacker vs defender class; numbers are starting values to balance):
- Spear vs cavalry/large: +5. Cavalry vs ranged: +5. Foot vs spear: +3.
- Ranged missiles vs foot without shield cover: +2. Large vs foot in a line: +4 (they break lines).
- Missiles vs large: +3.
- Cavalry vs spear: −4.

### Formations (own legions, while halted)
- **Line** (single line / double line front): +2 attack and +2 defense vs foot; −3 defense vs cavalry
  and large hitting the flank (attack direction not matching formation direction).
- **Tortoise**: missile damage almost nil (existing rule, keep it), −3 melee attack.
  Slower marching if the movement code allows it cheaply; otherwise leave out and say so.
- **Double line**: +3 defense vs cavalry and large (holds a charge).
- **Mop up**: +3 attack vs enemies of a formation with low morale, −2 defense.
- Verify which internal layout constant is the in-game "Schildkröte": the missile rule checks
  `FORMATION_COLUMN`, the button is `FORMATION_TORTOISE`. If they mismatch, that is an existing bug: fix it.

### New own units (no new buildings)
A fort can **specialize** its legion (button in the fort/legion window, like the workforce button):
- Legionary fort → **Triarii** (spear class): strong vs cavalry/large, weaker vs foot. Legionary sprites.
- Javelin fort → **Slingers** (ranged): stronger missiles vs foot, shorter range, weaker in melee.
  Javelin sprites.
Specialization is stored per formation in the reserved byte of the Imperium formation record
(`formation.c`, "equipment (u8), reserved (u8)") so the save format does not grow. Changing it
retrains the legion (morale/training reset, like a new legion) so it is not free to swap mid-battle.

### New enemy types (new figure types ≥ 100, existing sprites)
- **Shield wall warrior** (foot, high missile defense, slow): sword sprite of its nation.
- **Cataphract** (heavy cavalry, high defense, weak vs spear): chariot/mounted sprite of its nation.
- **Slinger** (ranged, weak in melee): spear sprite of its nation.
They go into the empty third slot of the nations' invasion table (`scenario/invasion.c`), e.g.
Gauls/Celts/Goths → shield wall, Seleucids/Pergamum/Numidians → cataphract or slinger, Carthage/Egypt →
slinger. Each new type must be accepted everywhere enemies are recognised (`figure_is_enemy`, names,
sounds, figure info window, targeting).

### Display
- Formation info text in the legion window lists "strong against / weak against".
- Enemy figure info shows class and strengths/weaknesses.
- Texts in English and German (other languages fall back to English).

## Phasing (one PR each, merged after both CI builds are green)
1. Combat classes, matrix and formation modifiers (+ tortoise check).
2. New enemy types and invasion table.
3. Legion specialization (Triarii, slingers).
4. Display in legion window and enemy info.

## Left to the builder
Exact numbers (start from the values above), how slingers' shorter range is implemented, which nation
gets which new enemy, wording of the texts.
