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

## Commands (agent API)

| Command | Effect |
|---|---|
| `ping` | liveness check |
| `state` | window, date, speed, treasury, population, labour, ratings, warnings |
| `new_map <terrain> <outpost\|capital> <seed> [variant]` | reproducible Imperium random map |
| `load <path>` / `save <path>` | saved games |
| `days <n>` / `ticks <n>` | run the simulation synchronously (50 ticks = 1 day, 16 days = 1 month); stops early when a window such as a message opens, `ticks` in the answer says how many ran |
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
