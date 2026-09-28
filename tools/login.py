#!/usr/bin/env python3
"""Sign in through Spotify OAuth, or import reusable stored credentials.

Requires librespot for OAuth. Tokens stay in memory and private temporary files.
No credentials are printed. This helper never starts audible playback.
"""
import argparse
import base64
import hashlib
import http.server
import json
import os
import secrets
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.parse

CLIENT_ID = "65b708073fc0480ea92a077233ca87bd"
REDIRECT = "http://127.0.0.1:5588/login"
SCOPES = ("streaming user-read-private user-read-email user-read-playback-state "
          "user-modify-playback-state playlist-read-private playlist-read-collaborative "
          "user-library-read")
HERE = os.path.dirname(os.path.abspath(__file__))


def default_out():
    root = os.environ.get("PPSSPP_ROOT") or os.path.join(os.path.dirname(HERE), "build", "ppsspp")
    return os.path.join(root, "memstick", "PSP", "GAME", "spotiPSP", "authBlob.json")


def wait_for_code(url, state):
    got = {}

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            q = urllib.parse.parse_qs(urllib.parse.urlparse(self.path).query)
            got.update({k: v[0] for k, v in q.items()})
            self.send_response(200)
            self.end_headers()
            self.wfile.write(b"spotiPSP login received, you can close this tab")

        def log_message(self, *args):
            pass

    print("Open this URL and log in to Spotify:\n\n" + url + "\n", flush=True)
    pasted = os.path.join(os.path.dirname(HERE), ".auth", "redirect.txt")
    os.makedirs(os.path.dirname(pasted), exist_ok=True)
    srv = http.server.HTTPServer(("127.0.0.1", 5588), Handler)
    srv.timeout = 1
    deadline = time.time() + 3600
    while "code" not in got and "error" not in got and time.time() < deadline:
        srv.handle_request()
        if os.path.exists(pasted):
            q = urllib.parse.parse_qs(urllib.parse.urlparse(open(pasted).read().strip()).query)
            got.update({k: v[0] for k, v in q.items()})
            os.remove(pasted)
    srv.server_close()
    if "code" not in got or got.get("state") != state:
        sys.exit("login failed: %s" % got.get("error", "no code or state mismatch"))
    return got["code"]


def exchange(code, verifier):
    # curl, not urllib: some Python builds on Windows ship without a CA bundle.
    # The body goes through stdin so the code never shows on a command line.
    body = urllib.parse.urlencode({
        "grant_type": "authorization_code", "code": code, "redirect_uri": REDIRECT,
        "client_id": CLIENT_ID, "code_verifier": verifier})
    r = subprocess.run(["curl", "-s", "--data-binary", "@-",
                        "-H", "Content-Type: application/x-www-form-urlencoded",
                        "https://accounts.spotify.com/api/token"],
                       input=body.encode(), capture_output=True)
    resp = json.loads(r.stdout or b"{}")
    if "access_token" not in resp:
        sys.exit("token exchange failed: %s %s" % (resp.get("error"), resp.get("error_description")))
    return resp["access_token"]


def stored_credentials(token, librespot):
    cache = tempfile.mkdtemp(prefix="spotipsp-login-")
    cred = os.path.join(cache, "credentials.json")
    env = dict(os.environ, LIBRESPOT_ACCESS_TOKEN=token)
    p = subprocess.Popen([librespot, "--cache", cache, "--disable-audio-cache", "--backend", "pipe",
                          "--disable-discovery", "--name", "spotipsp-login"],
                         env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                         creationflags=subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0)
    try:
        for _ in range(60):
            if os.path.exists(cred) and os.path.getsize(cred) > 0 or p.poll() is not None:
                break
            time.sleep(1)
        time.sleep(1)   # let librespot finish writing the file
    finally:
        p.kill()
        p.wait()
    if not os.path.exists(cred):
        shutil.rmtree(cache, ignore_errors=True)
        sys.exit("librespot wrote no credentials")
    c = json.load(open(cred))
    shutil.rmtree(cache, ignore_errors=True)
    return c


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", default=default_out(), help="Destination authBlob.json")
    ap.add_argument("--import", dest="source", help="Existing cspot or librespot credential file")
    args = ap.parse_args()
    if args.source:
        with open(args.source, encoding="utf-8-sig") as f:
            c = json.load(f)
        blob = {"authData": c.get("authData", c.get("auth_data")),
                "authType": c.get("authType", c.get("auth_type")), "username": c.get("username")}
        if not isinstance(blob["authData"], str) or not blob["authData"] or not isinstance(blob["username"], str) or not isinstance(blob["authType"], int):
            sys.exit("Unsupported credential file")
        base64.b64decode(blob["authData"], validate=True)
    else:
        librespot = os.environ.get("LIBRESPOT") or shutil.which("librespot")
        if not librespot:
            sys.exit("librespot not found: cargo install librespot, or set LIBRESPOT")
        verifier = base64.urlsafe_b64encode(secrets.token_bytes(64)).rstrip(b"=").decode()
        challenge = base64.urlsafe_b64encode(hashlib.sha256(verifier.encode()).digest()).rstrip(b"=").decode()
        state = secrets.token_urlsafe(16)
        url = "https://accounts.spotify.com/authorize?" + urllib.parse.urlencode({
            "client_id": CLIENT_ID, "response_type": "code", "redirect_uri": REDIRECT,
            "code_challenge_method": "S256", "code_challenge": challenge,
            "state": state, "scope": SCOPES})
        token = exchange(wait_for_code(url, state), verifier)
        c = stored_credentials(token, librespot)
        blob = {"authData": c["auth_data"], "authType": c["auth_type"], "username": c["username"]}
    destination = os.path.abspath(args.out)
    os.makedirs(os.path.dirname(destination), exist_ok=True)
    temporary = destination + ".tmp"
    with open(temporary, "w", encoding="utf-8") as f:
        json.dump(blob, f)
    os.replace(temporary, destination)
    if os.name != "nt":
        os.chmod(destination, 0o600)
    print("Stored credentials written to " + destination)

if __name__ == "__main__":
    main()
