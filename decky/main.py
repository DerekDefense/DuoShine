"""The part of the panel that runs beside Decky. It only calls the `duoshine` command, as the owner would, with no rights of its own."""
import asyncio
import json
import os
import pathlib

import decky

COMMAND = pathlib.Path(decky.DECKY_USER_HOME) / ".local/share/duoshine/bin/duoshine"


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


class Plugin:
    async def state(self) -> dict:
        if not COMMAND.exists():
            return {"installed": False}
        try:
            status = json.loads(await duoshine("status") or "{}")
        except ValueError:
            status = {}
        config = pathlib.Path(decky.DECKY_USER_HOME) / ".config/duoshine"
        return {"installed": True, "running": status.get("running", True) and "error" not in status, "address": await duoshine("address"),
                "games": not (config / "no-games").exists(), "streams": status.get("streams", []), "pyrowave": status.get("pyrowave", False), "version": status.get("version", ""), "screen": await duoshine("screen", "state")}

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

    async def own_screen(self, on: bool) -> str:
        """What went wrong, or nothing. The first time, DuoShine's own Gamescope is fetched, which can take a while."""
        answer = await duoshine("screen", "on" if on else "off", patience=300)
        return answer.splitlines()[-1] if answer else ""
