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
    """All building type ids with their names, for use with build."""
    return result("building_types")


@mcp.tool()
def empire() -> str:
    """Cities of the empire map: type (1 ours, 2 trade, 4 distant foreign), open route, position, and what they
    sell and buy as resource id -> [yearly limit, traded this year]. Also the size of the map."""
    return result("empire")


@mcp.tool()
def build(type_id: int, x: int, y: int, x2: int | None = None, y2: int | None = None) -> str:
    """Places a building like the player would: x,y is the start tile, x2,y2 the end tile for roads, walls,
    aqueducts, housing areas, clearing land. Reports cost, money spent, the building at x,y and warnings."""
    x2 = x if x2 is None else x2
    y2 = y if y2 is None else y2
    return result(f"build {type_id} {x} {y} {x2} {y2}")


@mcp.tool()
def advance_days(days: int = 1) -> str:
    """Runs the simulation for the given number of days as fast as possible (a month has 16 days).
    Stops early when a window opens (e.g. a message): "ticks" in the answer says how many ran; close the
    window with press_key("escape") and continue."""
    return result(f"days {days}")


@mcp.tool()
def set_config(key: str, value: int | None = None) -> str:
    """Reads or sets an augustus.ini option for the running game only (not saved to the file), e.g.
    gameplay_change_warehouses_dont_accept. Returns the current and the default value."""
    return result(f"config {key}" if value is None else f"config {key} {value}")


@mcp.tool()
def advance_ticks(ticks: int = 1) -> str:
    """Runs the simulation for the given number of ticks (50 ticks = 1 day)."""
    return result(f"ticks {ticks}")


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
