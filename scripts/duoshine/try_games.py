#!/usr/bin/env python3
"""Does duoshine-games find the pictures of every game, in each layout that Steam's folder has had?   try_games.py"""
import json, pathlib, struct, subprocess, sys, tempfile

tool = pathlib.Path(__file__).resolve().parents[2] / "steamos/duoshine-games"
work = pathlib.Path(tempfile.mkdtemp()); root = work / "home/.local/share/Steam"
cache, grid, long = root / "appcache/librarycache", root / "userdata/1234/config/grid", "a" * 40

def art(path, width, height):
    """The beginning of a picture. Nothing more of it is read."""
    path.parent.mkdir(parents=True, exist_ok=True)
    png = b"\x89PNG\r\n\x1a\n" + struct.pack(">I4sII", 13, b"IHDR", width, height)
    jpeg = b"\xff\xd8\xff\xe0" + struct.pack(">H", 16) + bytes(14) + b"\xff\xc2" + struct.pack(">HBHH", 17, 8, height, width) + bytes(12)
    path.write_bytes((png if path.suffix == ".png" else jpeg) + bytes(32))

def game(number, name, *pictures):
    manifest = root / f"steamapps/appmanifest_{number}.acf"; manifest.parent.mkdir(parents=True, exist_ok=True)
    manifest.write_text(f'"AppState"\n{{\n\t"appid"\t\t"{number}"\n\t"name"\t\t"{name}"\n\t"LastPlayed"\t\t"{1000 - number}"\n}}')
    for path, width, height in pictures: art(path, width, height)

cover, wide = (600, 900), (1920, 620)
game(1, "Oldest", (cache / "1_library_600x900.jpg", *cover), (cache / "1_library_hero.jpg", *wide))
game(2, "Folder", (cache / "2/library_600x900.jpg", 300, 450), (cache / "2/library_hero.jpg", *wide), (cache / "2/library_hero_blur.jpg", *wide))
game(3, "Newer", (cache / f"3/{long}/library_capsule.jpg", *cover), (cache / f"3/{long}/library_hero.jpg", 3840, 1240))
game(4, "Other names", (cache / f"4/{long}/tall.jpg", *cover), (cache / f"4/{long}/wide.jpg", *wide), (cache / f"4/{long}/header.jpg", 460, 215), (cache / "4/logo.png", 640, 360))
game(5, "The player's own", (cache / "5/library_600x900.jpg", *cover), (grid / "5p.png", *cover), (grid / "5_hero.png", *wide))
game(6, "Only a logo", (cache / "6/logo.png", 640, 360))
(cache / "7").mkdir(); (cache / "7/half.jpg").write_bytes(b"\xff\xd8\xff"); (cache / "7/empty.png").touch(); game(7, "Broken")
expected = {"Oldest": ("1_library_600x900.jpg", "1_library_hero.jpg"), "Folder": ("library_600x900.jpg", "library_hero.jpg"), "Newer": ("library_capsule.jpg", "library_hero.jpg"),
            "Other names": ("tall.jpg", "wide.jpg"), "The player's own": ("5p.png", "5_hero.png"), "Only a logo": ("", ""), "Broken": ("", "")}

print(subprocess.run([sys.executable, tool, work / "config", work / "home"], check=True, capture_output=True, text=True).stdout.strip())
found = {a["name"]: tuple(pathlib.Path(a.get(k, "")).name for k in ("image-path", "background-path")) for a in json.loads((work / "config/sunshine/apps.json").read_text())["apps"][1:]}
wrong = [name for name in expected if found.get(name) != expected[name]]
for name in expected: print("WRONG" if name in wrong else "ok   ", name, found.get(name))
sys.exit(bool(wrong) or list(found) != list(expected))
