#!/usr/bin/env python3
"""Wait for the hydrometer (GravityMon) to open its settings mode, then set
its second HTTP target (http-push2) to the controller - and nothing else.

    python scripts/hydrometer_set_push2.py

What it does, in order:
 1. Every 15 s: is http://HYDRO/api/config answering?
 2. When it answers: save a full copy of the settings, plus the settings page
    code, to local/hydrometer-backups/ (gitignored - it holds passwords and
    tokens, never commit it).
 3. Check, FROM THE LIVE PAGE CODE, how the page saves push settings. Expected
    (GravityMon 1.3): a form POST to /api/config/push with fields "id" and
    "http-push2". The device only changes fields that are sent, so sending
    just id + http-push2 leaves everything else (http-push = ckbrew) alone.
    If the live page does not match this exactly -> ABORT, write nothing.
 4. Send it, read /api/config again, and compare with the backup: http-push2
    must be the new value and every other setting unchanged (live readings
    like angle/gravity/battery are allowed to differ).
"""
import gzip
import json
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

HYDRO = sys.argv[1] if len(sys.argv) > 1 else "http://192.168.1.138"
TARGET = "http://192.168.1.110/ispindel"
POLL_S = 15
# Live readings that /api/config also returns - allowed to change.
LIVE_KEYS = {"angle", "gravity", "battery", "runtime-average"}

ROOT = Path(__file__).resolve().parent.parent
BACKUPS = Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / "local" / "hydrometer-backups"


def log(msg):
    print(time.strftime("%H:%M:%S"), msg, flush=True)


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *a, **k):
        return None


opener = urllib.request.build_opener(NoRedirect)


def get(path, timeout=5):
    """Return (status, headers, body bytes, decompressed if gzip)."""
    try:
        r = opener.open(HYDRO + path, timeout=timeout)
        status, headers, body = r.status, r.headers, r.read()
    except urllib.error.HTTPError as e:
        status, headers, body = e.code, e.headers, e.read()
    if headers.get("Content-Encoding", "").lower() == "gzip" or body[:2] == b"\x1f\x8b":
        body = gzip.decompress(body)
    return status, headers, body


def get_config():
    status, _, body = get("/api/config")
    if status != 200:
        raise RuntimeError(f"/api/config returned {status}")
    return body, json.loads(body)


def main():
    log(f"watching {HYDRO}/api/config every {POLL_S} s")
    while True:
        try:
            raw, cfg = get_config()
            break
        except Exception:
            time.sleep(POLL_S)

    stamp = time.strftime("%Y%m%d-%H%M%S")
    BACKUPS.mkdir(parents=True, exist_ok=True)
    (BACKUPS / f"config-{stamp}.json").write_bytes(raw)
    log(f"SETTINGS MODE OPEN - backup saved: local/hydrometer-backups/config-{stamp}.json")
    log(f"device: app-ver={cfg.get('app-ver')} build={cfg.get('app-build')} "
        f"platform={cfg.get('platform')} id={cfg.get('id')}")
    log(f"current http-push  = {cfg.get('http-push')!r}")
    log(f"current http-push2 = {cfg.get('http-push2')!r}")

    # Save the page code (what the settings page really sends).
    page_dir = BACKUPS / f"page-{stamp}"
    page_dir.mkdir(exist_ok=True)
    pages = {}
    for path in ["/", "/index.htm", "/config.htm", "/format.htm"]:
        try:
            status, _, body = get(path)
            pages[path] = (status, body)
            name = "root.htm" if path == "/" else path.strip("/")
            (page_dir / name).write_bytes(body)
            log(f"page {path}: {status}, {len(body)} bytes")
        except Exception as e:
            log(f"page {path}: failed ({e})")

    # --- Checks: abort on anything unexpected ---
    problems = []
    if not isinstance(cfg.get("id"), str) or not cfg.get("id"):
        problems.append("no 'id' in /api/config")
    for k in ("http-push", "http-push2"):
        if k not in cfg:
            problems.append(f"no '{k}' in /api/config")
    cfg_page = pages.get("/config.htm", (0, b""))[1].decode("utf-8", "replace")
    for needle in ['action="/api/config/push"', 'name="http-push2"', 'name="id"']:
        if needle not in cfg_page:
            problems.append(f"live config page has no {needle}")
    if cfg.get("http-push2") == TARGET:
        log("http-push2 is ALREADY set to the controller - nothing to do")
        return 0
    if cfg.get("http-push2"):
        problems.append(f"http-push2 already holds another value: {cfg.get('http-push2')!r}")
    if problems:
        for p in problems:
            log(f"ABORT: {p}")
        log("ABORT - nothing was written to the hydrometer")
        return 2

    # --- Write: only id (required by the device) + http-push2 ---
    form = urllib.parse.urlencode({"id": cfg["id"], "http-push2": TARGET}).encode()
    req = urllib.request.Request(HYDRO + "/api/config/push", data=form, method="POST")
    req.add_header("Content-Type", "application/x-www-form-urlencoded")
    try:
        r = opener.open(req, timeout=10)
        status, body = r.status, r.read()
    except urllib.error.HTTPError as e:
        status, body = e.code, e.read()
    log(f"POST /api/config/push -> {status} {body[:80]!r}")
    if status not in (200, 302):
        log("FAILED - device did not accept the change")
        return 3

    # --- Verify ---
    time.sleep(2)
    raw2, cfg2 = get_config()
    (BACKUPS / f"config-{stamp}-after.json").write_bytes(raw2)
    ok = cfg2.get("http-push2") == TARGET
    log(f"after: http-push2 = {cfg2.get('http-push2')!r}  -> {'OK' if ok else 'NOT SAVED'}")
    changed = []
    for k in sorted(set(cfg) | set(cfg2)):
        if k == "http-push2" or k in LIVE_KEYS:
            continue
        if cfg.get(k) != cfg2.get(k):
            changed.append(k)
            log(f"CHANGED: {k}: {cfg.get(k)!r} -> {cfg2.get(k)!r}")
    if not changed:
        log("every other setting unchanged (http-push included)")
    log("DONE OK" if ok and not changed else "DONE WITH PROBLEMS - see above")
    return 0 if ok and not changed else 4


if __name__ == "__main__":
    sys.exit(main())
