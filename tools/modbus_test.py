#!/usr/bin/env python3
"""Thermia register emulator test (pymodbus 3.8)."""
import argparse
import csv
from pathlib import Path
import socket
import sys
import time
from pymodbus.client import ModbusTcpClient

def load_map():
    result = {}
    with (Path(__file__).resolve().parents[1] / "docs/register_map.csv").open(newline="") as f:
        for row in csv.DictReader(f):
            if row["known_poll"] == "yes":
                addr = int(row["address"], 16)
                raw = int(row["sim_default"]) & 0xffff
                if addr in result and result[addr][0] != raw:
                    raise ValueError("Conflicting defaults")
                result.setdefault(addr, (raw, row["name"]))
    if len(result) != 94:
        raise ValueError("Expected 94 registers")
    return result

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--host", required=True)
    p.add_argument("--port", type=int, default=502)
    p.add_argument("--timeout", type=float, default=3)
    p.add_argument("--defaults", action="store_true", help="Require boot defaults (before writes)")
    p.add_argument("command", choices=["ping", "read", "test", "live"])
    a = p.parse_args()
    if a.command == "ping":
        start = time.monotonic()
        with socket.create_connection((a.host, a.port), a.timeout):
            print(f"TCP OK: {(time.monotonic()-start)*1000:.1f} ms")
        return 0
    expected = load_map()
    c = ModbusTcpClient(a.host, port=a.port, timeout=a.timeout)
    def check(r):
        if r.isError():
            raise RuntimeError(str(r))
        return r
    def read(addr, count=1, input_table=False):
        fn = c.read_input_registers if input_table else c.read_holding_registers
        return check(fn(addr, count=count, slave=1)).registers
    def equal(actual, wanted):
        if actual != wanted:
            raise RuntimeError(f"Mismatch: {actual} != {wanted}")
    def illegal(r):
        if not r.isError() or getattr(r, "exception_code", None) != 2:
            raise RuntimeError(f"Expected illegal address: {r}")
    try:
        if not c.connect():
            raise RuntimeError("Connection failed")
        if a.command == "live":
            available = 0
            for addr, (_, name) in sorted(expected.items()):
                r = c.read_input_registers(addr, count=1, slave=1)
                if r.isError():
                    if getattr(r, "exception_code", None) != 4:
                        raise RuntimeError(str(r))
                    print(f"0x{addr:02X} {name:32} unavailable")
                    continue
                raw = r.registers[0]
                print(f"0x{addr:02X} {name:32} 0x{raw:04X} unsigned={raw} signed={raw if raw < 32768 else raw-65536}")
                available += 1
            r = c.write_register(5, 123, slave=1)
            if not r.isError() or getattr(r, "exception_code", None) != 1:
                raise RuntimeError("Expected read-only I2C mode")
            print(f"Live scan: {available}/94 available; FC06 rejected")
            return 0 if available == 94 else 2
        for addr, (default, name) in sorted(expected.items()):
            raw = read(addr)[0]
            equal(read(addr, input_table=True), [raw])
            if a.defaults:
                equal(raw, default)
            signed = raw if raw < 32768 else raw - 65536
            print(f"0x{addr:02X} {name:32} 0x{raw:04X} unsigned={raw:5} signed={signed:6}")
        if a.command == "test":
            for addr in range(128):
                if addr not in expected:
                    illegal(c.read_holding_registers(addr, count=1, slave=1))
                    illegal(c.read_input_registers(addr, count=1, slave=1))
                    illegal(c.write_register(addr, 123, slave=1))
            illegal(c.read_holding_registers(128, count=1, slave=1))
            old = read(5, 3)
            edge = read(0x54)
            try:
                check(c.write_register(5, 0xfff8, slave=1))
                equal(read(5), [0xfff8])
                equal(read(5, input_table=True), [0xfff8])
                check(c.write_registers(5, [11, 22, 33], slave=1))
                equal(read(5, 3), [11, 22, 33])
                equal(read(5, 3, True), [11, 22, 33])
                illegal(c.write_registers(0x54, [123, 456], slave=1))
                equal(read(0x54), edge)
                illegal(c.read_holding_registers(0x54, count=2, slave=1))
            finally:
                check(c.write_registers(5, old, slave=1))
                equal(read(5, 3), old)
            print("Modbus test OK: 94 registers, FC03/04/06/16, gaps and atomic rejection")
        return 0
    finally:
        c.close()

if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(f"FAILED: {exc}", file=sys.stderr)
        sys.exit(1)
