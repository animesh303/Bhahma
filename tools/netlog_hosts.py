#!/usr/bin/env python3
"""List the hosts a Chromium NetLog contacted and check them against an allowlist.

Used by tools/idle_netcheck.ps1 (LEAN-T5, LEAN-T8, LEAN-R11).

  netlog_hosts.py <netlog.json> <allowlist.txt>

Prints every host with its request count, marked "ok" (allowlisted) or
"UNEXPECTED". Exit code 0 when every host is allowlisted, 1 otherwise.

A NetLog written by a browser that was killed may lack its closing brackets,
so the file is repaired before parsing when needed.
"""
import collections
import json
import re
import sys
import urllib.parse


def load_netlog(path):
    text = open(path, encoding="utf-8", errors="replace").read()
    try:
        return json.loads(text)
    except json.JSONDecodeError:
        # Truncated log: cut after the last complete event and close it.
        cut = text.rfind("},")
        if cut < 0:
            raise
        return json.loads(text[: cut + 1] + "]}")


def hosts_from_events(log):
    """Count hosts from URL request starts and DNS / socket connect events."""
    counts = collections.Counter()
    for event in log.get("events", []):
        params = event.get("params") or {}
        url = params.get("url")
        if isinstance(url, str) and url.startswith(("http://", "https://", "ws://", "wss://")):
            host = urllib.parse.urlsplit(url).hostname
            if host:
                counts[host] += 1
            continue
        host = params.get("host")
        if isinstance(host, str):
            # HOST_RESOLVER and socket pool events: "host" may be "name:port"
            # or a scheme-qualified group id such as "https://name:443".
            if "://" in host:
                host = urllib.parse.urlsplit(host).hostname or ""
            else:
                host = host.rsplit(":", 1)[0] if host.count(":") == 1 else host
            if host:
                counts[host] += 1
    return counts


def is_local(host):
    return host in ("localhost", "127.0.0.1", "::1", "[::1]") or host.endswith(".localhost")


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    log = load_netlog(sys.argv[1])
    patterns = [
        re.compile(line.strip())
        for line in open(sys.argv[2], encoding="utf-8")
        if line.strip() and not line.lstrip().startswith("#")
    ]
    counts = hosts_from_events(log)
    unexpected = 0
    for host, n in sorted(counts.items()):
        if is_local(host):
            continue
        ok = any(p.search(host) for p in patterns)
        unexpected += 0 if ok else 1
        print(f"{'ok        ' if ok else 'UNEXPECTED'} {n:6d}  {host}")
    if not counts:
        print("(no network hosts in the log)")
    print(f"RESULT: {len(counts)} host(s), {unexpected} unexpected")
    return 1 if unexpected else 0


if __name__ == "__main__":
    sys.exit(main())
