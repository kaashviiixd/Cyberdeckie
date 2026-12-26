# Changelog

## 2026-12-25

- Added ESP32-side Spotify access-token refresh and USB serial refresh-token provisioning.
- Fixed the companion OAuth token file location so the provisioning script and Spotify client use the same file.
- Added direct Spotify current-playback polling in a FreeRTOS task, including API error backoff and a playback-gap grace period.
- Added a bounded HTTPS JPEG download/cache path using LittleFS and TJpg_Decoder tile rendering.
- Added Spotify screen transitions, pixel metadata, separate rotating CD detail, and dynamic album artwork rendering.
- Added a Spotify content link to AURA Studio for the currently playing track.
- Persisted the selected wallpaper so Spotify exit can redraw the current AURA background.
- Added a larger app/LittleFS partition layout after the TLS CA bundle exceeded the original application partition.
- Firmware builds successfully; hardware behavior and token flash-encryption behavior remain unverified.
- Reworked the Spotify screen as a spinning vinyl with a circular dynamic album-art label and removed on-device track text.
- Added non-secret Spotify polling/auth status to AURA Studio and improved USB serial port detection for token provisioning.
- Installed the firmware and LittleFS image on the ESP32 at COM6 and provisioned the existing token; live status confirmed LittleFS mounted, Spotify auth ready, HTTP 200 playback retrieval, and a cached artwork image.
