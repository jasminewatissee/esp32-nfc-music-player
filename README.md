# ESP32 NFC Music Player

An NFC-based music controller that plays Spotify content on a Sonos system. Tapping a physical NFC token selects a Spotify track, album, artist, or playlist and sends playback commands to Sonos over the local Wi-Fi network.

The project uses an ESP32, an RC522 RFID reader, and NDEF-formatted NFC tags. The ESP32 handles tag reading and playback control; the Sonos speaker streams the music directly.

The repository also includes CorelDRAW designs for a custom enclosure and CD-shaped NFC tokens.

## Features

- Play Spotify tracks, albums, artists, and playlists by tapping NFC tags.
- Control Sonos speakers over the local network.
- Detect and control the coordinator when the configured speaker belongs to a Sonos group.
- Replace the current queue with the selected content.
- LED feedback when an NFC tag is detected.
- Serial input for testing Spotify URLs without an NFC tag.

## Hardware

| Component | Description |
| --- | --- |
| ESP32 development board | Classic ESP32 Dev Module (`esp32dev`), e.g. ESP32-WROOM-32 |
| RC522 / MFRC522 | 13.56 MHz RFID reader using SPI |
| NFC tags | NTAG213, NTAG215, or NTAG216 |
| LED | External LED connected to GPIO 22 |
| Resistor | 220–330 Ω for the external LED |

The firmware reads an NDEF URL stored in the tag's memory, rather than identifying tags by their UID. MIFARE Classic cards are not supported. Use an NTAG-compatible tag with a readable NDEF URL record.

## Hardware connections

The following connections use ESP32 GPIO numbers, not physical header positions. The RC522 is powered at **3.3 V** and uses 3.3 V logic.

### RC522 RFID reader

| RC522 pin | ESP32 connection | Function |
| --- | --- | --- |
| VCC | 3V3 | Power |
| GND | GND | Ground |
| SDA / SS / NSS | GPIO 5 | SPI chip select |
| SCK | GPIO 18 | SPI clock |
| MOSI | GPIO 23 | ESP32 → RC522 |
| MISO | GPIO 19 | RC522 → ESP32 |
| RST | GPIO 21 | Reader reset |
| IRQ | Not connected | Not used |

The RC522 pin labelled `SDA` is used as the SPI chip-select pin in this project.

### LED

```text
ESP32 GPIO 22 ── 220–330 Ω resistor ── LED anode (+)
ESP32 GND   ───────────────────────── LED cathode (−)
```

The LED flashes when a tag is detected. This indicates successful tag detection, not necessarily successful Sonos playback.

## Software architecture

The firmware is written in C++ using the Arduino framework and PlatformIO.

The code is split into three main components:

- **`music_player.ino`** — Main application, RC522 initialization and tag reading, LED control, Wi-Fi connection, and serial input.
- **`music_core.*`** — NDEF decoding, Spotify URL parsing, and generation of the metadata required by Sonos.
- **`sonos_client.*`** — Sonos communication, playback control, and group coordinator discovery.

The ESP32 communicates directly with the Sonos system over the local network. It does not stream audio or use a separate cloud service to control playback.

### Playback flow

1. The RC522 detects an NFC tag and reads its NDEF URL record.
2. The firmware extracts the Spotify content type and ID from the URL.
3. It builds the corresponding Sonos metadata.
4. The ESP32 identifies the active coordinator if the configured speaker belongs to a group.
5. The firmware stops the current playback, clears the group's queue, adds the selected content, and starts playback.

Sonos handles the actual Spotify streaming. Artist URLs are handled by queuing the artist's top tracks.

Only one playback request is processed at a time. Scans during an active request are ignored.

## NFC tag format

Tags must contain a **single NDEF URL/URI record** with a full Spotify HTTPS link.

Supported URL formats:

```text
https://open.spotify.com/track/<spotify-id>
https://open.spotify.com/album/<spotify-id>
https://open.spotify.com/artist/<spotify-id>
https://open.spotify.com/playlist/<spotify-id>
```

The firmware accepts locale paths and query parameters, such as `/intl-fr/track/...` and `?si=...`. Shortened `spotify.link` URLs, `spotify:...` URIs, podcasts, plain-text records, and multi-record NDEF messages are not supported.

Tags can be programmed using a phone or an NFC writer. The ESP32 only reads the tags; it does not write them.

## Configuration and network requirements

The ESP32 connects to a **2.4 GHz Wi-Fi network** with access to the Sonos system.

Sonos playback is controlled through its local HTTP/SOAP interface. The ESP32 needs to reach the configured speaker and the discovered group coordinator on **TCP port 1400**.

Create a local configuration file from the provided template:

```sh
cp include/config.example.h include/config.h
```

The main configuration parameters are:

```cpp
#define WIFI_SSID "your-2.4GHz-network"
#define WIFI_PASSWORD "your-password"
#define SONOS_IP "192.168.1.100"
#define SPOTIFY_SERVICE_ID 2311
#define SPOTIFY_DESCRIPTOR ""
```

- `WIFI_SSID` and `WIFI_PASSWORD`: Wi-Fi credentials.
- `SONOS_IP`: IPv4 address of the Sonos speaker to control.
- `SPOTIFY_SERVICE_ID`: Spotify service identifier used in Sonos metadata.
- `SPOTIFY_DESCRIPTOR`: Optional installation-specific service descriptor.

The configuration template notes service ID `2311` for Spotify and `3079` for Spotify US. The correct value may depend on the installation. Keep credentials and local configuration in `config.h`, which is ignored by Git.

A stable IP address for the configured Sonos speaker, for example through a DHCP reservation, is recommended.

## Build and upload

The project uses PlatformIO with the following configuration:

| Dependency | Version / setting |
| --- | --- |
| PlatformIO board | `esp32dev` |
| Framework | Arduino |
| Espressif32 platform | `6.9.0` |
| MFRC522 library | `1.4.12` |
| TinyXML2 | `11.0.0` |

Build and upload from the repository root:

```sh
pio run
pio run --target upload
```

Open the serial monitor at 115200 baud:

```sh
pio device monitor
```

The firmware starts automatically after boot. The serial monitor provides diagnostic output, including the detected tag URL, Wi-Fi connection status, and Sonos playback state.

## Testing

The project includes two ways to test playback:

**NFC tag:** Scan a programmed tag and check the serial output for `Scanned URL:` and `Sonos reports PLAYING.`

**Serial input:** A full supported Spotify URL can be entered directly in the serial monitor. This allows the Wi-Fi and Sonos communication path to be tested without an NFC tag or connected RC522 reader.

An optional `SONOS_TEST_ON_BOOT` configuration can also trigger a test track after the first Wi-Fi connection following reset.

Host-side tests cover Spotify URL parsing and Sonos metadata generation:

```sh
mkdir -p .build
c++ -std=c++11 -Wall -Wextra -Werror -fsanitize=address,undefined -g \
  -Isrc src/music_core.cpp tests/core_test.cpp -o .build/core_test

.build/core_test
```

Expected output:

```text
Core tests passed
```

These tests do not validate physical wiring, Wi-Fi connectivity, or actual Sonos playback.

## Enclosure and NFC tokens

The project includes custom-designed CD-shaped tokens and an enclosure for the electronics. Each token holds an NFC tag programmed with a Spotify URL.

The designs were created in CorelDRAW:

- `case_and_cds/CDs.cdr` — CD-shaped NFC tokens.
- `case_and_cds/box_main.cdr` — Main enclosure.
- `case_and_cds/box_sides.cdr` — Enclosure side panels.

The RC522 antenna and NFC tag need to be positioned close enough for reliable reading through the enclosure.

## Repository structure

```text
.
├── src/
│   ├── music_player.ino
│   ├── music_core.*
│   └── sonos_client.*
├── include/
│   └── config.example.h
├── tests/
│   └── core_test.cpp
├── case_and_cds/
│   ├── CDs.cdr
│   ├── box_main.cdr
│   └── box_sides.cdr
└── platformio.ini
```

## References and inspiration

- [Sonos documentation](https://docs.sonos.com/)
- [MFRC522 library](https://github.com/miguelbalboa/rfid)
- [nfc-sonos-player](https://github.com/andeggs/nfc-sonos-player)
- [sonotify-nfc-esp32](https://github.com/andrefs/sonotify-nfc-esp32)
