#!/usr/bin/env python3
"""Writes font.bin, the letters for the test pictures, from DejaVu Sans. Only needed again for other letters.   make_font.py DejaVuSans.ttf"""
import pathlib, struct, sys
from PIL import Image, ImageDraw, ImageFont

LETTERS = "".join(map(chr, range(32, 127))) + "×◀▶▲▼’–"
SIZE = 56
font = ImageFont.truetype(sys.argv[1], SIZE)
up, down = font.getmetrics()
height = up + down
out = struct.pack("<4sHHH", b"DUOF", len(LETTERS), height, SIZE)
pixels = b""
for letter in LETTERS:
    width = max(1, round(font.getlength(letter)))
    image = Image.new("L", (width, height))
    ImageDraw.Draw(image).text((0, 0), letter, fill=255, font=font)
    out += struct.pack("<IH", ord(letter), width)
    pixels += image.tobytes()
pathlib.Path(__file__).with_name("font.bin").write_bytes(out + pixels)
