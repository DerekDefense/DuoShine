#!/usr/bin/env python3
"""Who talked to the pretend gaming PC, and whom did it talk to? Reads what record_traffic.sh recorded.   read_traffic.py FOLDER

Ends with 1 if anything went elsewhere than to the device, the PC itself, the search on the local network and, once a day,
GitHub's list of DuoShine's versions, or if the recording can't be relied on.
"""
import collections
import os
import pathlib
import re
import sys

folder = pathlib.Path(sys.argv[1])
PROOF = "a web page, to prove the recorder"
who = {address: name for name, address in (line.split() for line in (folder / "addresses").read_text().splitlines())}
me = next(a for a, n in who.items() if n == "pc")


def lines(name: str) -> list[str]:
    return (folder / name).read_text(errors="replace").splitlines()


parts = [(float(t), name) for t, name in (line.split("\t", 1) for line in lines("parts"))]


def part(time: float) -> str:
    return next((name for begins, name in reversed(parts) if time >= begins), "before")


# Which program had which port open, looked at three times a second
owners = {}
for line in lines("owners.log"):
    m = re.match(r"(\w+) (\S+):(\d+) (\S+) users:\(\(\"([^\"]+)\"", line)
    if m:
        owners[(m[1], int(m[3]))] = m[5]

HEAD = re.compile(r"^(\d+\.\d+)\s+(\S+)\s+(In|Out|M|B|P)\s+(IP6?|ARP),? (.*)$")


def end(text: str) -> tuple[str, int]:
    address, _, port = text.rpartition(".")
    return (address, int(port)) if port.isdigit() and (address.count(".") == 3 or ":" in address) else (text, 0)


# Which addresses belong to the list of versions, as the name server said when it was asked
VERSIONS, GITHUB = "api.github.com", "GitHub, to see if there is a new version"
questions, github = {}, set()
for line in lines("packets"):
    if m := re.search(r": (\d+)\+?[^ ]* .*?\bA{1,4}\? (\S+?)\.? ", line):
        questions[m[1]] = m[2]
    elif (m := re.search(r": (\d+)[*|$-]* \d+/\d+/\d+ (.*)$", line)) and questions.get(m[1]) == VERSIONS:
        github |= set(re.findall(r"\bA{1,4} ([0-9a-f:.]+)", m[2]))


def place(address: str) -> str:
    if address in github:
        return GITHUB
    if address in ("127.0.0.1", "::1", me) or address.startswith("127."):
        return "itself"
    if address in who:
        return "the " + who[address]
    if re.match(r"(22[4-9]|23\d)\.|255\.255\.255\.255$|ff0", address):
        return "the search on the local network"
    return address


def amount(n: int) -> str:
    return f"{n / 1e6:.1f} MB" if n >= 1e6 else f"{n / 1e3:.1f} kB" if n >= 1000 else f"{n} B"


USES = {47984: "games, start, stop, changes, encrypted", 47989: "says what it is, and pairs", 47990: "settings page and the `duoshine` command", 48010: "agrees on picture and sound", 47998: "picture", 47999: "control and controller",
        48000: "sound", 443: "the list of versions, encrypted", 5353: "says that a gaming PC is here", 53: "asks for an address"}
NAMES = "the network's name server"
HEARD = "heard by everyone on the network, not answered"
raw = collections.defaultdict(list)
flows, asked, total, unread, seen_proof = {}, collections.Counter(), 0, collections.Counter(), 0
for line in lines("packets"):
    m = HEAD.match(line)
    ends = m and m[4] != "ARP" and re.match(r"(\S+) > (\S+): (.*)$", m[5])
    if not ends:
        unread["who has this address on the local network (ARP)" if m and m[4] == "ARP" else line[18:80]] += 1
        continue
    total += 1
    (source, sport), (target, dport), what, now = end(ends[1]), end(ends[2]), ends[3], part(float(m[1]))
    out = m[3] == "Out"
    if m[2] == "lo" and out:
        continue  # what the PC says to itself is only counted as it comes in
    remote, port, local = (target, dport, sport) if out else (source, sport, dport)
    proto = "tcp" if what.startswith("Flags") else "udp" if dport else re.sub(r"^HBH ", "", what).split(" ")[0].strip(",")
    size = re.search(r"length (\d+)", what) or re.search(r"\((\d+)\)$", what)
    service = local if local in USES else port if port in USES else local
    program = owners.get((proto, local)) or owners.get((proto, service)) or "?"
    if now == PROOF and place(remote) not in ("the device", "the search on the local network"):
        seen_proof += out and remote != me and not remote.startswith("127.")
        continue
    for kind, name in re.findall(r"\b([A-Z]{1,6})(?: \(Q[MU]\))?\? (\S+?)\.? ", what + " "):
        asked[(name, kind, place(remote))] += 1
    # An announcement to everyone on the network that merely came in is no conversation. Anything sent, or meant for this PC, is.
    where = NAMES if port == 53 and place(remote) not in ("itself", "the device") else HEARD if not out and place(remote) not in ("itself", "the device") and place(target) == "the search on the local network" else place(remote)
    if len(raw[where]) < 6:
        raw[where].append(line[:200])
    f = flows.setdefault((where, proto, service, program), dict(out=0, back=0, parts=[]))
    f["out" if out else "back"] += int(size[1]) if size else 0
    if now not in f["parts"]:
        f["parts"].append(now)

problems = [f"{program} on the PC reached {where}, {proto} port {port}, during: {', '.join(f['parts'])}" for (where, proto, port, program), f in flows.items() if where not in ("itself", "the device", "the search on the local network", NAMES, HEARD) and not (where == GITHUB and program in ("sunshine", "duoshine::updat", "?"))]
problems += [f"{name} was looked up, {n} times" for (name, _, where), n in asked.items() if where != "the search on the local network" and name != VERSIONS]
looks = sum(f["out"] + f["back"] for (where, *_), f in flows.items() if where == GITHUB)
if not looks:
    problems.append("DuoShine's daily look for a new version isn't in the recording.")
elif looks > 1_000_000:
    problems.append(f"Looking for a new version took {amount(looks)}.")
if not seen_proof:
    problems.append("The web page opened on purpose isn't in the recording, so the recording can't be relied on.")
if not any(where == "the device" and port == 47998 for where, _, port, _ in flows):
    problems.append("No game picture was recorded.")
dropped = re.search(r"(\d+) packets dropped by kernel", "\n".join(lines("tcpdump.log")))
if not dropped or int(dropped[1]):
    problems.append(f"The recorder missed {dropped[1] if dropped else 'an unknown number of'} packets.")

text = ["## DuoShine in Gaming Mode: whom did it talk to?", "",
        "**Only the device, itself, the search on the local network, and GitHub once, to see if there is a new version.**" if not problems else "**This recording doesn't pass:**\n\n" + "\n".join(f"- {p}" for p in problems), "",
        f"Everything the pretend gaming PC sent and received was recorded for {(parts[-1][0] - parts[0][0]) / 60:.0f} minutes, {total:,} packets.", "",
        "| With whom | For what | Port on the PC | Program | Sent | Received | When |", "| --- | --- | --- | --- | --- | --- | --- |"]
for (where, proto, port, program), f in sorted(flows.items(), key=lambda x: (x[0][0] != "the device", x[0][0] == "itself", x[0][0], x[0][2])):
    text.append(f"| {where} | {USES.get(port, '')} | {proto.upper()} {port or ''} | {program} | {amount(f['out'])} | {amount(f['back'])} | {', '.join(f['parts'])} |")
text += ["", f"The recorder works: a web page opened on purpose at the end is in it ({seen_proof} packets sent)." if seen_proof else "", f"Packets the recorder missed: {dropped[1] if dropped else '?'}."]
print("\n".join(text))
(folder / "summary.md").write_text("\n".join(text) + "\n")
if os.environ.get("GITHUB_STEP_SUMMARY"):
    with open(os.environ["GITHUB_STEP_SUMMARY"], "a") as summary:
        summary.write("\n".join(text) + "\n")
print("\n--- the first packets of each, except the device's")
for where, some in raw.items():
    if where not in ("the device", "itself"):
        print(where, *some, sep="\n    ")
print("\n--- names asked for")
for (name, kind, where), n in asked.most_common(40):
    print(f"{n:5}  {kind:5} {name}  to {where}")
print("\n--- neither IPv4 nor IPv6")
for what, n in unread.most_common(10):
    print(f"{n:5}  {what}")
sys.exit(1 if problems else 0)
