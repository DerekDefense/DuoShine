#!/usr/bin/env python3
"""Asks the network for gaming PCs, as a Moonlight client does, and expects steamos/duoshine-announce to answer."""
import pathlib, socket, struct, subprocess, sys, tempfile, time

here = pathlib.Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory() as config:
    pathlib.Path(config, "sunshine.conf").write_text("port = 47999\n")
    program = subprocess.Popen([sys.executable, here / "steamos/duoshine-announce", config, "--always"])
    try:
        question = struct.pack("!6H", 7, 0, 1, 0, 0, 0) + b"\x09_nvstream\x04_tcp\x05local\x00" + struct.pack("!HH", 12, 1)
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.settimeout(1)
            for _ in range(10):
                time.sleep(0.5)
                s.sendto(question, ("224.0.0.251", 5353))
                try: answer = s.recv(9000)
                except TimeoutError: continue
                # The place holds the port, and this one is nobody else's.
                if answer[:2] == question[:2] and struct.pack("!HHH", 0, 0, 47999) in answer: print("ok   the PC says that it is here"); break
            else: sys.exit("BAD  nobody answered")
    finally:
        program.terminate(); program.wait(5)
