#!/usr/bin/env python3
"""v0.1.0: TCP connectivity only, not a Modbus protocol test."""
import argparse
import socket
import time
import sys

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", required=True)
    parser.add_argument("--port", type=int, default=1502)
    parser.add_argument("--timeout", type=float, default=3)
    parser.add_argument("command", choices=["ping"])
    args = parser.parse_args()
    if not 1 <= args.port <= 65535 or args.timeout <= 0:
        parser.error("invalid port or timeout")
    start = time.monotonic()
    try:
        with socket.create_connection((args.host, args.port), args.timeout):
            print(f"TCP OK: {args.host}:{args.port} {(time.monotonic()-start)*1000:.1f} ms")
        return 0
    except OSError as exc:
        print(f"TCP FAILED: {exc}", file=sys.stderr)
        return 1

if __name__ == "__main__":
    sys.exit(main())
