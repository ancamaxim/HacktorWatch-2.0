#!/usr/bin/env python3
"""
Push weather data to Hacktor Watch via BLE.

Requirements:
    pip install bleak requests

Usage:
    python push_weather.py                    # auto-detect watch, use IP geolocation
    python push_weather.py --city London
    python push_weather.py --loop 30          # push every 30 minutes
"""

import argparse
import asyncio
import requests
import sys

from bleak import BleakClient, BleakScanner

# Must match the UUIDs in weather.c
WEATHER_SVC_UUID = "00010000-4843-4b54-5752-000000000000"
WEATHER_CHR_UUID = "00010001-4843-4b54-5752-000000000000"

DEVICE_NAME = "Hacktor Watch AM"


def fetch_weather(city=None):
    """Fetch weather from wttr.in (free, no API key)."""
    url = f"https://wttr.in/{city or ''}?format=%t+%C"
    try:
        resp = requests.get(url, timeout=10, headers={"User-Agent": "curl"})
        resp.raise_for_status()
        # Response like "+22°C Sunny"
        text = resp.text.strip()
        # Parse temp and condition
        parts = text.split("°C")
        if len(parts) >= 2:
            temp = parts[0].replace("+", "").strip()
            condition = parts[1].strip()
            return f"{temp} {condition}"
        return text
    except Exception as e:
        print(f"Weather fetch failed: {e}")
        return None


async def find_watch():
    """Scan for Hacktor Watch."""
    print(f"Scanning for '{DEVICE_NAME}'...")
    devices = await BleakScanner.discover(timeout=10)
    for d in devices:
        if d.name and DEVICE_NAME in d.name:
            print(f"Found: {d.name} ({d.address})")
            return d.address
    print("Watch not found. Make sure it's powered on and advertising.")
    return None


async def push_weather(address, data):
    """Connect to watch and write weather data."""
    print(f"Connecting to {address}...")
    async with BleakClient(address) as client:
        print(f"Connected. Writing: '{data}'")
        await client.write_gatt_char(WEATHER_CHR_UUID, data.encode("utf-8"))
        print("Done!")


async def main():
    parser = argparse.ArgumentParser(description="Push weather to Hacktor Watch")
    parser.add_argument("--city", help="City name (default: auto-detect)")
    parser.add_argument("--address", help="BLE address (skip scanning)")
    parser.add_argument("--loop", type=int, help="Push every N minutes")
    parser.add_argument("--data", help="Send raw data instead of fetching weather")
    args = parser.parse_args()

    address = args.address or await find_watch()
    if not address:
        sys.exit(1)

    while True:
        data = args.data or fetch_weather(args.city)
        if data:
            await push_weather(address, data)
        else:
            print("No weather data available")

        if not args.loop:
            break
        print(f"Next update in {args.loop} minutes...")
        await asyncio.sleep(args.loop * 60)


if __name__ == "__main__":
    asyncio.run(main())
