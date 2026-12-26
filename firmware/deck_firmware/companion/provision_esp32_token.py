"""Provision the existing Spotify refresh token to AURA over USB serial."""

import json
import os
import time
from pathlib import Path

import serial
from serial.tools import list_ports


BASE_DIR = Path(__file__).resolve().parent
TOKEN_FILE = BASE_DIR / "token.json"
PORT = os.getenv("AURA_SERIAL_PORT")
BAUD = 115200


def find_port():
    if PORT:
        return PORT

    ports = list(list_ports.comports())
    usb_ports = [
        port.device for port in ports
        if port.vid is not None or any(
            marker in (port.description or "").lower()
            for marker in ("usb", "esp", "cp210", "ch340", "silicon labs")
        )
    ]
    if len(usb_ports) == 1:
        return usb_ports[0]
    if not usb_ports:
        raise RuntimeError("No ESP32 USB serial port detected. Set AURA_SERIAL_PORT to its COM port.")
    raise RuntimeError("Several USB serial ports were found. Set AURA_SERIAL_PORT to the ESP32 COM port.")


def main():
    with TOKEN_FILE.open("r", encoding="utf-8") as token_file:
        token_data = json.load(token_file)

    refresh_token = token_data.get("refresh_token")
    if not refresh_token:
        raise RuntimeError("No refresh token is present. Run spotify_auth.py first.")

    # Opening the USB CDC port can reset the ESP32; wait for it to boot.
    port = find_port()
    with serial.Serial(port, BAUD, timeout=1, write_timeout=3) as device:
        time.sleep(2)
        payload = json.dumps({"refresh_token": refresh_token}, separators=(",", ":"))
        device.write(("AURA_TOKEN\t" + payload + "\n").encode("utf-8"))
        device.flush()
        time.sleep(0.5)
        response = device.read_all().decode("utf-8", errors="replace")

    if "Spotify refresh token stored" not in response:
        raise RuntimeError("AURA did not confirm token provisioning. Check Serial Monitor.")
    print(f"AURA accepted the Spotify token over USB on {port}. Token contents were not displayed.")


if __name__ == "__main__":
    main()
