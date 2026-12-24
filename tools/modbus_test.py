#!/usr/bin/env python3
"""Modbus TCP prototype test, pymodbus 3.8."""
import argparse
import socket
import sys
import time
from pymodbus.client import ModbusTcpClient

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--host", required=True)
    p.add_argument("--port", type=int, default=502)
    p.add_argument("--timeout", type=float, default=3)
    p.add_argument("command", choices=["ping", "read", "test"])
    a = p.parse_args()
    if a.command == "ping":
        start = time.monotonic()
        with socket.create_connection((a.host, a.port), a.timeout):
            print(f"TCP OK: {(time.monotonic()-start)*1000:.1f} ms")
        return 0
    c = ModbusTcpClient(a.host, port=a.port, timeout=a.timeout)
    def check(r):
        if r.isError():
            raise RuntimeError(str(r))
        return r
    try:
        if not c.connect():
            raise RuntimeError("Connection failed")
        print("Input:", check(c.read_input_registers(0,count=3,slave=1)).registers)
        print("Holding:", check(c.read_holding_registers(0,count=3,slave=1)).registers)
        if a.command == "test":
            old = check(c.read_holding_registers(10,count=3,slave=1)).registers
            try:
                check(c.write_register(10,0x1234,slave=1))
                if check(c.read_holding_registers(10,count=1,slave=1)).registers != [0x1234]:
                    raise RuntimeError("FC06 readback mismatch")
                check(c.write_registers(10,[11,22,33],slave=1))
                if check(c.read_holding_registers(10,count=3,slave=1)).registers != [11,22,33]:
                    raise RuntimeError("FC16 readback mismatch")
                if not c.read_holding_registers(32,count=1,slave=1).isError():
                    raise RuntimeError("Expected illegal address")
            finally:
                check(c.write_registers(10,old,slave=1))
            print("Modbus test OK")
        return 0
    finally:
        c.close()

if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(f"FAILED: {exc}",file=sys.stderr)
        sys.exit(1)
