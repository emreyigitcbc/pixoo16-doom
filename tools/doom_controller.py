#!/usr/bin/env python3
"""
Interactive Bluetooth LE Keyboard Controller for PixooDOOM.

Sends CMD 0x20 input bitmasks through AK1052EN048 WOTA CMD 0xE5 -> GD32F130 PA10.
Controls (Windows / POSIX terminal):
  W / S       : Move forward / backward
  A / D       : Turn left / right
  Space       : Fire shotgun
  M           : Toggle autonomous demo / manual mode
  R           : Reset level
  Q / Esc     : Quit controller
"""
import argparse
import asyncio
import msvcrt
import struct
import sys
from pathlib import Path
from typing import Optional

from bleak import BleakClient, BleakScanner

ISSC_WRITE_UUID = "49535343-8841-43f4-a8d4-ecbe34729bb3"
ISSC_NOTIFY_UUID = "49535343-1e4d-4bd9-ba61-23c647249616"
CMD_LED_UART_TX = 0xE5

BTN_FWD = 1 << 0
BTN_BACK = 1 << 1
BTN_LEFT = 1 << 2
BTN_RIGHT = 1 << 3
BTN_FIRE = 1 << 4
BTN_DEMO = 1 << 5
BTN_RESET = 1 << 6


def build_ble_frame(cmd: int, payload: bytes) -> bytes:
    inner = bytes([0x00, cmd]) + payload
    header = struct.pack("<H", len(inner) + 2)
    crc = (sum(header) + sum(inner)) & 0xFFFF
    return b"\xfe\xef\xaa\x55" + header + inner + struct.pack("<H", crc)


def build_doom_input_packet(mask: int) -> bytes:
    gd32_pkt = b"\xaa" + struct.pack("<HBB", 1, 0x20, mask & 0xFF) + b"\xbb"
    wota_payload = struct.pack("<H", len(gd32_pkt)) + gd32_pkt
    return build_ble_frame(CMD_LED_UART_TX, wota_payload)


async def find_pixoo(explicit: Optional[str]) -> str:
    if explicit:
        return explicit
    print("Scanning for Pixoo BLE device...")
    for d in await BleakScanner.discover(timeout=6.0):
        name = (d.name or "").lower()
        if any(k in name for k in ("pixoo", "pixo", "divoom")):
            print(f"Found: {d.name} ({d.address})")
            return d.address
    raise RuntimeError("No Pixoo BLE device found. Pass --address XX:XX:XX:XX:XX:XX.")


async def run(address: Optional[str]) -> None:
    addr = await find_pixoo(address)
    async with BleakClient(addr, timeout=15.0) as client:
        # Subscribe to ISSC notify so AK1052's BLE WOTA replies drain cleanly
        await client.start_notify(ISSC_NOTIFY_UUID, lambda _s, _d: None)
        print("Connected! Controls: W/S=Move  A/D=Turn  Space=Fire  M=Demo  R=Reset  Q=Quit")
        try:
            while True:
                mask = 0
                while msvcrt.kbhit():
                    ch = msvcrt.getch().lower()
                    if ch in (b"q", b"\x1b"):
                        return
                    if ch == b"w":
                        mask |= BTN_FWD
                    elif ch == b"s":
                        mask |= BTN_BACK
                    elif ch == b"a":
                        mask |= BTN_LEFT
                    elif ch == b"d":
                        mask |= BTN_RIGHT
                    elif ch == b" ":
                        mask |= BTN_FIRE
                    elif ch == b"m":
                        mask |= BTN_DEMO
                    elif ch == b"r":
                        mask |= BTN_RESET
                if mask:
                    await client.write_gatt_char(
                        ISSC_WRITE_UUID, build_doom_input_packet(mask), response=False
                    )
                await asyncio.sleep(0.05)
        finally:
            try:
                await client.stop_notify(ISSC_NOTIFY_UUID)
            except Exception:
                pass


def main() -> int:
    ap = argparse.ArgumentParser(description="PixooDOOM BLE Keyboard Controller")
    ap.add_argument("-a", "--address", help="BLE MAC address (auto-discovers if omitted)")
    args = ap.parse_args()
    asyncio.run(run(args.address))
    return 0


if __name__ == "__main__":
    sys.exit(main())
