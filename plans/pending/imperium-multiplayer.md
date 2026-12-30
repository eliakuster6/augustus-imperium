# Imperium: Mehrspieler über einen geteilten Ordner

Wunsch Elia (2026-12-30): Mehrere Spieler bauen gemeinsam an einem Reich. Eine Stadt, an der jemand
baut, ist für die anderen gesperrt. Geht der Spieler offline, kann ein anderer ab dem gespeicherten
Stand weiterbauen. Dazu Interaktion zwischen den Städten (Variante 1 + 2 aus dem Gespräch).

## Ausgangslage (aus dem Code)

- Ein Reich liegt in `<Spielstände>/imperium/realm<N>/`: `realm.xml` (alle Städte, Reichsdatum) und
  `city<N>.svx` pro Stadt (`src/game/imperium/realm.c`). Jedes Speichern schreibt beides.
- Nicht gespielte Städte sind „Provinzen“ der gespielten Stadt: Tribut, Waren, Veteranen, Krisen
  (`src/game/campaign/provinces.c`, `deliver()`, `send_recruits()`, `start_crisis()`).
- Kalender: beim Laden rückt eine Stadt auf das Reichsdatum vor (`imperium_realm_on_game_loaded`).
- Feldzug-Zustand: nur ein Feldzug gleichzeitig, abgeleitet aus dem Reich (`war.c`, `imperium_war_sync_with_realm`).
- Ordnerauswahl: `system_show_select_folder_dialog()`. Im SDL2-Build (CI nutzt SDL2) nur mit
  `USE_TINYFILEDIALOGS`. `ext/tinyfiledialogs` liegt bei, ist aber nicht eingeschaltet.
- Kein Netzwerkcode im Spiel. Der geteilte Ordner (Dropbox, Google Drive, OneDrive) übernimmt die
  Übertragung, das Spiel liest und schreibt nur Dateien.

## Grundprinzip: jede Datei hat genau einen Schreiber

Cloud-Dienste erzeugen Konfliktkopien, wenn zwei Rechner dieselbe Datei ändern. Darum schreibt jeder
Spieler nur eigene Dateien; alles Gemeinsame wird beim Lesen zusammengesetzt.

```
<geteilter Ordner>/
  realm.xml                    Name, Version, Erstellungsdatum (nur beim Erstellen geschrieben)
  cities/city<N>.xml           Metadaten einer Stadt (nur vom Sperr-Inhaber geschrieben)
  cities/city<N>.svx           Spielstand der Stadt (nur vom Sperr-Inhaber geschrieben)
  locks/city<N>.<spieler>.lock Sperre: Spieler, Zähler, Zeit (nur von diesem Spieler)
  claims/region<R>.<spieler>   Anspruch auf eine Region beim Gründen
  claims/war.<spieler>         Anspruch auf den einzigen Feldzug
  inbox/city<N>/<zeit>-<spieler>-<nr>.xml    Lieferung/Soldaten/Krise an eine Stadt
  inbox/player-<name>/<zeit>-<spieler>-<nr>.xml  Nachricht an einen Spieler
```

Geschrieben wird immer erst in eine `.tmp`-Datei und dann umbenannt, damit der Cloud-Dienst nie eine
halbe Datei überträgt.

## Phasen

### Phase 1: Geteiltes Reich mit Sperren (höchstes Risiko zuerst)
Verified when: CI grün (Windows + macOS). Zwei Spiel-Instanzen auf einem Rechner mit demselben Ordner
(simuliert zwei Spieler): A öffnet Rom, B sieht „Rom: gespielt von A“ und kann es nicht öffnen;
A wechselt oder beendet, B öffnet Rom mit dem Stand von A.
Files to touch: `src/game/imperium/shared_realm.c/.h` (neu), `src/game/imperium/realm.c/.h`,
`src/window/imperium_menu.c`, Reich-Fenster (`src/window/imperium_*.c`), `src/core/config.c/.h`
(Spielername, Ordnerpfad), `CMakeLists.txt` (`shared_realm.c`, tinyfiledialogs), Übersetzungen EN/DE

#### Step 1.1: Speicherort-Schicht und neues Dateilayout (Size: M)
- `realm.c` liest/schreibt Städte über eine Schicht, die entweder das bisherige lokale Reich
  (unverändert, `realm.xml` mit allen Städten) oder ein geteiltes Reich (Layout oben) bedient.
- Geteiltes Reich: Reichsdatum = neuestes Datum aller `city<N>.xml`; jede Stadt speichert ihr eigenes Datum.
- Neue Städte im geteilten Reich bekommen die Id `100 + Region`, damit zwei Spieler nie dieselbe Id vergeben.
- Verification: `zig cc -Wall -Wextra -Wpedantic` auf allen geänderten Dateien; CI.
- Blocked by: none

#### Step 1.2: Sperren mit Herzschlag (Size: M)
- Öffnen einer Stadt: keine frische fremde Sperre → eigene Sperre schreiben, 3 s warten, erneut prüfen.
  Liegen zwei frische Sperren vor, gewinnt die mit dem kleineren (Zeit, Spielername).
- Herzschlag: Zähler in der eigenen Sperre jede Minute (Echtzeit) erhöhen.
- Fremde Sperre gilt als verwaist, wenn sich ihr Inhalt 5 Minuten lang (lokal beobachtet) nicht
  geändert hat. Unabhängig von abweichenden Uhren der Rechner.
- Beim Herzschlag auch prüfen, ob ein anderer die Sperre gewonnen hat. Dann: eigenen Stand als
  `city<N>-konflikt-<spieler>.svx` sichern, Meldung, zurück ins Reich-Menü.
- Wechseln, Beenden, Hauptmenü: speichern, dann Sperre löschen. Zusätzlich speichert die Stadt jeden
  Spielmonat, damit nach einem Absturz höchstens ein Monat fehlt.
- Verification: CI; Zwei-Instanzen-Test (siehe Phase).
- Blocked by: 1.1

#### Step 1.3: Menü: Reich teilen / beitreten, Spielername (Size: S)
- Imperium-Menü: „Gemeinsames Reich öffnen“ (Ordner wählen) und im Reich-Fenster „Reich teilen“
  (kopiert das aktuelle lokale Reich in einen gewählten Ordner und spielt ab dann dort weiter).
- Spielername wird beim ersten Mal abgefragt und in der Konfiguration gespeichert.
- Ordnerauswahl über tinyfiledialogs (in `CMakeLists.txt` für Windows und macOS eingeschaltet).
- Reich-Fenster zeigt pro Stadt „gespielt von X“ und eine Schaltfläche „Sperre aufheben“ (mit Rückfrage)
  für verwaiste Sperren.
- Unterschiedliche Spielversion im `realm.xml` → Warnung beim Öffnen, Spielen bleibt erlaubt.
- Blocked by: 1.2

#### Step 1.4: Gründen und Feldzug ohne Doppelungen (Size: S)
- Gründen: Anspruch `claims/region<R>.<spieler>` schreiben, 3 s warten, erneut prüfen; bei zwei Ansprüchen
  gewinnt der frühere. Der Verlierer bekommt Geld und Siedler zurück.
- Feldzug: gleiches Verfahren mit `claims/war.<spieler>`; Anspruch fällt weg, wenn der Feldzug endet.
- Blocked by: 1.2

### Phase 2: Mitspieler-Städte als Provinzen, Tribut aufteilen
Verified when: CI grün. Mit zwei Instanzen: jede bekommt die halbe Lieferung; allein die volle.
Files to touch: `src/game/campaign/provinces.c`, `src/game/imperium/realm.c`, `src/game/imperium/shared_realm.c`

#### Step 2.1: Aufteilen und Krisen (Size: S)
- Lieferungen (Tribut, Waren, Veteranen) werden durch die Anzahl Spieler mit frischer Sperre geteilt
  (mindestens 1, also man selbst), bei jeder Lieferung neu gezählt, abgerundet.
- Städte, die ein Mitspieler gerade spielt, liefern weiter als Provinz (mit ihrem zuletzt gespeicherten Stand).
- Krisen (Wachstum/Plünderung einer Provinz) treffen nur Städte, die niemand spielt. Die Änderung geht als
  Eintrag in `inbox/city<N>/`. Die Provinz-Anzeige rechnet offene Einträge schon mit ein, angewendet werden
  sie vom nächsten Spieler, der die Stadt öffnet.
- Blocked by: Phase 1

### Phase 3: Waren, Geld und Nachrichten schicken
Verified when: CI grün. A schickt 500 Dn und 4 Ladungen Wein an Rom; wer Rom als nächstes spielt,
bekommt sie zu Beginn des nächsten Monats samt Meldung. A schickt B eine Nachricht, sie erscheint bei B.
Files to touch: `src/game/imperium/inbox.c/.h` (neu), Reich-Fenster, neues Fenster „Lieferung“ und
„Nachricht“ (`src/window/imperium_send.c`), `src/game/campaign/provinces.c` (`deliver_goods` wiederverwenden),
Meldungstexte, Übersetzungen EN/DE, `CMakeLists.txt`

#### Step 3.1: Postfach (Size: S)
- Einträge schreiben/lesen/löschen; nur der Empfänger löscht. Monatlich und beim Laden einer Stadt wird
  ihr Postfach und das Spieler-Postfach abgearbeitet.
- Blocked by: Phase 1

#### Step 3.2: Lieferung schicken (Size: M)
- Im Reich-Fenster bei einer anderen Stadt „Lieferung schicken“: Geld und bis zu 3 Warenarten.
  Ware wird sofort aus den Lagerhäusern des Absenders genommen, Geld aus der Kasse.
- Ankunft wie Provinz-Lieferungen. Ware ohne Platz im Lager bleibt im Postfach und kommt im nächsten Monat erneut.
- Blocked by: 3.1

#### Step 3.3: Nachrichten (Size: S)
- Textfeld (max. 200 Zeichen) an einen Spieler; erscheint als Meldung, sobald er irgendeine Stadt spielt.
- Blocked by: 3.1

### Phase 4: Militärhilfe
Verified when: CI grün. A schickt 8 Soldaten aus einer Legion an B's Stadt; dort betreten sie die
Karte am Eingang und gehen in ein Fort mit freien Plätzen. Ohne freien Platz warten sie im Postfach.
Files to touch: `src/game/imperium/inbox.c`, `src/window/imperium_send.c`, `src/game/campaign/provinces.c`
(`send_recruits`/`find_legion_needing_soldiers` wiederverwenden), `src/figure/formation_legion.c`, Übersetzungen

#### Step 4.1: Soldaten abziehen und ankommen lassen (Size: M)
- Absender wählt Legion und Anzahl; die Soldaten verlassen die Karte (wie beim Fernkampf) und werden
  aus der Legion entfernt.
- Empfänger: Soldaten erscheinen am Eingang und gehen wie Veteranen ins Fort; Rest bleibt im Postfach.
- Blocked by: 3.1

## Decision log
| Decision | Chosen option | Why |
| --- | --- | --- |
| Übertragung | Geteilter Cloud-Ordner, kein Server | Wahl Elia; kein Netzwerkcode, keine Kosten, Win/Mac gleich |
| Interaktionen | Waren + Geld, Nachrichten, Militärhilfe | Wahl Elia (keine Rangliste) |
| Tribut bei mehreren Spielern | Geteilt durch Anzahl Spieler online | Wahl Elia |
| Militärhilfe | Soldaten kommen am Eingang an und gehen ins Fort (Veteranen-Logik) | Wahl Elia |
| Dateien | Jede Datei hat genau einen Schreiber, Gemeinsames wird beim Lesen zusammengesetzt | Keine Konfliktkopien des Cloud-Dienstes |
| Verwaiste Sperre | Inhalt 5 Min. unverändert (lokal beobachtet) + Knopf „Sperre aufheben“ | Unabhängig von falsch gehenden Uhren |
| Gleichzeitiges Öffnen | Früherer Zeitstempel gewinnt, Verlierer sichert Konfliktkopie | Selten, aber nie Datenverlust |
| Stadt-Ids im geteilten Reich | 100 + Region | Keine doppelten Ids bei gleichzeitigem Gründen |
| Reichsdatum | Neuestes Datum aller Städte | Kein gemeinsam geschriebener Wert |
| Krisen | Nur in Städten, die niemand spielt, per Postfach | Laufende Simulation eines Mitspielers nicht überschreiben |
| Ordnerauswahl | tinyfiledialogs einschalten | Liegt schon in `ext/`, SDL2-Build hat sonst keinen Dialog |
| Lokale Reiche | Bleiben unverändert spielbar; „Reich teilen“ kopiert | Alte Spielstände funktionieren weiter |
| Gleichzeitiges Öffnen (umgesetzt) | Keine 3-s-Wartezeit; alle 5 s Prüfung auf fremde Sperre, Verlierer sichert Konfliktkopie | Cloud-Dienste brauchen oft länger als 3 s, die Wartezeit hätte nichts gesichert |
| Regionsanspruch (umgesetzt) | Die Sperre der neuen Stadt (Id 100 + Region) ist der Anspruch, keine eigenen `claims/`-Dateien; kein Feldzug-Anspruch | Gleichzeitiges Gründen derselben Region = gleichzeitiges Öffnen derselben Stadt; zwei Feldzüge im selben Moment sind selten und harmlos |
| Spielername und Ordnerliste | Lokal in `<Spielstände>/imperium/shared.txt`, nicht in XML | Ordnerpfade mit `&` oder `"` würden XML ohne Escaping brechen |
| Reich-Id eines geteilten Reichs | Zufällig (100 Mio. bis 2 Mrd.), Spielstände werden beim Laden auf diese Id umgestellt | Lokale Ids zweier Spieler (realm1) würden kollidieren |
| Ordnerauswahl | tinyfiledialogs für SDL2 auf Windows und macOS freigeschaltet | Nebeneffekt: Auch die Benutzerordner-Einrichtung bietet jetzt einen Ordnerdialog an |

## Not yet specified
- Phase 1: Wie schnell die Cloud-Dienste Dateien abgleichen, lässt sich nur im echten Einsatz prüfen.
  Die Wartezeit von 3 s ist ein erster Wert und steht als Konstante in `shared_realm.c`.
- Phase 4: ob Soldaten beim Absender aus der Legion entfernt werden können, ohne die Formation zu
  zerstören. Wird beim Start von Phase 4 im Code geprüft.

## Always / Never
- Always: Windows und Mac gleich; Texte EN + DE; lokale Reiche und alte Spielstände funktionieren weiter;
  ein PR pro Phase, Merge nach grüner CI (Windows + macOS).
- Never: eigener Server oder Netzwerkcode; Echtzeit-Koop in derselben Stadt; Rangliste;
  zusätzliche CI-Plattformen; Änderung am Spielstandformat.

## Progress
| Phase | Status |
| --- | --- |
| 1 Geteiltes Reich mit Sperren | PR offen |
| 2 Provinzen und Tribut | PR offen |
| 3 Lieferungen und Nachrichten | PR offen |
| 4 Militärhilfe | PR offen |
