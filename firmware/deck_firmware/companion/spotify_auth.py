
import os
import secrets
import hashlib
import base64
import webbrowser
import json
from pathlib import Path

from http.server import HTTPServer, BaseHTTPRequestHandler
from urllib.parse import urlencode, urlparse, parse_qs

import requests
from dotenv import load_dotenv

load_dotenv()

BASE_DIR = Path(__file__).resolve().parent
TOKEN_FILE = BASE_DIR / "token.json"

CLIENT_ID = os.getenv("SPOTIFY_CLIENT_ID")
REDIRECT_URI = os.getenv("SPOTIFY_REDIRECT_URI")

SCOPES = [
    "user-read-currently-playing",
    "user-read-playback-state"
]

# Generate PKCE verifier and challenge
verifier = secrets.token_urlsafe(64)

challenge = base64.urlsafe_b64encode(
    hashlib.sha256(verifier.encode()).digest()
).decode().rstrip("=")

state = secrets.token_urlsafe(16)

result = {}


class CallbackHandler(BaseHTTPRequestHandler):

    def do_GET(self):
        params = parse_qs(urlparse(self.path).query)

        if params.get("state", [None])[0] != state:
            self.send_error(400, "Invalid state")
            result["error"] = "Invalid OAuth state"
            return

        if "error" in params:
            result["error"] = params["error"][0]
            message = "Spotify authorization failed."
        elif "code" in params:
            result["code"] = params["code"][0]
            message = "AURA connected successfully! You can close this tab."
        else:
            result["error"] = "Missing authorization code"
            message = "Authorization code missing."

        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.end_headers()
        self.wfile.write(message.encode())

    def log_message(self, *args):
        pass


def authenticate():

    if not CLIENT_ID or not REDIRECT_URI:
        raise ValueError("Check your .env configuration.")

    auth_params = {
        "client_id": CLIENT_ID,
        "response_type": "code",
        "redirect_uri": REDIRECT_URI,
        "scope": " ".join(SCOPES),
        "state": state,
        "code_challenge_method": "S256",
        "code_challenge": challenge
    }

    auth_url = (
        "https://accounts.spotify.com/authorize?"
        + urlencode(auth_params)
    )

    print("Opening Spotify login...")
    webbrowser.open(auth_url)

    server = HTTPServer(("127.0.0.1", 8888), CallbackHandler)

    print("Waiting for Spotify authorization...")
    server.handle_request()
    server.server_close()

    if "error" in result:
        raise RuntimeError(result["error"])

    if "code" not in result:
        raise RuntimeError("Authorization code not received.")

    token_response = requests.post(
        "https://accounts.spotify.com/api/token",
        data={
            "client_id": CLIENT_ID,
            "grant_type": "authorization_code",
            "code": result["code"],
            "redirect_uri": REDIRECT_URI,
            "code_verifier": verifier
        },
        timeout=20
    )

    token_response.raise_for_status()
    token_data = token_response.json()

    with TOKEN_FILE.open("w", encoding="utf-8") as file:
        json.dump(token_data, file, indent=4)

    print("\nAURA successfully authenticated with Spotify!")
    print("Token saved locally for USB provisioning.")


if __name__ == "__main__":
    authenticate()
