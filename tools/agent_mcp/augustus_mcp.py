# /// script
# requires-python = ">=3.10"
# dependencies = ["mcp>=1.2,<2"]
# ///
"""MCP server that lets an AI agent play and test Augustus Imperium.

It starts the game (built with -DIMPERIUM_AGENT_API=ON) without a visible window and talks to it over the
local agent API socket (see src/platform/agent_api.c).

Environment:
  AUGUSTUS_BIN          path to the augustus executable (default: build/augustus next to this repo)
  AUGUSTUS_DATA         Caesar 3 data directory (default: ~/c3data)
  AUGUSTUS_AGENT_PORT   TCP port of the agent API (default: 47800)
  AUGUSTUS_HEADLESS     1 (default) runs with SDL's dummy video driver; 0 opens a real window
  AUGUSTUS_WORKDIR      folder for screenshots and logs (default: ~/.cache/augustus-agent)
"""

from __future__ import annotations

import json
import os
import socket
import subprocess
import time
from pathlib import Path

from mcp.server.fastmcp import FastMCP, Image

REPO = Path(__file__).resolve().parents[2]
BIN = Path(os.environ.get("AUGUSTUS_BIN", REPO / "build" / "augustus"))
DATA = Path(os.environ.get("AUGUSTUS_DATA", Path.home() / "c3data")).expanduser()
PORT = int(os.environ.get("AUGUSTUS_AGENT_PORT", "47800"))
HEADLESS = os.environ.get("AUGUSTUS_HEADLESS", "1") != "0"
WORKDIR = Path(os.environ.get("AUGUSTUS_WORKDIR", Path.home() / ".cache" / "augustus-agent")).expanduser()

mcp = FastMCP("augustus-imperium")

_process: subprocess.Popen | None = None
_sock: socket.socket | None = None
_reader = None


class GameError(RuntimeError):
    pass


def _connect(timeout: float = 0.5) -> None:
    global _sock, _reader
    s = socket.create_connection(("127.0.0.1", PORT), timeout=timeout)
    s.settimeout(120)
    _sock = s
    _reader = s.makefile("r", encoding="utf-8", newline="\n")


def _disconnect() -> None:
    global _sock, _reader
    try:
        if _sock:
            _sock.close()
    finally:
        _sock = None
        _reader = None


def send(command: str) -> dict:
    """Sends one command line and returns the decoded JSON answer."""
    if "\n" in command:
        raise GameError("commands must be a single line")
    for attempt in range(2):
        if _sock is None:
            try:
                _connect()
            except OSError as exc:
                raise GameError(f"game is not running or not reachable on port {PORT}: {exc}. Call start_game.")
        try:
            _sock.sendall((command + "\n").encode("utf-8"))
            line = _reader.readline()
            if not line:
                raise OSError("connection closed")
            return json.loads(line)
        except OSError:
            _disconnect()
            if attempt == 1:
                raise GameError("lost connection to the game (did it crash? see the log via game_log)")
    raise GameError("unreachable")


def result(command: str) -> str:
    answer = send(command)
    return json.dumps(answer, ensure_ascii=False)


def _log_path() -> Path:
    return WORKDIR / "augustus-stdout.log"


@mcp.tool()
def start_game(width: int = 1280, height: int = 800) -> str:
    """Starts Augustus Imperium headless and waits until it answers. Restarts it if it is already running.
    Returns the game state (normally the main menu)."""
    global _process
    stop_game()
    if not BIN.exists():
        raise GameError(f"augustus binary not found at {BIN}; build with -DIMPERIUM_AGENT_API=ON")
    if not DATA.exists():
        raise GameError(f"Caesar 3 data directory not found at {DATA}; set AUGUSTUS_DATA")
    WORKDIR.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    env["AUGUSTUS_AGENT_PORT"] = str(PORT)
    if HEADLESS:
        env.setdefault("SDL_VIDEODRIVER", "dummy")
        env.setdefault("SDL_AUDIODRIVER", "dummy")
    log = open(_log_path(), "w")
    _process = subprocess.Popen([str(BIN), "--windowed", str(DATA)], cwd=WORKDIR, env=env,
                                stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
    deadline = time.time() + 60
    while time.time() < deadline:
        if _process.poll() is not None:
            raise GameError(f"game exited with code {_process.returncode}:\n{game_log(40)}")
        try:
            _connect()
            break
        except OSError:
            time.sleep(0.25)
    else:
        raise GameError("game did not open the agent port within 60 s")
    send(f"resize {width} {height}")
    return result("state")


@mcp.tool()
def stop_game() -> str:
    """Stops the running game."""
    global _process
    _disconnect()
    if _process and _process.poll() is None:
        _process.terminate()
        try:
            _process.wait(10)
        except subprocess.TimeoutExpired:
            _process.kill()
    _process = None
    return "stopped"


@mcp.tool()
def game_log(lines: int = 60) -> str:
    """Returns the last lines of the game's console output (useful after a crash)."""
    path = _log_path()
    if not path.exists():
        return "(no log yet)"
    return "\n".join(path.read_text(errors="replace").splitlines()[-lines:])


@mcp.tool()
def state() -> str:
    """Current window, date, speed, treasury, population, labour, ratings and warnings."""
    return result("state")


@mcp.tool()
def new_map(terrain: str = "plain", size: str = "outpost", seed: int = 1, variant: int = -1) -> str:
    """Starts a reproducible Imperium random map and shows the city.
    terrain: plain, river, coast, island, forest, mountain, desert, steppe. size: outpost (100x100) or capital
    (160x160). The same seed and variant always give the same map."""
    return result(f"new_map {terrain} {size} {seed} {variant}")


@mcp.tool()
def load_game(path: str) -> str:
    """Loads a saved game (.sav / .svx), absolute path or relative to the game's save folder."""
    return result(f"load {path}")


@mcp.tool()
def save_game(path: str) -> str:
    """Saves the current game to the given path."""
    return result(f"save {path}")


@mcp.tool(structured_output=False)
def screenshot(kind: str = "screen"):
    """Returns a PNG of the game. kind: screen (what the player sees) or minimap. kind city renders the whole
    city at full zoom; that file is very large, so only its path is returned."""
    WORKDIR.mkdir(parents=True, exist_ok=True)
    path = WORKDIR / f"shot-{kind}-{int(time.time() * 1000)}.png"
    answer = send(f"screenshot {kind} {path}")
    if not answer.get("ok"):
        raise GameError(answer.get("error", "screenshot failed"))
    if kind == "city":
        return f"saved full city screenshot to {path}"
    return Image(path=str(path))


@mcp.tool()
def city_map(x: int = 0, y: int = 0, width: int = 0, height: int = 0) -> str:
    """Text map of the terrain, one character per tile (legend included). width/height 0 = whole map."""
    answer = send(f"map {x} {y} {width} {height}")
    if not answer.get("ok"):
        return json.dumps(answer)
    header = "    " + "".join(str((x + i) // 10 % 10) if (x + i) % 10 == 0 else " " for i in range(len(answer["rows"][0])))
    rows = [f"{y + i:3d} {row}" for i, row in enumerate(answer["rows"])]
    return f"legend: {answer['legend']}\nx starts at {x}, y at {y}\n{header}\n" + "\n".join(rows)


@mcp.tool()
def tiles(x: int, y: int, width: int = 1, height: int = 1) -> str:
    """Detailed info (terrain flags, desirability, building) for a rectangle of tiles (max 1024)."""
    return result(f"tiles {x} {y} {width} {height}")


@mcp.tool()
def buildings(type_id: int = 0) -> str:
    """Lists buildings (id, type, name, position, size, state, workers, house data). type_id 0 = all."""
    return result(f"buildings {type_id}")


@mcp.tool()
def building(building_id: int) -> str:
    """Details of one building."""
    return result(f"building {building_id}")


@mcp.tool()
def building_types() -> str:
    """All building type ids with their names. build and build_many also accept these names."""
    return result("building_types")


@mcp.tool()
def empire() -> str:
    """Cities of the empire map: type (1 ours, 2 trade, 4 distant foreign), open route, position, and what they
    sell and buy as resource id -> [yearly limit, traded this year]. Also the size of the map."""
    return result("empire")


_type_cache: dict[str, int] = {}
SMALL_TEMPLES = range(60, 65)  # BUILDING_SMALL_TEMPLE_CERES ... _VENUS
LARGE_TEMPLES = range(65, 70)
ALIASES = {"garden": 39, "gardens": 39, "housing": 10, "house": 10, "engineer": 81, "farm": 100,
           # the game calls farms by their crop only ("Wheat", "Vines", ...)
           "wheatfarm": 100, "vegetablefarm": 101, "fruitfarm": 102, "olivefarm": 103, "olivesfarm": 103,
           "vinefarm": 104, "vinesfarm": 104, "vineyard": 104, "pigfarm": 105, "weaponsworkshop": 112,
           "furnitureworkshop": 113, "potteryworkshop": 114, "wineworkshop": 110, "oilworkshop": 111}


def _normalize(name: str) -> str:
    return "".join(c for c in name.lower() if c.isalnum())


def _type_id(building: str | int) -> int:
    """Building type id from an id or a name (case and spaces ignored, unique prefixes or parts allowed)."""
    if isinstance(building, int) or str(building).strip().isdigit():
        return int(building)
    if not _type_cache:
        answer = send("building_types")
        for entry in answer.get("types", []):
            name = _normalize(entry["name"])
            if entry["id"] in SMALL_TEMPLES:
                _type_cache["smalltemple" + name] = entry["id"]
            elif entry["id"] in LARGE_TEMPLES:
                _type_cache["largetemple" + name] = entry["id"]
            # several types share a name (small and large temples, ...): the first keeps it, all get "name id"
            _type_cache.setdefault(name, entry["id"])
            _type_cache[f"{name}{entry['id']}"] = entry["id"]
        _type_cache.update({alias: type_id for alias, type_id in ALIASES.items() if type_id in _type_cache.values()})
    wanted = _normalize(str(building))
    for candidate in (wanted, wanted + "s", wanted + "es"):
        if candidate in _type_cache:
            return _type_cache[candidate]
    plain = [name for name in _type_cache if not name[-1].isdigit()]
    matches = sorted({name for name in plain if name.startswith(wanted)}) or \
        sorted({name for name in plain if wanted in name})
    if len(matches) == 1:
        return _type_cache[matches[0]]
    if matches:
        raise GameError(f"building name {building!r} is ambiguous: {', '.join(matches[:15])}")
    raise GameError(f"unknown building {building!r}; see building_types")


def _build(building: str | int, x: int, y: int, x2: int | None, y2: int | None) -> dict:
    x2 = x if x2 is None else x2
    y2 = y if y2 is None else y2
    answer = send(f"build {_type_id(building)} {x} {y} {x2} {y2}")
    if answer.get("ok") and not answer.get("placed") and not answer.get("warnings"):
        answer["hint"] = ("nothing was placed and the game gave no reason: the area is already built up, the "
                          "start or end tile is blocked (tree, rock, water, building) or there is no free path; "
                          "check with tiles")
    return answer


@mcp.tool()
def build(building: str | int, x: int, y: int, x2: int | None = None, y2: int | None = None) -> str:
    """Places a building like the player would. building: type id or name ("road", "prefecture", "well",
    "small tent" for housing, "small temple ceres", "large temple mars", ...). x,y is the start tile, x2,y2 the end tile for roads, walls, aqueducts,
    housing areas, clearing land. Buildings are placed with x,y as their top corner, except reservoirs: there
    x,y is the middle tile, as under the player's cursor. Reports cost, money spent, the building at x,y and
    warnings."""
    return json.dumps(_build(building, x, y, x2, y2), ensure_ascii=False)


@mcp.tool()
def build_many(builds: list[list[str | int]]) -> str:
    """Places several buildings in one call. Each entry is [building, x, y] or [building, x, y, x2, y2], e.g.
    [["road", 0, 57, 5, 66], ["prefecture", 12, 70]]. Returns one short line per entry and the treasury."""
    lines = []
    for index, entry in enumerate(builds):
        try:
            if len(entry) not in (3, 5):
                raise GameError("expected [building, x, y] or [building, x, y, x2, y2]")
            coords = [int(v) for v in entry[1:]]
            answer = _build(entry[0], *coords, *([None, None] if len(coords) == 2 else []))
            if not answer.get("ok"):
                lines.append(f"{index}: {entry} ERROR {answer.get('error')}")
                continue
            placed = "placed" if answer.get("placed") else "NOT placed"
            warnings = "; ".join(answer.get("warnings", []) + ([answer["hint"]] if "hint" in answer else []))
            lines.append(f"{index}: {entry} {placed}, spent {answer.get('spent')}" + (f" ({warnings})" if warnings else ""))
        except (GameError, ValueError) as exc:
            lines.append(f"{index}: {entry} ERROR {exc}")
    state_answer = send("state")
    lines.append(f"treasury {state_answer.get('treasury')}")
    return "\n".join(lines)


@mcp.tool()
def clear_rubble(x: int, y: int, width: int, height: int) -> str:
    """Clears only the rubble in a rectangle (ruins of burnt or collapsed buildings), leaving buildings
    alone, so housing can be placed there again. Returns how many tiles were cleared and the money spent."""
    answer = send(f"map {x} {y} {width} {height}")
    if not answer.get("ok"):
        return json.dumps(answer)
    cleared = spent = 0
    for row_index, row in enumerate(answer["rows"]):
        column = 0
        while column < len(row):
            if row[column] != "r":
                column += 1
                continue
            start = column
            while column < len(row) and row[column] == "r":
                column += 1
            result_answer = send(f"build 9 {x + start} {y + row_index} {x + column - 1} {y + row_index}")
            cleared += column - start
            spent += result_answer.get("spent", 0)
    return json.dumps({"cleared_tiles": cleared, "spent": spent})


@mcp.tool()
def advance_days(days: int = 1, close_messages: bool = True) -> str:
    """Runs the simulation for the given number of days as fast as possible (a month has 16 days).
    Message pop-ups (fire, hunger, requests, ...) are closed automatically unless close_messages is False;
    the answer lists every message that arrived meanwhile. If another window opens, the run stops early:
    "ticks" says how many ran (50 per day)."""
    return _advance(f"days {days}", close_messages)


def _advance(command: str, close_messages: bool) -> str:
    answer = send(command + (" close" if close_messages else ""))
    if answer.get("ok"):
        arrived = sorted(answer.get("messages", []), key=lambda m: m["sequence"])
        answer["messages"] = [f"{m['sequence']} {m['year']}/{m['month']} {m['title']}" for m in arrived]
    return json.dumps(answer, ensure_ascii=False)


@mcp.tool()
def set_config(key: str, value: int | None = None) -> str:
    """Reads or sets an augustus.ini option for the running game only (not saved to the file), e.g.
    gameplay_change_warehouses_dont_accept. Returns the current and the default value."""
    return result(f"config {key}" if value is None else f"config {key} {value}")


@mcp.tool()
def advance_ticks(ticks: int = 1, close_messages: bool = True) -> str:
    """Runs the simulation for the given number of ticks (50 ticks = 1 day), see advance_days."""
    return _advance(f"ticks {ticks}", close_messages)


@mcp.tool()
def trade(resource: str = "", mode: str = "", amount: int | None = None) -> str:
    """Trade settings like the trade advisor. Without arguments: every resource with its status (0 none,
    1 import, 2 export), stock in loads and whether an open route buys or sells it. With resource (e.g.
    "pottery") and mode (import, export, none): sets it; amount = loads to keep when exporting or to reach
    when importing."""
    command = f"trade {resource} {mode or 'none'}" if resource else "trade"
    if resource and amount is not None:
        command += f" {amount}"
    return result(command)


@mcp.tool()
def open_route(city_id: int) -> str:
    """Opens the trade route to an empire city (ids from empire) like the empire window's button, paying its
    cost in money and goods."""
    return result(f"open_route {city_id}")


@mcp.tool()
def set_tax(percent: int) -> str:
    """Sets the tax rate in percent (0-25), like the finance advisor's buttons. Returns the state with the
    finance overview."""
    return result(f"tax {percent}")


@mcp.tool()
def emperor() -> str:
    """Imperial advisor: favor with the reason the ratings advisor gives, player rank, salary (and whether it is
    above the rank, which costs favor every year), personal savings, gift costs and Caesar's requests with
    whether they can be sent now."""
    return result("emperor")


@mcp.tool()
def set_salary(rank: int) -> str:
    """Sets the governor's salary to the salary of a rank (0-10). A salary above the player's rank lowers the
    emperor's favor each year; at or below the rank it costs nothing."""
    return result(f"salary {rank}")


@mcp.tool()
def send_gift(size: str) -> str:
    """Sends a gift to the emperor from the governor's personal savings: "modest", "generous" or "lavish".
    Raises favor; repeated gifts without a pause help less."""
    return result(f"gift {size}")


@mcp.tool()
def games(hold_game_id: int = 0) -> str:
    """Games in the colosseum (entertainment advisor): cost from personal savings, goods needed, whether they
    can be held and why not. Imperial games (id 2) raise favor by 2 every month for a year. Pass an id to
    hold those games."""
    return result(f"games {hold_game_id}")


@mcp.tool()
def send_request(request_id: int) -> str:
    """Dispatches the goods or money of one of Caesar's requests (ids from `emperor`), like the imperial
    advisor's button."""
    return result(f"request {request_id}")


@mcp.tool()
def messages(since_sequence: int = 0) -> str:
    """City messages (the message list of the game) newer than since_sequence, oldest first: title, date,
    params (often a building id or tile offset)."""
    answer = send(f"messages {since_sequence}")
    if answer.get("ok"):
        answer["messages"].sort(key=lambda m: m["sequence"])
    return json.dumps(answer, ensure_ascii=False)


@mcp.tool()
def figures(type_id: int = 0) -> str:
    """Walkers alive in the city (id, type, name, tile, action state, home building, destination, cargo).
    type_id 0 = all."""
    return result(f"figures {type_id}")


@mcp.tool()
def center_view(x: int, y: int) -> str:
    """Moves the camera so tile x,y is in the middle of the screen (then take a screenshot)."""
    return result(f"center {x} {y}")


FOODS = ("wheat", "vegetables", "fruit", "meat", "fish")


def _count(values) -> dict:
    counts: dict = {}
    for value in values:
        counts[value] = counts.get(value, 0) + 1
    return dict(sorted(counts.items(), key=lambda item: -item[1]))


@mcp.tool()
def city_summary() -> str:
    """Compact overview for deciding what to do next: date, money, population, labour, ratings, warnings,
    houses by type, why they do not evolve, and their needs (no water, no food in stock for houses above
    small tents, which need none, high fire or collapse risk), understaffed buildings,
    stock in granaries and warehouses, farm progress, and the newest messages."""
    st = send("state")
    if not st.get("ok"):
        return json.dumps(st)
    all_buildings = [b for b in send("buildings").get("buildings", []) if b["state"] == 1]  # in use, no rubble
    houses = [b for b in all_buildings if "house_level" in b]
    others = [b for b in all_buildings if "house_level" not in b]
    summary = {key: st.get(key) for key in ("date", "treasury", "finance", "population", "labor", "ratings",
                                            "warnings")}
    summary["houses"] = {
        "count": len(houses),
        "population": sum(b["population"] for b in houses),
        "by_type": _count(b["name"] for b in houses),
        "evolve_status": _count(b.get("evolve", "") + b.get("worst_desirability", "")
                                for b in houses if b["population"] > 0),
        "no_water_or_well": [b["id"] for b in houses if not b["water"] and not b["well"]],
        "no_food_stock": [b["id"] for b in houses if b["house_level"] > 0
                          and not any(b["resources"].get(f) for f in FOODS)],
        "no_tax_collector": len([b for b in houses if b["population"] > 0 and not b.get("tax_coverage")]),
        "fire_risk_over_50": [b["id"] for b in houses if b["fire_risk"] > 50],
        "collapse_risk_over_50": [b["id"] for b in houses if b["damage_risk"] > 50],
    }
    summary["buildings"] = _count(b["name"] for b in others)
    summary["understaffed"] = [
        f"{b['id']} {b['name']} {b['workers']}/{b['required_workers']}"
        for b in others if b["required_workers"] and b["workers"] < b["required_workers"]]
    summary["at_risk"] = [
        f"{b['id']} {b['name']} fire {b['fire_risk']} collapse {b['damage_risk']}"
        for b in others if not b.get("fire_proof") and (b["fire_risk"] > 50 or b["damage_risk"] > 50)]
    summary["storage"] = {
        f"{b['id']} {b['name']}": {"stock": b["resources"], **({"refuses": b["storage"]["not_accepting"]}
                                                              if b.get("storage", {}).get("not_accepting") else {})}
        for b in others if "storage" in b}
    summary["production"] = {f"{b['id']} {b['name']}": b["progress"] for b in others if "progress" in b}
    recent = send("messages 0").get("messages", [])
    recent.sort(key=lambda m: m["sequence"])
    summary["recent_messages"] = [f"{m['sequence']} {m['year']}/{m['month']} {m['title']}" for m in recent[-8:]]
    return json.dumps(summary, ensure_ascii=False)


@mcp.tool()
def set_paused(paused: bool = True) -> str:
    """Pauses or resumes real-time play (advance_days works either way)."""
    return result("pause" if paused else "resume")


@mcp.tool()
def set_speed(percent: int = 100) -> str:
    """Sets the real-time game speed in percent."""
    return result(f"speed {percent}")


@mcp.tool()
def click(x: int, y: int, button: str = "left") -> str:
    """Clicks at screen pixel x,y (button: left, right, middle). Use screenshot to find positions."""
    return result(f"click {x} {y} {button}")


@mcp.tool()
def move_mouse(x: int, y: int) -> str:
    """Moves the mouse to screen pixel x,y (for hover tooltips)."""
    return result(f"move {x} {y}")


@mcp.tool()
def press_key(key: str, modifiers: str = "") -> str:
    """Presses a key by SDL name (Escape, Return, Space, Left, F1, a, ...). modifiers: e.g. ctrl, shift+ctrl."""
    return result(f"key {key} {modifiers}".rstrip())


@mcp.tool()
def type_text(text: str) -> str:
    """Types text into the focused input field."""
    return result(f"text {text}")


@mcp.tool()
def wait_frames(frames: int = 10) -> str:
    """Lets the game render the given number of frames (for animations or dialogs to settle)."""
    return result(f"wait_frames {frames}")


@mcp.tool()
def raw_command(command: str) -> str:
    """Sends a raw agent API command line (see src/platform/agent_api.c) and returns the JSON answer."""
    return result(command)


if __name__ == "__main__":
    mcp.run()
