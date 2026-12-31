"""The part of the panel that runs beside Decky. It only calls the `duoshine` command, as a user would, with no rights of its own."""
import asyncio
import json
import os
import pathlib
import re
import zipfile
import zlib

import decky

HOME = pathlib.Path(decky.DECKY_USER_HOME)
COMMAND = HOME / ".local/share/duoshine/bin/duoshine"
PANEL = HOME / ".local/share/duoshine/share/DuoShine-decky.zip"  # the panel that came with the installed DuoShine


async def duoshine(*words: str, patience: float = 12) -> str:
    if not COMMAND.exists():
        return ""
    environment = {**os.environ, "HOME": decky.DECKY_USER_HOME, "XDG_RUNTIME_DIR": f"/run/user/{os.getuid()}"}
    environment.pop("LD_LIBRARY_PATH", None)  # Decky brings libraries of its own, which are not for others
    process = await asyncio.create_subprocess_exec(str(COMMAND), *words, stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.DEVNULL, env=environment)
    try:
        out, _ = await asyncio.wait_for(process.communicate(), patience)
    except asyncio.TimeoutError:
        process.kill()
        return ""
    return out.decode(errors="replace").strip()


def newer_panel() -> str:
    """The number of the panel that came with DuoShine, if it is newer than this one and whole. Decky removes the old one before it looks inside."""
    def number(package: str) -> list[int]:
        return [int(part) for part in json.loads(package)["version"].split(".")]
    try:
        with zipfile.ZipFile(PANEL) as package:
            there = number(package.read("DuoShine/package.json").decode())
            if package.testzip():
                return ""
        here = number((pathlib.Path(__file__).parent / "package.json").read_text())
    except (OSError, KeyError, ValueError, EOFError, zlib.error, zipfile.BadZipFile):
        return ""
    return ".".join(map(str, there)) if there > here else ""


class Plugin:
    async def state(self) -> dict:
        if not COMMAND.exists():
            return {"installed": False}
        try:
            status = json.loads(await duoshine("status") or "{}")
        except ValueError:
            status = {}
        config = pathlib.Path(decky.DECKY_USER_HOME) / ".config/duoshine"
        wake, _, sentence = (await duoshine("wake", "state")).partition("\n")
        return {"installed": True, "running": status.get("running", True) and "error" not in status, "address": await duoshine("address"),
                "games": not (config / "no-games").exists(), "streams": status.get("streams", []), "pyrowave": status.get("pyrowave", False), "version": status.get("version", ""), "screen": await duoshine("screen", "state"), "why": await duoshine("screen", "why"),
                "wake": wake, "wakeWhy": sentence, "pictures": str(COMMAND) if (COMMAND.parent / "duoshine-pictures").exists() else ""}

    async def update(self, word: str = "state", what: str = "") -> dict:
        """What DuoShine knows about new versions, after doing what the word says: check, install, skip, seen, automatic or prereleases."""
        if word not in ("state", "check", "install", "skip", "seen", "automatic", "prereleases") or not re.fullmatch(r"(\d+\.\d+\.\d+(-beta\.\d+)?|on|off)?", what):
            return {}
        try:
            answer = json.loads(await duoshine("update", word, *([what] if what else [])) or "{}")
        except ValueError:
            return {}
        return {} if "error" in answer or "version" not in answer else {**answer, "panel": newer_panel(), "panelFile": str(PANEL)}

    async def waiting(self) -> list:
        """Who is asking to be let in: id, name and address."""
        try:
            return json.loads(await duoshine("waiting") or "[]")
        except ValueError:
            return []

    async def pair(self, pin: str, device: str) -> str:
        """What became of it, in a sentence."""
        if len(pin) != 4 or not pin.isdigit() or not device:
            return "Nobody was let in."
        answer = await duoshine("pair", pin, device)
        return answer.splitlines()[-1] if answer else "DuoShine doesn't answer."

    async def run(self, on: bool) -> None:
        await duoshine("start" if on else "stop")

    async def restart(self) -> None:
        await duoshine("restart")

    async def show_games(self, on: bool) -> None:
        await duoshine("games", "on" if on else "off")

    async def let_wake(self, on: bool) -> None:
        await duoshine("wake", "on" if on else "off", patience=30)

    async def report(self) -> str:
        """Writes everything that says what went wrong into a file, and says where it is."""
        answer = await duoshine("report", patience=60)
        return answer.splitlines()[-1] if answer else "That didn't work."

    async def own_screen(self, on: bool) -> str:
        """What went wrong, or nothing. It can wait a minute for Steam to settle. Meanwhile screen_wait says how long, and cancel_screen ends it."""
        answer = await duoshine("screen", "on" if on else "off", patience=300)
        return answer.splitlines()[-1] if answer else ""

    async def screen_wait(self) -> int:
        """In how many seconds Gaming Mode restarts, while that can still be taken back. Otherwise 0."""
        word, _, seconds = (await duoshine("screen", "state")).partition(" ")
        return int(seconds) if word == "waiting" and seconds.isdigit() else 0

    async def cancel_screen(self) -> None:
        await duoshine("screen", "cancel")
