import base64
import requests
import time
from urllib.parse import urlparse

# Replace this with the ESP32 IP shown in Serial Monitor.
# Example: "192.168.1.105"
ESP32_IP = "172.20.10.11"
last_artwork_url = None

def send_spotify_data(data):
    global last_artwork_url
    url = f"http://172.20.10.11/spotify"

    response = None
    for attempt in range(3):
        try:
            response = requests.post(url, json=data, timeout=(3, 5))
            response.raise_for_status()
            break
        except requests.RequestException as error:
            if attempt == 2:
                print("ESP32 communication error:", error)
                return False
            time.sleep(0.5)

    print("ESP32 response:", response.text)
    artwork_url = data.get("album_artwork")
    if artwork_url and artwork_url != last_artwork_url:
        host = urlparse(artwork_url).hostname or ""
        if host not in {"i.scdn.co", "image-cdn-ak.spotifycdn.com"}:
            print("Spotify artwork host is not allowed:", host)
            return True
        try:
            image = requests.get(artwork_url, timeout=15)
            image.raise_for_status()
            chunk_size = 2048
            for offset in range(0, len(image.content), chunk_size):
                chunk = image.content[offset:offset + chunk_size]
                artwork_response = requests.post(
                    "http://172.20.10.11/spotify/artwork",
                    params={"url": artwork_url, "offset": offset, "total": len(image.content)},
                    data=base64.b64encode(chunk),  # text survives the ESP32 web server
                    headers={"Content-Type": "text/plain"},
                    timeout=10,
                )
                artwork_response.raise_for_status()
            last_artwork_url = artwork_url
            print("ESP32 artwork response:", artwork_response.text)
        except requests.RequestException as error:
            print("Spotify artwork relay error:", error)
    return True