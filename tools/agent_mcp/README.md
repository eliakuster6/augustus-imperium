# Agent API + MCP server

Lets an AI agent (Claude Code etc.) play and test Augustus Imperium without a screen.

Two parts:

- **`src/platform/agent_api.c`**: in the game. Only compiled with the CMake option `IMPERIUM_AGENT_API=ON`
  (default OFF, so release builds are unchanged). The game listens on `127.0.0.1:47800`
  (`AUGUSTUS_AGENT_PORT`). Each request is one text line, each answer one JSON line.
  Sockets work on Windows (Winsock), macOS and Linux.
- **`augustus_mcp.py`**: MCP server (Python, `uv`). Starts the game headless and offers the commands as tools.

## Build

```sh
cmake -S . -B build -DIMPERIUM_AGENT_API=ON
cmake --build build -j
ln -s ../res/assets build/assets   # the game looks for its extra assets next to the executable
```

## Run the MCP server

```sh
AUGUSTUS_DATA=~/c3data uv run --script tools/agent_mcp/augustus_mcp.py
```

| Variable | Default |
|---|---|
| `AUGUSTUS_BIN` | `build/augustus` in this repo |
| `AUGUSTUS_DATA` | `~/c3data` (original Caesar 3 files) |
| `AUGUSTUS_AGENT_PORT` | `47800` |
| `AUGUSTUS_HEADLESS` | `1` (SDL dummy video/audio driver); `0` opens a real window |
| `AUGUSTUS_WORKDIR` | `~/.cache/augustus-agent` (screenshots, game log) |

### Useful tools for playing

- `city_summary`: one compact overview (money, labour, houses by type and their needs, understaffed
  buildings, stock, farm progress, newest messages). Start here instead of reading every building.
- `build` / `build_many`: building names work instead of ids (`"road"`, `"prefecture"`, `"small tent"`);
  `build_many` places a whole list in one call.
- `advance_days`: closes message pop-ups by itself and lists the messages that arrived.
- `set_config`: change an `augustus.ini` option for this run only, e.g. to test with a player's settings.
- `set_tax`: set the tax rate; `state` and `city_summary` show the finance overview.
- `emperor`, `set_salary`, `send_gift`, `send_request`: the imperial advisor (favor and its reason,
  salary, personal savings, gifts, Caesar's requests); `games`: colosseum games, imperial games raise favor.
- `clear_rubble`: clear only the ruins in an area so housing can be placed there again.

## Commands (agent API)

| Command | Effect |
|---|---|
| `ping` | liveness check |
| `state` | window, date, speed, treasury, population, labour, ratings, warnings |
| `new_map <terrain> <outpost\|capital> <seed> [variant]` | reproducible Imperium random map |
| `load <path>` / `save <path>` | saved games |
| `days <n> [close]` / `ticks <n> [close]` | run the simulation synchronously (50 ticks = 1 day, 16 days = 1 month). With `close`, message pop-ups are closed automatically. Stops early when another window opens, `ticks` in the answer says how many ran. Lists the messages that arrived |
| `messages [since]` | city messages newer than the given sequence number |
| `figures [type]` | walkers alive in the city |
| `center <x> <y>` | move the camera to a tile |
| `tax <percent>` | set the tax rate |
| `trade [resource import\|export\|none [loads]]` | trade advisor: list or set import/export and the amount to keep |
| `open_route <city id>` | open a trade route like the empire window, paying its cost |
| `emperor` | favor and its reason, rank, salary, personal savings, gift costs, Caesar's requests |
| `salary <rank>` | set the governor's salary to the salary of a rank (0-10) |
| `gift <modest\|generous\|lavish>` | send a gift to the emperor from personal savings |
| `games [id]` | list the colosseum games with cost, goods and why they cannot be held; with an id, hold them |
| `request <id>` | dispatch the goods or money of a request |
| `pause` / `resume` / `speed <percent>` | real-time control |
| `build <type> <x> <y> [<x2> <y2>]` | place a building the way the player would |
| `buildings [type]` / `building <id>` / `building_types` | building data: workers, labour coverage, fire and collapse risk, stock, walker; houses also water, food, desirability and evolve status; farms and workshops their progress; granaries and warehouses the goods they refuse |
| `config <ini key> [value]` | read or set an `augustus.ini` option for the running game only (not saved) |
| `empire` / `empire_scroll <dx> <dy>` | cities of the empire map (type, route, position, sells and buys as `[limit, traded]`), scroll the map |
| `map [x y w h]` / `tiles <x> <y> [w h]` | terrain as text, tile details |
| `screenshot <screen\|city\|minimap> <path>` | PNG of the screen, the whole city or the minimap |
| `click <x> <y> [left\|right]` / `move <x> <y>` / `key <SDL name> [mods]` / `text <s>` | input as SDL events |
| `resize <w> <h>` / `wait_frames <n>` | window size, let frames pass |

Map coordinates are tile coordinates of the scenario (0 … width-1), screen coordinates are pixels.
