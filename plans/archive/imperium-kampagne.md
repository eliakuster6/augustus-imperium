# Imperium-Kampagne (offene Reichs-Kampagne)

Neuer Spielmodus **neben** der bestehenden Kampagne: Start in Rom, Rom beliebig ausbauen,
Aussenposten auf zufällig erzeugten Karten gründen, gegen Feinde sichern, dann weiter ausbauen.
Jedes Gelände hat eigene Vor- und Nachteile. Kein Endziel (Sandbox). Später erweiterbar um
Feldzüge gegen grosse Reiche (z. B. Perser) – nicht Teil dieses Plans.

## Ausgangslage (aus dem Code)

- Engine simuliert genau **eine** Stadt pro Karte. Mehrere Städte = mehrere Spielstände.
- Leere Karte erzeugen: `create_blank_map()` in `src/game/file_editor.c` (nutzt `scenario_editor_create`).
- Szenario aus Speicher starten: `game_file_start_scenario_from_buffer()` (`src/game/file.c`).
- Ohne Siegziel spielen: `scenario.is_open_play` (`src/scenario/data.h`).
- Invasionen zur Laufzeit: `scenario_invasion_start_from_action()` (`src/scenario/invasion.h`).
- Abstrakte Städte gibt es schon: `src/game/campaign/provinces.c` (Tribut, Waren, Veteranen, Krisen, XML im Config-Ordner).
- Klimazonen (zentral, Norden, Wüste): `scenario_property_climate()`.
- Rohstoffe hängen am Gelände (Holz: Bäume, Eisen/Marmor: Felsen, Ton: Wasser, Fisch: Fischgründe).
- Lokal kein Compiler: Build-Verifikation nur über CI (Windows MinGW x64 + macOS), Spieltest durch Elia.

## Phasen

### Phase 1: Zufallskarten-Generator (höchstes Risiko zuerst)
Verified when: CI grün (Win + Mac); Elia startet über einen Testeintrag eine Zufallskarte je Geländetyp,
sie ist spielbar (Einwanderer kommen an, Handelswege, Rohstoffe passen zum Gelände).
Files to touch: `src/map/generator.c/.h` (neu), `CMakeLists.txt`, `src/game/file_editor.c` (blank-map-Teil wiederverwendbar machen), `src/window/new_career.c` oder Hauptmenü (Testeintrag)

#### Step 1.1: Geländeerzeugung mit Seed (Size: M)
- Value-Noise-Höhen-/Feuchtekarte → Wasser, Ufer, Wiese, Bäume, Felsen, Erhebungen, Sumpf; Parameter pro Geländetyp.
- Gleicher Seed = gleiche Karte (reproduzierbar, nur `core/random`-unabhängiger eigener PRNG).
- Danach alle `map_tiles_update_all_*` wie im Editor, damit die Grafik stimmt.
- Verification: CI-Build; Testkarten visuell durch Elia.
- Blocked by: none

#### Step 1.2: Spielpunkte platzieren (Size: S)
- Ein-/Ausgang am Kartenrand mit begehbarer Verbindung, Flussein-/-ausgang wenn Fluss, 4–8 Invasionspunkte am Rand, Fischgründe im Wasser, Herden auf Wiese.
- Prüfung, dass Ein- und Ausgang verbunden sind (Routing), sonst neu würfeln.
- Blocked by: 1.1

#### Step 1.3: Testeintrag „Zufallskarte“ (Size: S)
- Menüpunkt startet eine Zufallskarte (Geländetyp wählbar) als offenes Spiel. Wird in Phase 2 durch den Imperium-Modus ersetzt.
- Blocked by: 1.2

### Phase 2: Imperium-Modus – Rom
Verified when: Hauptmenü → „Imperium“ → Neues Reich startet Rom; speichern/fortsetzen funktioniert auf Win und Mac.
Files to touch: `src/game/imperium/empire_state.c/.h` (neu), `src/window/imperium_menu.c` (neu), `src/window/main_menu.c`, `src/core/dir.h`/`dir.c` (Ordner `imperium/`), Übersetzungen EN/DE

#### Step 2.1: Reichsstatus speichern (Size: M)
- `imperium/<Reichsname>/reich.xml`: Städte (Name, Region, Gelände, Seed, Status, Zusammenfassung wie Provinz), gemeinsames Datum.
- Pro Stadt ein Spielstand `imperium/<Reichsname>/<stadt>.svx`; Spielstandformat bleibt unverändert.
- Blocked by: 1.3

#### Step 2.2: Menü und Start Rom (Size: S)
- „Imperium“ im Hauptmenü: Neues Reich / Fortsetzen. Rom = grosse Karte, Gelände Fluss/Ebene, offenes Spiel, Startgeld.
- Blocked by: 2.1

### Phase 3: Aussenposten
Verified when: Aus Rom einen Aussenposten gründen, hin und her wechseln, inaktive Stadt liefert und kann bedroht werden, Befriedung schaltet den Ausbau frei.
Files to touch: `src/window/imperium_map.c` (neu), `src/game/imperium/outpost.c/.h` (neu), `src/game/campaign/provinces.c` (Logik für Imperium nutzbar machen), `src/game/tick.c`, Übersetzungen

#### Step 3.1: Regionen und Gründung (Size: M)
- Reichskarte mit festen Regionen (je mit Geländetyp); Gründung kostet Gold + Siedler aus der Herkunftsstadt.
- Blocked by: 2.2

#### Step 3.2: Stadt wechseln + abstrakte Simulation (Size: M)
- Wechsel = aktuelle Stadt speichern und zusammenfassen, Ziel laden; vergangene Zeit wird für inaktive Städte abstrakt nachgerechnet (Lieferungen, Krisen, Wachstum).
- Blocked by: 3.1

#### Step 3.3: Feinde und Befriedung (Size: M)
- Unbefriedete Aussenposten: regelmässige Invasionen, Bevölkerungsdeckel, Grossbauten gesperrt. Befriedungsbedingung (siehe Entscheide) schaltet frei.
- Blocked by: 3.2

### Phase 4: Gelände mit Vor- und Nachteilen
Verified when: Jeder Geländetyp spielt sich spürbar anders; Übersicht im Reichsfenster zeigt Boni/Mali.
Files to touch: `src/game/imperium/terrain_type.c/.h` (neu), Produktions-/Handels-/Invasionscode an den passenden Stellen, Übersetzungen

#### Step 4.1: Geländetabelle (Size: S) – Rohstoffe, Klima, Erlaubtes, Invasionshäufigkeit
#### Step 4.2: Modifikatoren anwenden (Size: M) – Erträge, Handel, Feinde

## Decision log
| Decision | Chosen option | Why |
| --- | --- | --- |
| Karten für Aussenposten | Zufällig erzeugt | Wunsch Elia: unendlich viele Orte |
| Endziel | Keins (offenes Spiel) | Wunsch Elia; Feldzüge später |
| Verhältnis zur alten Kampagne | Eigener Modus daneben | Wunsch Elia |
| Inaktive Städte | Laufen abstrakt weiter | Wunsch Elia; Engine kann nur eine Stadt simulieren |
| Spielstandformat | Unverändert, Meta-Daten in XML | Kompatibilität, kein Save-Bruch |
| Geländetypen | Ebene, Fluss, Küste, Insel, Wald, Gebirge, Wüste, Steppe | Wunsch Elia |
| Gemeinsamer Kalender | Ja, inaktive Städte werden für die vergangene Zeit abstrakt nachgerechnet | Empfehlung angenommen |
| Reichskarte | Feste Regionen mit festem Geländetyp, Karte bei Gründung zufällig | Empfehlung angenommen |
| Gründungskosten | 2000 Dn + 100 Siedler aus der gründenden Stadt | Empfehlung angenommen |
| Vor Befriedung | Max. 800 Einwohner, Grossbauten gesperrt, ca. jährlich Invasion | Empfehlung angenommen |
| Befriedung | Mind. 1 Fort und 3 Jahre ohne Plünderung | Empfehlung angenommen |
| Verlust | Aussenposten geht nie ganz verloren, nur Plünderung (−40 %) | Empfehlung angenommen |
| Lieferungen | Inaktive Städte liefern an die gerade gespielte Stadt | Empfehlung angenommen |
| Kartengrösse | Rom 160×160, Aussenposten 100×100 | Empfehlung angenommen |
| Testen | Build via CI (Win + Mac), lokal Syntax-Check mit `zig cc` und Generator-Test, Spieltest durch Elia | Kein lokaler Voll-Build möglich |
| Generator ohne Editor-Grafik | Leere Karte via `game_file_editor_create_blank_map`, Grafik via `map_tiles_update_all`, Ablage als `.mapx`, Start über normalen Szenario-Lader | Keine Abhängigkeit von den Editor-Dateien des Originalspiels |
| Spielmodus ohne Elia-Tests | Phasen werden nach grüner CI gemergt, Spieltest später | Wunsch Elia („mache weiter ohne testen“) |
| Reich-Markierung im Spielstand | Versteckte Szenario-Variablen `imperium_realm` / `imperium_city` | Spielstandformat bleibt gleich (wie Provinzkrisen) |
| Reich-Speicherung | Jedes Speichern (auch Autosave) schreibt zusätzlich `city<N>.svx` + `realm.xml` | „Fortsetzen“ hat immer den neuesten Stand |
| Rom | Gelände Fluss, 160×160, Startgeld 8000 | Tiber; grosse Hauptstadt |
| Regionen | 12 feste: Hispanien (Ebene), Gallien (Fluss), Germanien (Wald), Britannien (Küste), Sizilien (Insel), Afrika (Wüste), Dakien (Gebirge), Sarmatien (Steppe), Griechenland (Küste), Korsika (Insel), Rätien (Gebirge), Pannonien (Ebene) | Jedes Gelände mindestens einmal; Liste statt Kartenbild (einfach, später erweiterbar) |
| Max. Städte | Rom + 12 Regionen = 13 | Passt ohne Scrollen ins Reich-Fenster |
| Gründen = Wechseln | Gründung speichert die Heimatstadt und startet sofort den Außenposten; Wechseln kam deshalb schon in 3.1 | Ohne Rückweg wäre die Gründung eine Einbahnstraße |
| Mindestbevölkerung zum Gründen | 200 (damit 100 Siedler gehen können) | Stadt soll nicht leergeräumt werden |
| Inaktive Städte | Werden zu „Provinzen“ der gespielten Stadt und nutzen die bestehende Provinz-Logik (Tribut Einw./40, 25 % Waren, Veteranen, Krisen) | Bewährter Code, keine Doppelung |
| Kalender-Abgleich | Beim Laden einer Reich-Stadt (Wechseln, Fortsetzen, Laden-Dialog) rückt ihre Zeit auf das Reichsdatum vor; Reichsdatum = neuestes je erreichtes Datum | Ein Hook in `game_file_load_saved_game` deckt alle Wege ab |
| Wachstum inaktiver Städte | Nur über Krisen (+10 % / −40 %), kein automatisches Wachstum | Einfach; Ausbau einer Stadt passiert, wenn man sie spielt |
| Plünderung (angepasst) | Feinde bleiben > 3 Monate am Stück in der Stadt → Befriedung beginnt von vorn; abgewehrte Angriffe stören nicht | Barbaren gehen erst, wenn sie besiegt sind; „3 Jahre ohne Invasion“ wäre bei jährlichen Angriffen unerreichbar |
| Angriffe auf Außenposten | Erster nach 18 Monaten, dann alle 10–14 Monate; Stärke 6 + 3 pro Angriff, max. 30; Volk je Region (Goten, Gallier, Kelten, Numider, Karthager, Griechen, Etrusker, Barbaren) | Spürbar, aber anfangs schaffbar |
| Gesperrte Großbauten | Hippodrom, Kolosseum, Triumphbogen, große und Grand-Tempel, Gouverneurspalast, Senat, Pantheon, Leuchtturm, Karawanserei, Münze, großes Mausoleum, Nymphäum | „Großbauten gesperrt“ konkretisiert |
| Gelände-Effekte | Produktionsbonus/-malus je Rohstoff (±25/50 %), Angriffsstärke/-abstand je Gelände; Werte in `terrain_type.c` (EFFECTS), Beschreibung beim Zeigen auf eine Region | Erste Werte ohne Spieltest, leicht nachzustellen |
| Gebirge ohne Höhenstufen | Berge als Felsrücken, keine Erhebungen/Rampen in Phase 1 | Rampen-Logik riskant; später möglich |

## Not yet specified
- Phase 4: genaue Zahlen pro Geländetyp – werden nach Spieltests von Phase 3 abgestimmt. Eine erste Rohstofftabelle liegt seit Phase 1 in `src/game/imperium/terrain_type.c`.
- Phase 2 (geklärt): Die Zufallskarte wird nur kurz als `imperium_random_map.mapx` in den Szenario-Ordner geschrieben, gestartet und sofort wieder gelöscht. Danach lebt jede Stadt nur noch als Spielstand in `<Spielstände>/imperium/realm<N>/city<N>.svx`.
- Phase 3: Liste mehrerer Reiche im Menü (heute setzt „Fortsetzen“ nur das zuletzt gespielte Reich fort; ältere bleiben auf der Festplatte).
- Später: Feldzüge gegen Grossreiche (Perser) – Nebel, eigener Plan.

## Always / Never
- Always: Windows und Mac gleich; Texte EN + DE; alte Kampagne und alte Spielstände funktionieren weiter; ein PR pro Phase, Merge erst bei grüner CI.
- Never: zusätzliche CI-Plattformen; mehrere Städte gleichzeitig voll simulieren; Feldzüge gegen Grossreiche in diesem Plan.

## Progress
| Phase | Status |
| --- | --- |
| 1 Zufallskarten | gemergt (PR #9) |
| 2 Rom | gemergt (PR #10) |
| 3 Aussenposten | gemergt (PR #11, #12, #13) |
| 4 Gelände | PR #14 |

## Ausführungsprotokoll (2026-12-29)

**Ausgeliefert**
- PR #9 Zufallskarten-Generator (8 Gelände), Testfenster „Zufallskarte“.
- PR #10 Reich mit Rom, Imperium-Menü, Speichern pro Stadt unter `<Spielstände>/imperium/realm<N>/`.
- PR #11 12 Regionen, Reich-Fenster (Imperialer Berater → „Reich“), Außenposten gründen, Städte wechseln.
- PR #12 Gemeinsamer Kalender, inaktive Städte als Provinzen (Tribut, Waren, Veteranen, Krisen).
- PR #13 Angriffe, Einwohnergrenze 800, gesperrte Großbauten, Befriedung.
- PR #14 Gelände-Effekte (Produktion, Angriffe), Vor-/Nachteile im Regionen-Fenster.

**Abweichungen vom Plan**
- Wechseln kam schon in 3.1 (Gründen landet im neuen Außenposten).
- „Plünderung“ neu definiert: Feinde > 3 Monate am Stück in der Stadt.
- Höchstens 13 Städte (Rom + 12 Regionen).
- „Fortsetzen“ lädt nur das zuletzt gespielte Reich (keine Reich-Auswahl).
- Gebirge ohne Höhenstufen, nur Felsen.

**Verifikation**
- Jede Phase: alle geänderten Dateien lokal mit `zig cc -Wall -Wextra -Wpedantic` warnungsfrei; CI Windows MinGW x64 + macOS grün vor jedem Merge.
- Generator: 320 Karten (8 × 40 Seeds) mit gültigem Ein-/Ausgang und erreichbaren Invasionspunkten.
- Kein Spieltest (Wunsch Elia: später).

**Spieltest-Liste (offen)**
1. Hauptmenü → Imperium → Neues Reich: Rom startet, Einwanderer kommen über eine Straße zum Eingang.
2. Grafik auf jeder Zufallskarte: Wasserränder, Bäume, Sumpf, Insel-Landbrücke.
3. Spiel speichern, beenden, „Reich fortsetzen“: gleicher Stand.
4. Imperialer Berater → Reich → Außenposten gründen (2000 Dn, 200+ Einwohner): Außenposten startet im aktuellen Jahr, Rom hat 100 Einwohner weniger.
5. Zurück nach Rom wechseln: Datum rückt vor, alle 3 Monate „Lieferung aus Ihrem Reich“.
6. Außenposten: Großbauten gesperrt, max. 800 Einwohner, erster Angriff nach ~18 Monaten mit dem Volk der Region (richtige Grafik?).
7. Fort bauen, 36 Monate ohne Plünderung → Meldung „Außenposten befriedet“, Großbauten frei.
8. Produktionsboni spürbar (z. B. Holz im Wald, Eisen im Gebirge).

**Offen für später**
- Feldzüge gegen Großreiche (z. B. Perser).
- Reich-Auswahl im Menü, Höhenstufen im Gebirge, Feinabstimmung der Werte nach Spieltest.
