#!/usr/bin/env python3
"""Asks the network for gaming PCs, as a Moonlight client does, and expects steamos/duoshine-announce to answer.
Then, with a stand-in for its socket, that it pauses when reading keeps failing or packets keep coming."""
import importlib.machinery, importlib.util, pathlib, select, signal, socket, struct, subprocess, sys, tempfile, time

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

loader = importlib.machinery.SourceFileLoader("announce", str(here / "steamos/duoshine-announce"))
announce = importlib.util.module_from_spec(importlib.util.spec_from_loader("announce", loader))
sys.dont_write_bytecode = True
loader.exec_module(announce)

class Enough(BaseException): pass

def reads_in_two_seconds(read):
    """How often serve() reads from a socket that always has something, when reading it does `read`."""
    count, until = 0, time.monotonic() + 2
    class StandIn:
        def __init__(self, *_): pass
        def setsockopt(self, *_): pass
        def bind(self, *_): pass
        def setblocking(self, *_): pass
        def recvmsg(self, *_):
            nonlocal count
            if time.monotonic() > until: raise Enough
            count += 1
            return read()
    announce.socket.socket, announce.select.select, announce.networks = StandIn, lambda r, w, x, t: (r, [], []), dict
    try: announce.serve(announce.Announcer("pc", b"machine", 47989))
    except Enough: return count

def failure(): raise OSError("the network is down")

signal_was, socket_was, select_was = signal.signal, socket.socket, select.select
signal.signal = lambda *_: None
failing = reads_in_two_seconds(failure)
flooded = reads_in_two_seconds(lambda: (bytes(12), [], 0, ("192.0.2.1", 5353)))
signal.signal, socket.socket, select.select = signal_was, socket_was, select_was
for what, count, most in ("a socket that keeps failing", failing, 20), ("packets without end", flooded, 4500):
    if count > most: sys.exit(f"BAD  {what}: read {count} times in two seconds")
    print(f"ok   {what}: read {count} times in two seconds")

pace = announce.Pace()
waits = [pace.failed() for _ in range(10)]
if waits[0] > 0.01 or waits[-1] != 1 or pace.heard(5) != 0 or pace.failed() > 0.01: sys.exit(f"BAD  the pauses after errors: {waits}")
if any(pace.heard(100 + i / 1000) for i in range(pace.PACKETS)): sys.exit("BAD  an ordinary number of packets was held up")
print("ok   the pause grows with errors, is over after a success, and ordinary traffic has none")
