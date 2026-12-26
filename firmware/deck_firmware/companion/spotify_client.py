
import json
import os
from pathlib import Path

import requests
from dotenv import load_dotenv

load_dotenv()

CLIENT_ID = os.getenv("SPOTIFY_CLIENT_ID")

BASE_DIR = Path(__file__).resolve().parent
TOKEN_FILE = BASE_DIR / "token.json"

TOKEN_URL = "https://accounts.spotify.com/api/token"
CURRENTLY_PLAYING_URL = (
    "https://api.spotify.com/v1/me/player/currently-playing"
)


def load_token():
    with open(TOKEN_FILE, "r") as file:
        return json.load(file)


def save_token(token_data):
    with open(TOKEN_FILE, "w") as file:
        json.dump(token_data, file, indent=4)


def refresh_access_token():
    token_data = load_token()

    response = requests.post(
        TOKEN_URL,
        data={
            "client_id": CLIENT_ID,
            "grant_type": "refresh_token",
            "refresh_token": token_data["refresh_token"]
        },
        timeout=20
    )

    response.raise_for_status()

    new_data = response.json()

    # Spotify may not return a new refresh token.
    if "refresh_token" not in new_data:
        new_data["refresh_token"] = token_data["refresh_token"]

    save_token(new_data)

    print("Spotify access token refreshed.")

    return new_data["access_token"]


def get_access_token():
    token_data = load_token()

    if not token_data.get("access_token"):
        raise ValueError("No access token found. Authenticate again.")

    return token_data["access_token"]


def get_currently_playing():
    token = get_access_token()

    headers = {
        "Authorization": f"Bearer {token}"
    }

    response = requests.get(
        CURRENTLY_PLAYING_URL,
        headers=headers,
        timeout=20
    )

    if response.status_code == 401:
        token = refresh_access_token()

        headers["Authorization"] = f"Bearer {token}"

        response = requests.get(
            CURRENTLY_PLAYING_URL,
            headers=headers,
            timeout=20
        )

    if response.status_code == 204:
        return None

    response.raise_for_status()

    data = response.json()

    if data.get("currently_playing_type") != "track":
        return None

    track = data.get("item")

    if not track:
        return None

    album = track.get("album", {})
    images = album.get("images", [])

    return {
        "is_playing": data.get("is_playing", False),

        "track_name": track.get("name"),

        "artists": [
            artist["name"]
            for artist in track.get("artists", [])
        ],

        "album_name": album.get("name"),

        "album_artwork": (images[1]["url"] if len(images) > 1 
                          else images[0]["url"] if images else None),

        "track_id": track.get("id"),

        "duration_ms": track.get("duration_ms"),

        "progress_ms": data.get("progress_ms")
    }


if __name__ == "__main__":

    print("\nConnecting to Spotify...\n")

    try:
        song = get_currently_playing()

        if song is None:
            print("No music is currently playing.")

        else:
            print("SPOTIFY CONNECTION SUCCESSFUL!\n")

            print("Track:", song["track_name"])
            print("Artist:", ", ".join(song["artists"]))
            print("Album:", song["album_name"])
            print("Playing:", song["is_playing"])
            print("Artwork URL:", song["album_artwork"])
            print("Progress:", song["progress_ms"], "ms")

    except requests.exceptions.HTTPError as error:
        print("Spotify API error:", error)

    except Exception as error:
        print("Error:", error)
