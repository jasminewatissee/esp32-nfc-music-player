# ESP32 NFC Music Player

Tap an NFC tag to play a Spotify track, album, artist, or playlist on a Sonos speaker.
An ESP32 reads the Spotify URL stored on the tag through an RC522 RFID module,
flashes an LED when it detects the tag, and sends playback commands to Sonos
over the local network.

The ESP32 acts as a controller; the Sonos speaker streams the music. Each accepted
selection stops playback, clears the current Sonos group queue, adds the selected
music, and starts playback in normal play mode. If the configured speaker belongs
to a group, the firmware finds its coordinator and controls the whole group.

The repository includes CorelDRAW designs for an enclosure and CD-shaped tokens.
To use a token, attach a programmed NFC tag and hold it over the RC522 antenna.
Test the read through the enclosure before fixing the reader and tag in place.

## Hardware

| Part | Quantity | Notes |
| --- | --- | --- |
| ESP32 development board | 1 | Default target: classic ESP32 Dev Module (`esp32dev`), such as an ESP32-WROOM-32 development board. |
| RC522 / MFRC522 RFID module | 1 | SPI interface, powered from 3.3 V. |
| NFC tags | 1 or more | Use NDEF-formatted NTAG213, NTAG215, or NTAG216 tags with readable memory. |
| LED | 1 | External LED on GPIO 22 by default, or an active-high onboard LED. |
| LED resistor | 1 | 220–330 Ω in series with an external LED. |

This firmware reads a URL from tag memory, rather than looking up the tag's UID.
MIFARE Classic cards sometimes bundled with RC522 kits are not supported by this
sketch. Use the NTAG types above; a generic RFID card is not sufficient.

## Wiring

Disconnect USB power before wiring. Pin numbers below are **ESP32 GPIO numbers**,
not physical header positions. They match [the sketch](src/music_player.ino).

| RC522 pin | ESP32 connection | Purpose |
| --- | --- | --- |
| 3.3V / VCC | 3V3 | Power |
| GND | GND | Common ground |
| SDA / SS / NSS | GPIO 5 | SPI chip select |
| SCK | GPIO 18 | SPI clock |
| MOSI | GPIO 23 | ESP32 → RC522 data |
| MISO | GPIO 19 | RC522 → ESP32 data |
| RST | GPIO 21 | Reader reset |
| IRQ | Leave unconnected | Not used |

The RC522 pin often labeled **SDA** is used as SPI chip select here; this project
uses SPI. Connect the reader to **3.3 V**, not the ESP32's 5V/VIN pin, and use
3.3 V logic. See the [MFRC522 library's wiring guidance](https://github.com/miguelbalboa/rfid#troubleshooting).

Wire the external LED as follows:

```text
ESP32 GPIO 22 ── 220–330 Ω resistor ── LED anode (+)
ESP32 GND   ───────────────────────── LED cathode (−)
```

The anode is usually the longer lead; the cathode is usually the shorter lead
beside the flat edge of the LED body. To use an active-high onboard LED on a
different GPIO, set `LED_PIN` to that GPIO in the sketch, then rebuild and upload.

For another pin layout, update `SS_PIN`, `RST_PIN`, and `LED_PIN`, along with the
`SPI.begin(18, 19, 23, SS_PIN)` call in the sketch. Changing the PlatformIO board
alone does not change these hardcoded pins.

## Set up the software and speaker

1. Install [VS Code and the PlatformIO IDE extension](https://docs.platformio.org/en/latest/integration/ide/vscode.html#installation).
   The extension includes the PlatformIO CLI. Open this repository folder in
   VS Code, then open a PlatformIO terminal for the commands below.
2. Confirm that Spotify playback works on the intended speaker from the Sonos
   app, with the Spotify account linked to your Sonos system.
3. Connect the ESP32 to a 2.4 GHz Wi-Fi network with access to the Sonos speaker.
   The ESP32 must reach the configured speaker on TCP port 1400 to discover its
   group coordinator. It then sends playback commands directly to the coordinator,
   so network rules must also allow TCP port 1400 to that speaker.
4. Find the speaker's IPv4 address in your router's client list or Sonos system
   information. A DHCP reservation helps keep that address stable.
5. Create your local configuration if it does not already exist:

   ```sh
   cp include/config.example.h include/config.h
   ```

   Edit an existing `include/config.h` directly to keep your current settings.

   ```cpp
   #pragma once
   #define WIFI_SSID "your-2.4GHz-network"
   #define WIFI_PASSWORD "your-password"
   #define SONOS_IP "192.168.1.100"
   #define SPOTIFY_SERVICE_ID 2311
   #define SPOTIFY_DESCRIPTOR ""
   ```

   `SONOS_IP` must be an IPv4 address, without `http://` or a port. Keep
   `SPOTIFY_DESCRIPTOR` empty initially. The template notes service IDs `2311`
   for Spotify and `3079` for Spotify US; validate the value for your installation
   if playback fails. An installation-specific descriptor can be supplied if
   needed. Keep credentials and descriptors in `config.h`, which Git ignores;
   tags only need public Spotify URLs. Rebuild and upload after changing settings.

## Build and flash

The checked-in [platformio.ini](platformio.ini) selects `esp32dev`, the Arduino
framework, Espressif32 platform `6.9.0`, MFRC522 `1.4.12`, and
[TinyXML2 `11.0.0`](https://registry.platformio.org/libraries/sepastian/tinyxml2)
(published in the PlatformIO registry as `sepastian/tinyxml2`).
PlatformIO downloads the toolchain and libraries on the first build, so internet
access is needed. If your board needs another definition, update `board` and
check that the wiring pins are available on that board.

1. Connect the ESP32 to your computer with a USB data cable.
2. From the repository root in a PlatformIO terminal, build the firmware:

   ```sh
   pio run
   ```

3. Flash it to the ESP32:

   ```sh
   pio run --target upload
   ```

4. Open the serial monitor at the configured **115200 baud**:

   ```sh
   pio device monitor
   ```

You can also use PlatformIO's **Build**, **Upload**, and **Serial Monitor** buttons
in VS Code. Close the serial monitor with `Ctrl+C` before another upload.

If PlatformIO cannot select the port automatically, list connected devices and
pass the appropriate port explicitly:

```sh
pio device list
pio run --target upload --upload-port /dev/cu.usbserial-0001
pio device monitor --port /dev/cu.usbserial-0001 --baud 115200
```

Replace the example port with your device, such as `/dev/cu.usbserial-…` on macOS,
`/dev/ttyUSB0` on Linux, or `COM3` on Windows.

If upload stalls at `Connecting...`, hold **BOOT**, press and release **EN/RESET**,
start the upload, and release BOOT once flashing begins. This follows
[Espressif's manual bootloader guidance](https://docs.espressif.com/projects/esptool/en/latest/esp32/advanced-topics/boot-mode-selection.html#manual-bootloader).

## Prepare the NFC tags

1. Copy the Spotify share link for a track, album, artist, or playlist. Use the full
   `https://open.spotify.com/…` address; expand any shortened link first.
2. In an NFC writing app, create a **URL/URI record** containing that address.
   Write a single record to an NTAG213/215/216 tag. Choose URL/URI rather than a
   plain text record, and replace any existing records.
3. Read the tag back with the app to verify the saved URL. Keep it readable
   without a password.

Supported URL shapes (replace `<22-character-id>` with the actual Spotify ID):

```text
https://open.spotify.com/track/<22-character-id>
https://open.spotify.com/album/<22-character-id>
https://open.spotify.com/artist/<22-character-id>
https://open.spotify.com/playlist/<22-character-id>
```

Artist links queue the artist’s top tracks.

Query strings such as `?si=…` and locale paths such as `/intl-fr/track/…` are
accepted. Removing share parameters saves tag space. Short links such as
`spotify.link`, `spotify:…` URIs, podcasts, and multi-record NDEF
messages are not supported. The ESP32 reads tags; write them with your phone or
separate writer.

## Run the player

1. Power the ESP32 over USB. After flashing, it runs automatically on each boot;
   the computer is only needed for updates or serial diagnostics.
2. In the serial monitor, check for an RC522 version ending in `Ready.` and
   `Wi-Fi connected; ready for a new scan.` Press EN/RESET if you missed startup
   output. A version of `0x00` or `0xFF` indicates a reader connection problem.
3. Hold a prepared tag close to the RC522 antenna and keep it still while read.
   The LED pulses for about **300 ms** at **20% PWM duty**, and serial
   output prints `Scanned URL:` followed by the link read from the tag. URL output
   works without Wi-Fi or Sonos, including while a playback request is in progress.
4. Watch for `Sonos reports PLAYING.` to confirm the speaker's playback state.
   The LED indicates tag detection even if the URL or playback request fails.
5. Remove the tag for at least **500 ms** before tapping it again. Leaving the
   same tag on the reader does not continuously restart playback. Removing a tag
   does not stop the music.

Only one playback request runs at a time; scans during an active request are
ignored. Wi-Fi reconnects automatically, but scans made while disconnected are
discarded. Tap again after connection. Failed or unconfirmed Sonos requests are
not retried automatically; check the log before tapping again.

To dim the LED further, lower `LED_BRIGHTNESS` in `src/music_player.ino` (currently
`50`, on a scale of `0` for off to `255` for full brightness), then rebuild and
upload.

### Test playback without a tag

To test automatically at boot if the Sonos part works, add these settings to `include/config.h` (or
change the flag if you copied the current template), then rebuild and upload:

```cpp
#define SONOS_TEST_ON_BOOT true
constexpr char SONOS_TEST_URL[] = "https://open.spotify.com/track/0DiWol3AO6WpXZgp0goxAV";
```

On the first Wi-Fi connection after each reset, the ESP32 prints its local IP
and the track URL, then replaces the target Sonos group's queue and starts the
track. Watch for `Sonos reports PLAYING.` and listen for **One More Time** by
Daft Punk. The test runs once per boot, including when playback fails. Press
reset to repeat it. To disable it, set the flag to `false` and upload again.

The serial input accepts the same supported Spotify URLs, so you can test Wi-Fi
and Sonos before preparing tags, even if the RC522 is disconnected. Open:

```sh
pio device monitor --baud 115200 --echo --eol LF
```

Wait for Wi-Fi to connect, then paste a full Spotify URL and press Enter. The
firmware requires a newline to submit it. This uses the same queue-replacing
playback behavior as a tag scan. See the [PlatformIO monitor options](https://docs.platformio.org/en/latest/core/userguide/device/cmd_monitor.html).

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| `pio: command not found` | Use the PlatformIO IDE terminal in VS Code, or install PlatformIO CLI shell integration. |
| No serial port or upload fails | Use a USB data cable, check the selected port and your board's USB-to-serial driver, close other serial monitors, and try the BOOT procedure above. |
| Garbled serial output | Set the monitor to 115200 baud. |
| RC522 version `0x00` / `0xFF`, or no tag detected | Check 3.3 V power, common ground, SPI wiring, and soldered headers. Shorten wires and move the tag closer; restart after correcting wiring. |
| Unsupported tag or no supported NDEF URL | Use an NTAG213/215/216 with one NDEF URL/URI record and a full supported HTTPS Spotify link. A text record or a MIFARE Classic card will not work. |
| Incomplete tag read | Keep the tag still near the antenna, check power and wiring, and retry. |
| Wi-Fi unavailable | Check SSID/password and 2.4 GHz coverage. Wait for reconnection, then remove and tap the tag again. |
| Playback fails when the speaker is grouped | Look for `Controlling Sonos group coordinator at` in the serial log. Check that the ESP32 can reach both `SONOS_IP` and the logged coordinator address on TCP port 1400. |
| Sonos HTTP/SOAP failure | Check `SONOS_IP`, local network access to port 1400, Spotify playback in the Sonos app, and the service ID/descriptor configuration. Use the serial error to identify the failed command. |
| LED flashes but music does not play | Read the serial log: the LED only confirms detection. Try a serial URL to test the network and speaker path separately. |

## Repository layout

- CorelDRAW drawings for the [CD tokens](case_and_cds/CDs.cdr), [enclosure body](case_and_cds/box_main.cdr), and [side panels](case_and_cds/box_sides.cdr).
- `src/music_player.ino`: RC522 reader, LED, Wi-Fi task, and serial test input.
- `src/music_core.*`: NDEF decoding, Spotify URL parsing, and Sonos metadata.
- `src/sonos_client.*`: local Sonos control and group coordinator discovery.
- `include/config.example.h`: configuration template; copy to local `config.h`.
- `tests/core_test.cpp`: host-side parser and metadata tests.
- `platformio.ini`: ESP32 board configuration and dependencies.

## Host tests

With a C++ compiler installed, run from the repository root:

```sh
mkdir -p .build
c++ -std=c++11 -Wall -Wextra -Werror -fsanitize=address,undefined -g -Isrc src/music_core.cpp tests/core_test.cpp -o .build/core_test
.build/core_test
```

Expected output: `Core tests passed`. These tests cover parsing and metadata;
they do not validate physical wiring, Wi-Fi connectivity, or Sonos playback.

## References and inspiration

- [Sonos documentation](https://docs.sonos.com/)
- [MFRC522 library](https://github.com/miguelbalboa/rfid)
- [nfc-sonos-player](https://github.com/andeggs/nfc-sonos-player)
- [sonotify-nfc-esp32](https://github.com/andrefs/sonotify-nfc-esp32)
