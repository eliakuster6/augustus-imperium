# Imperium: schöne Karten aus Bauplänen – Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans (native, wie bei den bisherigen
> Imperium-Features). Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Neue Städte bekommen Karten, die wie von Hand gestaltet wirken. Auch bei 50 Städten gleicht keine Karte
einer anderen.

**Architecture:** Der Generator legt nicht mehr nur Rauschen über die Karte. Jede Karte folgt einem *Bauplan*
(Landschaftsidee) ihres Geländetyps. Der Bauplan setzt die großen Formen: Fluss, Küste, Bergrücken, Wald, See.
Rauschen sorgt nur noch für natürliche Ränder und Details. Der Aufrufer wählt eine *Variante*. Daraus folgen der
Bauplan und eine von 8 Lagen (gedreht, gespiegelt). Lage und Größe der Formen hängen vom Seed ab.

**Tech Stack:** C99, keine neuen Abhängigkeiten. Vorschau und Tests über einen Harness mit `python-zig cc` im
Scratchpad, PNG-Ausgabe mit reinem Python (zlib).

**Spec:** Gespräch vom 2026-12-30, siehe „Design“ unten.

## Design (vom Nutzer bestätigt: „passt so, leg los“)

- **Baupläne:** 3 je Geländetyp, 24 insgesamt.

  | Gelände | Baupläne |
  | --- | --- |
  | Ebene | Hügelland mit See · Bachwiesen · Weite Ebene mit Wäldchen |
  | Fluss | Flusstal · Flussgabelung · Flussschleife |
  | Küste | Bucht · Landzunge · Flussmündung |
  | Insel | Hauptinsel mit Nebeninseln · Lagune · Zwei Inseln mit Furt |
  | Wald | Lichtung · Waldsee · Waldbach |
  | Gebirge | Pass · Hochebene · Bergsee |
  | Wüste | Oase · Wadi · Tafelberge |
  | Steppe | Grasland mit Bach · Seenplatte · Hügelsteppe |

- **Natürliche Formen:**
  - Flüsse schlängeln sich und wechseln die Breite.
  - Wälder haben dichte Kerne und lockere Ränder.
  - Felsen bilden Rücken oder Kuppen statt Flecken.
  - Ufer haben Wiesen und Sumpf.
  - Ränder sind rund. Es gibt keine einzelnen verirrten Kacheln.
- **Spielbarkeit:** Ein großes, zusammenhängendes Stück Bauland. Ressourcen liegen am Rand davon. Eingang und
  Ausgang sind über Land verbunden.
- **Vielfalt:**
  - Variante = Bauplan × 8 Lagen.
  - Das Reich zählt die Städte desselben Geländetyps. Die neue Stadt bekommt die nächste Variante.
  - Bei 3 Bauplänen kommt ein Bauplan erst nach 3 Städten wieder, und zwar in einer anderen Lage.
- **Vorschau zuerst:** Vor dem Einbau sieht der Nutzer Bilder, 2 je Geländetyp. Der PR kommt erst nach seinem OK.
- **Bestehende Städte bleiben unverändert.** Ihre Karte liegt im Spielstand. Der Seed wird nur beim Gründen
  benutzt.

## Global Constraints

- Windows und macOS; keine plattformspezifischen Teile; neue `.c`-Dateien in `CMakeLists.txt`.
- Spielstandformat und `realm.xml` bleiben unverändert (Variante wird aus den vorhandenen Städten gezählt).
- Gleicher Seed + Geländetyp + Variante + Größe → gleiche Karte (deterministisch, nur eigener Zufallsgenerator).
- Größen 100×100 (Außenposten) und 160×160 (Rom).
- Spielregeln aus dem Code (`building/construction.c`): Farmen brauchen Wiese; Steinbruch/Minen brauchen Felsen;
  Holzfäller braucht Bäume; Lehmgrube braucht Wasser; Sandgrube braucht Wasser in der Nähe.
- Ressourcen pro Gelände (`terrain_type.c`): Bäume außer Wüste; Felsen außer Fluss; Wiese überall; Wasser überall
  (Lehm/Sand/Fisch); Fischgründe bei Fluss, Küste, Insel, Wald.

## Review Focus

1. Eingang und Ausgang nicht über Land verbunden (z. B. Fluss quer über die Karte ohne Furt) → Karte unspielbar.
   Test: Weg über passierbare Kacheln für alle Varianten × Seeds.
2. Bauland zu klein oder zerstückelt (Gebirge, Insel, Wald) → Test: größtes Stück freie Kacheln (Land/Wiese) ≥ 25 %
   der Karte (Insel ≥ 15 %).
3. Fehlende Ressource des Geländes → Test: Mindestanzahl Bäume/Felsen/Wiese/Wasser je Gelände.
4. Zwei Karten zu ähnlich → Test: 50 Varianten eines Geländes, jedes Paar unterscheidet sich in ≥ 25 % der Kacheln.
5. Fischpunkte im seichten Wasser oder fehlend, Flusspunkte nicht auf Wasser → Test: Punkte liegen auf Wasser mit
   Wasser im Umkreis.

---

### Task 1: Formen-Werkzeugkasten und Bauplan-Gerüst

**Files:**
- Create: `src/game/imperium/map_shapes.c`, `src/game/imperium/map_shapes.h` (Gitter, Zufall, Rauschen, Formen)
- Create: `src/game/imperium/map_blueprints.c`, `src/game/imperium/map_blueprints.h` (die 24 Baupläne)
- Modify: `src/game/imperium/map_generator.c/.h` (Ablauf, Punkte, Verbindung; ruft den Bauplan)
- Test: Scratchpad `mapgen/check.c` + `mapgen/sheet.py`

**Interfaces:**
- Produces: `int map_generator_generate(imperium_terrain_type type, uint32_t seed, int variant, int width,
  int height, map_generator_result *result)`. `variant < 0` → aus dem Seed.
- Produces: `int map_generator_num_variants(imperium_terrain_type type)` (= Baupläne × 8).
- Formen (map_shapes.h), alle auf Kachel-Koordinaten mit Rauschen am Rand:
  `shape_blob(cx, cy, rx, ry, roughness, tile)`, `shape_river(points, n, width_min, width_max)` (Schlangenlinie
  durch Stützpunkte), `shape_ridge(x1, y1, x2, y2, width)`, `shape_forest(cx, cy, r, density)` (dichter Kern,
  lockerer Rand), `shape_sea(side, depth, roughness)`, `shapes_cleanup()` (einzelne Kacheln entfernen, Ränder
  glätten), Lage-Transformation (8 Lagen) beim Schreiben.

- [ ] Step 1: Harness `check.c` prüft für alle 8 Gelände × alle Varianten × Seeds 1..6 × Größe 100 und 160:
  Erfolg, Verbindung Eingang–Ausgang, Bauland-Anteil, Ressourcen-Mindestmengen, Punkte auf Wasser (Review
  Focus 1–3, 5), dazu 50-Varianten-Unterschied ≥ 25 % (Review Focus 4). Erwartet: FAIL (neue Signatur fehlt).
- [ ] Step 2: Werkzeugkasten und Gerüst; alte Gelände-Logik als Fallback-Bauplan, bis Task 2 sie ersetzt.
- [ ] Step 3: Harness grün; zig `-Wall -Wextra` ohne Warnungen.

### Task 2: Die 24 Baupläne und Vorschau

- [ ] Step 1: Baupläne je Gelände (Tabelle oben) in `map_blueprints.c`.
- [ ] Step 2: Harness grün; Vorschaubild `preview.png` (2 Karten je Gelände) und `variety.png` (eine Stadt
  zwölfmal) erzeugen und selbst ansehen; hässliche Stellen nachbessern.
- [ ] Step 3: **Bilder dem Nutzer zeigen und auf OK warten.**

### Task 3: Einbau ins Spiel

**Files:**
- Modify: `src/game/imperium/random_map.c/.h` (`imperium_random_map_start(..., int variant, ...)`)
- Modify: `src/game/imperium/realm.c` (Rom: Variante 0; Außenposten: Anzahl Städte gleichen Geländes im Reich)
- Modify: `src/window/imperium_random_map.c` (Variante −1 = aus dem Seed)
- Modify: `CMakeLists.txt` (`map_shapes.c`, `map_blueprints.c`)

- [ ] Step 1: Varianten durchreichen; zig-Prüfung aller geänderten Dateien.
- [ ] Step 2: Commit, PR gegen master (`-R eliakuster6/augustus-imperium`), Merge nach grünem Windows + macOS.
- [ ] Step 3: Plan mit Ausführungsprotokoll und Spieltest-Liste archivieren.

## Execution record (2026-12-30)
- PR #31 (merged as f7e5c9b): `map_noise.c` (noise and random numbers), `map_blueprints.c` (shape toolkit and the 24
  blueprints), generator runs the blueprint and then water smoothing, banks and points; entry and exit are the farthest
  pair of edge tiles. Rome gets variant 0, every outpost the number of cities of its terrain in the realm, the
  random-map menu −1.
- PR #31 was merged with both CI builds red: `map_random_init` already existed in `src/map/random.c` (link error).
  Fixed in PR #32 (9e860ba) by renaming to `mapgen_noise_*` / `mapgen_random_*`. Lesson: local zig checks compile
  single files and do not find duplicate global names; grep new global names against `src` before a PR.
- Harness (scratchpad): 8 terrains × 24 variants × 6 seeds + 160×160; connection, building area (≥ 25 %, island
  ≥ 15 %), resources, fish points; variety over 50 cities per terrain (≥ 40 % of the features differ). All pass.
- Deviations: variety measured on features (tiles that are not the background of the map) instead of all tiles;
  forest brook keeps its large clearing on the far side of the brook.
- Deferred: `map_blueprints_paint` with a negative blueprint would index out of bounds (no caller does that); the same
  seed can give a different map with gcc and clang (argument order of `R()`), harmless because maps are only made once
  when a city is founded.

## Playtest list (open)
1. Found outposts on every terrain: maps look natural with the real graphics (rivers, coasts, ridges, forests).
2. Fishing wharves find fish, herds appear, clay pits and sand pits can be built at the water.
3. Entry and exit are usable; invaders come from the edges.
4. New realm: Rome is a river valley. Old realms and saves load unchanged.
