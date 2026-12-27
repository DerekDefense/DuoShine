#!/usr/bin/env python3
"""A pretend GitHub for one release of DuoShine, signed with a key made for the occasion.   pretend_github.py FOLDER VERSION FILE...

DuoShine isn't told. The names lead here through the hosts file, and the system trusts FOLDER/web.pem, which the caller has to arrange.
FOLDER/key.pub is the key that DuoShine has to know instead of the real one. FOLDER/ready is there as soon as it answers.
Needs openssl and ssh-keygen, and the right to use port 443."""
import hashlib
import http.server
import json
import pathlib
import shutil
import ssl
import subprocess
import sys
import urllib.parse

here, version, files = pathlib.Path(sys.argv[1]).resolve(), sys.argv[2], [pathlib.Path(f) for f in sys.argv[3:]]
release = here / "release"
release.mkdir(parents=True)
for file in files:
    shutil.copy(file, release)


def run(*words: object) -> None:
    subprocess.run([str(w) for w in words], check=True, stdin=subprocess.DEVNULL, cwd=here)


HOSTS = ["api.github.com", "github.com", "release-assets.githubusercontent.com"]
(here / "web.cnf").write_text(f"[req]\ndistinguished_name = name\nx509_extensions = more\nprompt = no\n[name]\nCN = Pretend GitHub\n[more]\nbasicConstraints = critical, CA:true\nextendedKeyUsage = serverAuth\nsubjectAltName = {', '.join('DNS:' + h for h in HOSTS)}\n")
run("openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "30", "-keyout", "web-key.pem", "-out", "web.pem", "-config", "web.cnf")
run("ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-C", "pretend releases", "-f", "key")
sums = {f.name: hashlib.sha256(f.read_bytes()).hexdigest() for f in sorted(release.iterdir())}
(release / "checksums.txt").write_text(f"# DerekDefense/DuoShine {version}\n# made from {'0' * 40}\n" + "".join(f"{s}  {n}\n" for n, s in sums.items()), newline="\n")
run("ssh-keygen", "-q", "-Y", "sign", "-f", "key", "-n", "duo-release", "release/checksums.txt")


class Answer(http.server.BaseHTTPRequestHandler):
    def log_message(self, what: str, *more: object) -> None:
        with open(here / "log", "a") as log:
            log.write(f"{self.headers['Host']} {what % more}\n")

    def give(self, code: int, body: bytes = b"", **headers: str) -> None:
        self.send_response(code)
        for name, value in headers.items():
            self.send_header(name, value)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self) -> None:
        host, path = self.headers["Host"], urllib.parse.urlparse(self.path).path
        folder = f"/DerekDefense/DuoShine/releases/download/v{version}/"
        if host == "api.github.com" and path == "/repos/DerekDefense/DuoShine/releases":
            assets = [{"name": f.name, "size": f.stat().st_size, "browser_download_url": f"https://github.com{folder}{f.name}"} for f in release.iterdir()]
            return self.give(200, json.dumps([{"tag_name": "v" + version, "draft": False, "prerelease": "-" in version, "body": "- A pretend version\n\n**SteamOS**", "assets": assets}]).encode())
        if host == "github.com" and path == "/DerekDefense/DuoShine/releases/latest":
            return self.give(302, Location=f"https://github.com/DerekDefense/DuoShine/releases/tag/v{version}")
        if host == "github.com" and path.startswith(folder):
            return self.give(302, Location=f"https://release-assets.githubusercontent.com/{path.removeprefix(folder)}")
        file = release / path.strip("/").replace("/", "_")
        if host == "release-assets.githubusercontent.com" and file.is_file():
            return self.give(200, file.read_bytes())
        return self.give(404)

    do_HEAD = do_GET


server = http.server.ThreadingHTTPServer(("127.0.0.1", 443), Answer)
context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
context.load_cert_chain(here / "web.pem", here / "web-key.pem")
server.socket = context.wrap_socket(server.socket, server_side=True)
(here / "ready").touch()
server.serve_forever()
