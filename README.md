# Augustus Imperium ![](res/augustus_48.png)

[![Build](https://github.com/eliakuster6/augustus-imperium/actions/workflows/main.yml/badge.svg)](https://github.com/eliakuster6/augustus-imperium/actions/workflows/main.yml)

Augustus Imperium is a fork of [Augustus](https://github.com/Keriew/augustus) with its own gameplay changes.
At its heart is a new game mode, **Imperium**: you start in Rome, found outposts in foreign lands, wage campaigns
against the great empires and, if you like, build the realm together with other players.

The game speaks **English and German**, including all Imperium texts.

> **Made with AI:** The Imperium changes in this fork (code, texts, plans and this README) were created with AI
> assistance, using [Claude Code](https://claude.com/claude-code) by Anthropic. A human sets the ideas and makes
> the decisions, the AI implements them. Every change goes through a pull request and CI (Windows and macOS).
> The plans and how they were carried out are in the [`plans/`](plans/) folder.

## Download

Get the latest version for **Windows** and **Mac** (Intel and Apple Silicon) here:
**[Releases → latest](https://github.com/eliakuster6/augustus-imperium/releases/tag/latest)**

- **Windows:** unzip `augustus-imperium-windows-x64.zip` and run `augustus.exe`.
- **Mac:** open `augustus-imperium-mac.dmg` and drag Augustus into "Applications". On first launch use
  **right-click → Open** (the app is not notarized by Apple). If macOS says the app is "damaged", run
  `xattr -cr /Applications/augustus.app` in Terminal.
- **Updates:** the download includes an update script (Mac: `Augustus-aktualisieren.command`, Windows:
  `Augustus-aktualisieren.bat` in the Augustus folder). Double-click it: it downloads the newest version from the
  `latest` release and replaces the old one. No GitHub account is needed.

Both packages include extra maps (`maps`) and the manual (`manual`).

Like Augustus, Augustus Imperium needs the original **Caesar 3** files (graphics, sounds, etc.), patched to
version 1.0.1.0. On first launch the game asks for your Caesar 3 folder. See [Running the game](#running-the-game).

## The Imperium mode

**Imperium** in the main menu opens the new mode. There you can found a new realm, continue a realm, load one of
several realms or open a shared realm. There is no fixed victory goal: play as long as you like.

### Realm and cities
- Start in **Rome** and build it up as far as you want.
- Found **outposts** in new regions (2000 denarii and 100 settlers). Every region has its own terrain:
  plain, river, coast, island, forest, mountain, desert or steppe.
- Every region also **lacks certain raw materials or foods** (no olives or vines in Britannia, no wheat in
  Graecia). They have to be imported, so your cities depend on trading with each other.
- **Herders** work the herds on the map the way fishing boats work the fishing grounds: build a **herder's hut**
  (Industry > Farm), the herder walks to a herd, tends it and brings the goods back. Sheep give **wool** and meat;
  cattle, deer, wild boar and zebras give meat. Which animals roam the map depends on the terrain. Wool is a new
  trade good that cities buying pottery or furniture also take.
- Every terrain has **advantages and disadvantages** (fishing, raw materials, attacks and more). The game shows
  the bonuses.
- Enemies attack outposts. Hold out and the outpost is **pacified** and becomes a city.
- The **Realm** window switches between your cities. All cities share one calendar.
- Cities you are not playing keep working as **provinces**: they send tribute, goods and veterans, and ask for
  help in a crisis.
- Realms have names and can be renamed. Several realms can exist side by side.

### Maps
- New cities get **randomly generated maps** that follow a blueprint of their terrain (river valley, bay, oasis,
  mountain pass and many more, 24 blueprints in all). No two maps are alike.
- Entry and exit are always reachable.

### Campaigns
- Four great empires with three provinces each: **Persian Empire, Egypt, Carthage, Germanic League**.
- A campaign costs 5000 denarii and 200 settlers and founds a war camp. Repel three attack waves and the province
  is conquered and becomes a pacified city of your realm.
- Up to 25 cities per realm.

### Army and battles
- **Larger and more legions** (24 soldiers per legion, 8 legions as the base).
- Legion **equipment** with weapon resupply, sieges and legion generals.
- **Unit classes** work like rock-paper-scissors: infantry, spearmen, cavalry, ranged units and large units
  (elephants, chariots) are strong against some enemies and weak against others.
- **Formations** really matter. The tortoise is the game's column formation.
- Legions can train as **triarii** (spearmen) or **slingers**.
- New enemies: **shield wall**, **cataphracts** and **slingers**.
- The legion window and the enemy info show strengths and weaknesses.
- **Raids:** Rome and pacified cities are attacked by raiders now and then. With low favor or bad sentiment,
  **praetorians may mutiny**.

### Economy
- **Markets hand out their goods themselves** to every house in range, evenly or by house level. The roaming
  market trader is gone. The market window shows how many houses are supplied.
- You can choose the **workforce** of production and storage buildings.
- The **empire map shows your realm**: the city you play sits in its own region (Rome in Italy), the other
  cities of your realm stand in their regions, and Roman cities you have not won are gone.
- **Trade between your own cities**: every other city of your realm is a trade partner with an open, free
  route. It sells what it produces and buys every other good.
- **Exported goods arrive in your own city**: what a caravan or ship of one of your cities buys is sent to that
  city. It lands in its warehouses and granaries when you play that city next; what finds no room waits there.
- **Trade has no yearly limits** in a realm, neither with your own cities nor with the foreign trade cities.
  You can export as much wheat as your caravans carry.

### Multiplayer through a shared folder
- **Share realm** puts a realm into a cloud folder (Dropbox, Google Drive, OneDrive). Your fellow players open it
  from the Imperium menu with **Open shared realm**.
- A city someone is building in is **locked** for everyone else. Once that player is done, another can carry on
  from the saved state.
- Players send each other **money, goods, messages and soldiers**. Province deliveries and crises are split
  between the players.
- No network connection is needed. The game only reads and writes files, and the cloud service does the transfer.

## What Augustus brings

Augustus Imperium is built on [Augustus](https://github.com/Keriew/augustus). Augustus is a fork of
[Julius](https://github.com/bvschaik/julius) and adds customizable gameplay to Caesar 3, for example roadblocks,
market special orders, a global labour pool, partial warehouse storage, increased game limits, zoom and much more.
The [Augustus manual](res/manual/augustus_manual_en_4_0.pdf) explains all Augustus changes.

Augustus Imperium loads saves from Caesar 3, Julius and Augustus. Saves made with Augustus Imperium do **not**
work in Caesar 3, Julius or the original Augustus.

## Running the game

1. Download the package for your platform (see [Download](#download)).
2. Start the game. It asks for your Caesar 3 folder. You can also copy the game into the Caesar 3 folder.
3. The game needs write access to its data folder, because saves are stored there.
4. Caesar 3 must be patched to version 1.0.1.0. If the patch is missing, Augustus tells you.
   [Download the patch](https://github.com/bvschaik/julius/wiki/Patches).

The game optionally supports the [high-quality MP3 files](https://github.com/bvschaik/julius/wiki/MP3-Support).
More instructions and startup options: [Running Julius](https://github.com/bvschaik/julius/wiki/Running-Julius).

## Building it yourself

See [doc/BUILDING.md](doc/BUILDING.md). CI (`.github/workflows/main.yml`) builds every pull request for
**Windows (MinGW x64)** and **macOS**, and on every push to `master` uploads both packages to the `latest` release.

## Known Caesar 3 bugs

See the list of [Bugs & idiosyncrasies](https://github.com/bvschaik/julius/wiki/Caesar-3-bugs).

## Thanks and license

Many thanks to the developers of [Augustus](https://github.com/Keriew/augustus) and
[Julius](https://github.com/bvschaik/julius), whose work this fork builds on. The Augustus community meets on
[Discord](https://discord.gg/GamerZakh), and maps and scenarios are on
[Caesar 3 Heaven](https://caesar3.heavengames.com/downloads/lister.php?&category=augustus_scen&start=0&s=dls&o=d).
Please do not ask about Augustus Imperium there: this fork is not part of the official Augustus.

License: [GNU AGPL v3](LICENSE.txt), like Augustus.
