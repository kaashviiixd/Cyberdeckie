
import os
import subprocess
import sys
import time
from pathlib import Path


# Re-enter this project in its own environment when the script is started as
# `python spotify_monitor.py` from a system Python without its dependencies.
SCRIPT_DIR = Path(__file__).resolve().parent
if os.name == "nt":
    PROJECT_PYTHON = SCRIPT_DIR / ".venv" / "Scripts" / "python.exe"
else:
    PROJECT_PYTHON = SCRIPT_DIR / ".venv" / "bin" / "python"

if PROJECT_PYTHON.exists() and Path(sys.executable).resolve() != PROJECT_PYTHON.resolve():
    raise SystemExit(subprocess.call([str(PROJECT_PYTHON), str(Path(__file__).resolve()), *sys.argv[1:]]))

from spotify_client import get_currently_playing
from device_communication import send_spotify_data


POLL_INTERVAL = 3
STOP_GRACE_PERIOD = 9

previous_state = None
previous_track_id = None
empty_response_since = None


def detect_event(current):

    global previous_state, previous_track_id
    global empty_response_since

    # Handle temporary empty Spotify API responses
    if current is None:

        if previous_state == "playing":

            if empty_response_since is None:
                empty_response_since = time.time()

            if time.time() - empty_response_since >= STOP_GRACE_PERIOD:
                previous_state = "idle"
                previous_track_id = None
                empty_response_since = None
                return "STOPPED"

        return None

    empty_response_since = None

    is_playing = current["is_playing"]
    track_id = current["track_id"]

    if is_playing:

        if previous_state != "playing":
            event = "PLAY_STARTED"

        elif track_id != previous_track_id:
            event = "NEW_TRACK"

        else:
            event = None

        previous_state = "playing"
        previous_track_id = track_id

        return event

    else:

        if previous_state == "playing":
            event = "PAUSED"
        else:
            event = None

        previous_state = "paused"
        previous_track_id = track_id

        return event


def build_payload(event, current):

    if event == "STOPPED":
        return {
            "event": "STOPPED",
            "is_playing": False
        }

    return {
        "event": event,
        "is_playing": current["is_playing"],
        "track_id": current["track_id"],
        "track_name": current["track_name"],
        "artist": ", ".join(current["artists"]),
        "artists": current["artists"],
        "album_name": current["album_name"],
        "album_artwork": current["album_artwork"],
        "duration_ms": current["duration_ms"],
        "progress_ms": current["progress_ms"]
    }


def main():

    print("\nAURA Spotify Monitor Started!")
    print("Monitoring Spotify playback...\n")

    while True:

        try:
            current = get_currently_playing()
            if current is not None:
                print("Spotify API playing:", current["is_playing"])

            event = detect_event(current)

            if event:
                print("\nEVENT DETECTED:", event)
                if current:
                    print("Track:", current["track_name"])
                    print("Artist:", ", ".join(current["artists"]))
                    print("Album:", current["album_name"])

            # Keep the ESP32's display state current even when Spotify reports
            # the same track and no transition event occurred this poll.
            if current is not None:
                send_spotify_data(build_payload(event or "PLAYBACK_UPDATE", current))
            elif event == "STOPPED":
                send_spotify_data(build_payload(event, None))

        except Exception as error:
            print("Monitoring error:", error)

        time.sleep(POLL_INTERVAL)


if __name__ == "__main__":
    main()
