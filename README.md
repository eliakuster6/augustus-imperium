# Augustus Imperium ![](res/augustus_48.png)

[![Build](https://github.com/eliakuster6/augustus-imperium/actions/workflows/main.yml/badge.svg)](https://github.com/eliakuster6/augustus-imperium/actions/workflows/main.yml)

Augustus Imperium ist ein Fork von [Augustus](https://github.com/Keriew/augustus) mit eigenen Spieländerungen.
Kern ist ein neuer Spielmodus **Imperium**: Sie beginnen in Rom, gründen Außenposten in fremden Ländern, führen
Feldzüge gegen die großen Reiche und bauen das Reich auf Wunsch zusammen mit anderen Spielern auf.

> **Mit KI entwickelt:** Die Imperium-Änderungen in diesem Fork (Code, Texte, Pläne und dieses README) wurden mit
> KI-Unterstützung erstellt, mit [Claude Code](https://claude.com/claude-code) von Anthropic. Ein Mensch gibt die
> Ideen und Entscheidungen vor, die KI setzt sie um. Jede Änderung läuft als Pull Request durch die CI (Windows und
> macOS). Die Pläne und ihre Umsetzung liegen im Ordner [`plans/`](plans/).

## Download

Die neueste Version für **Windows** und **Mac** (Intel und Apple Silicon) gibt es hier:
**[Releases → latest](https://github.com/eliakuster6/augustus-imperium/releases/tag/latest)**

- **Windows:** `augustus-imperium-windows-x64.zip` entpacken und `augustus.exe` starten.
- **Mac:** `augustus-imperium-mac.dmg` öffnen und Augustus nach „Programme“ ziehen. Beim ersten Start
  **Rechtsklick → Öffnen** (die App ist nicht von Apple notarisiert). Meldet macOS „beschädigt“:
  `xattr -cr /Applications/augustus.app` im Terminal ausführen.

Beide Pakete enthalten zusätzliche Karten (`maps`) und das Handbuch (`manual`).

Wie Augustus braucht auch Augustus Imperium die Originaldateien (Grafik, Ton usw.) von **Caesar 3**, gepatcht auf
Version 1.0.1.0. Beim ersten Start fragt das Spiel nach dem Caesar-3-Ordner. Mehr dazu unter
[Spiel starten](#spiel-starten).

## Der Imperium-Modus

Im Hauptmenü öffnet **Imperium** den neuen Modus. Dort können Sie ein neues Reich gründen, ein Reich fortsetzen,
eines von mehreren Reichen laden oder ein gemeinsames Reich öffnen. Es gibt kein festes Siegziel: Sie spielen,
so lange Sie möchten.

### Reich und Städte
- Start in **Rom**, das Sie beliebig ausbauen.
- **Außenposten** in neuen Regionen gründen (2000 Denare und 100 Siedler). Jede Region hat ihr eigenes Gelände:
  Ebene, Fluss, Küste, Insel, Wald, Gebirge, Wüste oder Steppe.
- Jedes Gelände hat **Vor- und Nachteile** (z. B. Fischfang, Rohstoffe, Angriffe). Das Spiel zeigt die Boni an.
- Außenposten werden von Feinden angegriffen. Halten Sie stand, wird der Außenposten **befriedet** und zur Stadt.
- Über das **Reich**-Fenster wechseln Sie zwischen Ihren Städten. Alle Städte teilen einen gemeinsamen Kalender.
- Nicht gespielte Städte arbeiten als **Provinzen** weiter: Sie liefern Tribut, Waren und Veteranen und bitten in
  Krisen um Hilfe.
- Reiche haben Namen und lassen sich umbenennen. Mehrere Reiche können nebeneinander bestehen.

### Karten
- Neue Städte bekommen **zufällig erzeugte Karten**, die einem Bauplan ihres Geländes folgen (Flusstal, Bucht,
  Oase, Pass und viele mehr, 24 Baupläne). Keine Karte gleicht einer anderen.
- Ein- und Ausgang sind immer erreichbar.

### Feldzüge
- Vier große Reiche mit je drei Provinzen: **Perserreich, Ägypten, Karthago, Germanischer Bund**.
- Ein Feldzug kostet 5000 Denare und 200 Siedler und gründet ein Kriegslager. Wehren Sie drei Angriffswellen ab,
  ist die Provinz erobert und wird zu einer befriedeten Stadt Ihres Reichs.
- Bis zu 25 Städte pro Reich.

### Armee und Schlachten
- **Größere und mehr Legionen** (24 Soldaten pro Legion, 8 Legionen als Grundwert).
- **Ausrüstung** für Legionen mit Waffennachschub, Belagerungen und Legionsgeneräle.
- **Truppengattungen** nach dem Schere-Stein-Papier-Prinzip: Fußtruppen, Speerträger, Reiterei, Fernkämpfer und
  große Einheiten (Elefanten, Streitwagen) sind gegen bestimmte Gegner stark und gegen andere schwach.
- **Formationen** wirken sich wirklich aus. Die Schildkröte ist die Kolonnenformation des Spiels.
- Legionen können sich zu **Triariern** (Speerträger) oder **Schleuderern** ausbilden.
- Neue Gegner: **Schildwall**, **Kataphrakte** und **Schleuderer**.
- Das Legionsfenster und das Gegnerfenster zeigen Stärken und Schwächen an.
- **Überfälle:** Auch Rom und befriedete Städte werden ab und zu von Räubern überfallen. Bei geringer Gunst oder
  schlechter Stimmung können **Prätorianer meutern**.

### Wirtschaft
- **Märkte verteilen ihre Waren selbst** an alle Häuser in ihrer Reichweite: gleichmäßig oder nach Hausstufe.
  Die umherziehende Markthändlerin entfällt. Das Marktfenster zeigt, wie viele Häuser versorgt sind.
- Für Produktions- und Lagergebäude lässt sich die **Belegschaft** einstellen.

### Mehrspieler über einen geteilten Ordner
- Mit **Reich teilen** legen Sie ein Reich in einen Cloud-Ordner (Dropbox, Google Drive, OneDrive). Ihre Mitspieler
  öffnen es im Imperium-Menü über **Gemeinsames Reich öffnen**.
- Eine Stadt, an der jemand baut, ist für die anderen **gesperrt**. Ist der Spieler fertig, kann ein anderer ab dem
  gespeicherten Stand weiterbauen.
- Spieler schicken sich **Geld, Waren, Nachrichten und Soldaten**. Provinzlieferungen und Krisen werden unter den
  Spielern aufgeteilt.
- Das Spiel braucht dafür keine Netzwerkverbindung. Es liest und schreibt nur Dateien, die Übertragung übernimmt
  der Cloud-Dienst.

## Was Augustus mitbringt

Augustus Imperium baut auf [Augustus](https://github.com/Keriew/augustus) auf. Augustus ist ein Fork von
[Julius](https://github.com/bvschaik/julius) und erweitert Caesar 3 um anpassbares Gameplay, zum Beispiel:
Straßensperren, Sonderaufträge für Märkte, einen gemeinsamen Arbeitskräfte-Pool, teilweise Lagerung in
Warenhäusern, höhere Spielgrenzen, Zoom und vieles mehr. Alle Augustus-Änderungen erklärt das
[Augustus-Handbuch (Englisch)](res/manual/augustus_manual_en_4_0.pdf).

Augustus Imperium lädt Spielstände von Caesar 3, Julius und Augustus. Spielstände aus Augustus Imperium
funktionieren **nicht** in Caesar 3, Julius oder dem originalen Augustus.

## Spiel starten

1. Das Paket für Ihre Plattform herunterladen (siehe [Download](#download)).
2. Das Spiel starten. Es fragt nach dem Caesar-3-Ordner. Alternativ das Spiel direkt in den Caesar-3-Ordner kopieren.
3. Das Spiel braucht Schreibrechte im Datenordner, denn dort liegen die Spielstände.
4. Caesar 3 muss auf Version 1.0.1.0 gepatcht sein. Fehlt der Patch, meldet Augustus das.
   [Patch herunterladen](https://github.com/bvschaik/julius/wiki/Patches).

Optional unterstützt das Spiel die [hochwertigen MP3-Dateien](https://github.com/bvschaik/julius/wiki/MP3-Support).
Weitere Hinweise und Startoptionen: [Running Julius](https://github.com/bvschaik/julius/wiki/Running-Julius).

## Selbst bauen

Siehe [doc/BUILDING.md](doc/BUILDING.md). Die CI (`.github/workflows/main.yml`) baut jeden Pull Request für
**Windows (MinGW x64)** und **macOS** und lädt bei jedem Push auf `master` beide Pakete in den Release `latest`.

## Bekannte Fehler aus Caesar 3

Siehe die Liste der [Bugs & idiosyncrasies](https://github.com/bvschaik/julius/wiki/Caesar-3-bugs).

## Dank und Lizenz

Großen Dank an die Entwickler von [Augustus](https://github.com/Keriew/augustus) und
[Julius](https://github.com/bvschaik/julius), auf deren Arbeit dieser Fork aufbaut. Die Augustus-Community trifft
sich auf [Discord](https://discord.gg/GamerZakh); Karten und Szenarien gibt es bei
[Caesar 3 Heaven](https://caesar3.heavengames.com/downloads/lister.php?&category=augustus_scen&start=0&s=dls&o=d).
Fragen zu Augustus Imperium bitte nicht dort stellen, denn dieser Fork ist kein Teil des offiziellen Augustus.

Lizenz: [GNU AGPL v3](LICENSE.txt), wie Augustus.
