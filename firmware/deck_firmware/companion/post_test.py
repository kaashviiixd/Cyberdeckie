
import requests
import time

URL = "http://172.20.10.11/spotify"

data = {
    "event": "PLAY_STARTED",
    "is_playing": True,
    "track_id": "test123",
    "track_name": "Connection Test",
    "artist": "AURA",
    "album_name": "Test Album",
    "album_artwork": "test",
    "duration_ms": 200000,
    "progress_ms": 10000
}

while True:
    try:
        response = requests.post(URL, json=data, timeout=5)
        print(time.strftime("%H:%M:%S"), response.status_code, response.text)

    except requests.RequestException as error:
        print(time.strftime("%H:%M:%S"), "FAILED:", error)

    time.sleep(3)
