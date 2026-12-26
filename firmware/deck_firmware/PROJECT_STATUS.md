# AURA Project Status

Updated: 2026-12-25

## Current state

Firmware and LittleFS images were uploaded to the ESP32 on COM6, and the existing refresh token was provisioned over USB. The device reports LittleFS mounted and Spotify authentication ready. Its last live Spotify poll returned HTTP 200 with playback paused; the artwork cache reports ready. The vinyl’s on-screen appearance has not been visually confirmed.

## Phase record

| Phase | Status | Evidence / remaining work |
|---|---|---|
| 0 — Codebase audit | Complete | Inspected the actual firmware, companion, AURA Studio, partition, and current Spotify API/OAuth constraints. |
| 1 — Standalone authentication | Implemented; device validation pending | PKCE remains in the companion for first authorization; a USB serial script provisions the refresh token. Firmware refreshes access tokens and stores the refresh token in Preferences. At-rest encryption is not enabled. |
| 2 — Spotify API client | Implemented; device validation pending | FreeRTOS polling task calls current playback every five seconds, handles `Retry-After`, preserves state on transient errors, and gives empty responses a grace period. |
| 3 — Artwork | Implemented; device validation pending | HTTPS-only Spotify CDN download, one-entry LittleFS cache, 512 KB bound, JPEG marker checks, and tile decoding. Multiple albums and network interruption remain untested. |
| 4 — Spotify UI | Implemented; device validation pending | A large spinning vinyl with the dynamic album artwork clipped to its circular center label; no track metadata is drawn on the device. AURA Studio retains a Spotify link. |
| 5 — Animations | Implemented; device validation pending | `millis()`-timed dissolve/particle entrance, exit, resume entrance, and short track-change transition. |
| 6 — Integration | Device API verified; visual validation pending | Device reports mounted LittleFS, configured/ready Spotify auth, and direct HTTP 200 playback polling. It was paused at the last check. The display animation and live playing transition still need visual validation. |
| 7 — Reliability | Pending | Requires device tests for long runs, track changes, play/pause, network loss, token expiry, rate limits, device switching, and low-memory conditions. |

## Decisions and limits

- The device uses the existing companion only for initial PKCE authorization and USB token provisioning. Its current `127.0.0.1` callback belongs to the computer running that companion; it cannot be reused as a phone-to-ESP32 callback.
- The refresh token is kept out of source control, HTTP routes, and serial logs. It is currently stored in ordinary NVS through `Preferences`; this does **not** provide cryptographic protection against physical flash extraction. ESP32 flash/NVS encryption has not been configured because enabling device flash encryption involves irreversible eFuse provisioning. Strong at-rest protection remains an acceptance blocker until that provisioning is designed and validated.
- Spotify API availability depends on this Developer app’s current Development Mode access. A `403` causes the firmware to back off for one minute; it does not silently switch to a different API.
- The partition table now provides a 1.875 MB app partition and 2 MB LittleFS partition. A first firmware installation with this layout must also upload the LittleFS image so AURA Studio files are installed in the new partition.
- The existing display pin assignments and global TFT instance are unchanged. The original home UI module remains in place; its selected wallpaper is now saved in Preferences and used when Spotify exits.

## Build record

- PlatformIO target: `aura_esp32c3` (`esp32-c3-devkitm-1`, 4 MB flash).
- Latest successful firmware build: 1,472,981 bytes flash (74.9% of the 1,966,080-byte app partition), 60,348 bytes static RAM (18.4% of 327,680 bytes).
- Firmware upload, LittleFS upload, USB token provisioning, local status endpoint, and direct Spotify API response were verified on the connected board. No visual display inspection or sustained playback test has been performed.
