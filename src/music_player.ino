#include <SPI.h>
#include <MFRC522.h>
#include <WiFi.h>
#include <atomic>
#include "config.h"
#include "music_core.h"
#include "sonos_client.h"

constexpr uint8_t SS_PIN = 5, RST_PIN = 21, LED_PIN = 22;
constexpr uint8_t LED_BRIGHTNESS = 50;  // 0–255 PWM duty; 20% power.
constexpr uint32_t LED_MS = 300, POLL_MS = 100, REMOVAL_MS = 500;
MFRC522 rfid(SS_PIN, RST_PIN);
QueueHandle_t requests;
std::atomic<bool> busy(false);
bool readerReady = false, networkReady = false, ledOn = false;
uint32_t ledStarted = 0, lastPoll = 0, lastSeen = 0;
byte heldUid[10] = {}, heldSize = 0;
// FreeRTOS queues copy bytes: never queue std::string objects.
struct PlaybackRequest { music::Kind kind; char id[23]; };

void networkTask(void*) {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);
  uint32_t nextAttempt = 0, backoff = 1000, connectStarted = 0;
  bool connecting = false;
#if defined(SONOS_TEST_ON_BOOT) && SONOS_TEST_ON_BOOT
  bool bootTestPending = true;
#endif
  for (;;) {
    uint32_t now = millis();
    if (WiFi.status() == WL_CONNECTED) {
      backoff = 1000;
      if (connecting) Serial.println("Wi-Fi connected; ready for a new scan.");
      connecting = false;
#if defined(SONOS_TEST_ON_BOOT) && SONOS_TEST_ON_BOOT
      if (bootTestPending) {
        bootTestPending = false;
        Serial.printf("Sonos boot test from %s: %s\n", WiFi.localIP().toString().c_str(), SONOS_TEST_URL);
        music::Selection selection;
        if (!music::parseSpotify(SONOS_TEST_URL, selection) || selection.kind != music::Kind::Track)
          Serial.println("Invalid SONOS_TEST_URL. Set it to a Spotify track link.");
        else if (!playOnSonos(selection))
          Serial.println("Sonos boot test failed or playback could not be confirmed.");
      }
#endif
    } else if (connecting) {
      if (now - connectStarted >= 10000) {
        WiFi.disconnect();
        connecting = false;
        nextAttempt = now + backoff;
        backoff = min(backoff * 2, uint32_t(30000));
        Serial.println("Wi-Fi unavailable; retry scheduled.");
      }
    } else if (int32_t(now - nextAttempt) >= 0) {
      Serial.println("Connecting to Wi-Fi...");
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
      connectStarted = now;
      connecting = true;
    }
    PlaybackRequest request;
    if (xQueueReceive(requests, &request, pdMS_TO_TICKS(50)) == pdTRUE) {
      if (WiFi.status() != WL_CONNECTED) Serial.println("Scan discarded: Wi-Fi unavailable. Tap again after connection.");
      else if (!playOnSonos({request.kind, request.id}))
        Serial.println("Playback failed or could not be confirmed. See preceding error; tap again to retry.");
      busy.store(false);
    }
  }
}

bool readSelection(music::Selection& selection) {
  if (rfid.PICC_GetType(rfid.uid.sak) != MFRC522::PICC_TYPE_MIFARE_UL) {
    Serial.println("Unsupported tag; use NDEF-formatted NTAG213/215/216.");
    return false;
  }
  byte buffer[18], count = sizeof(buffer);
  if (rfid.MIFARE_Read(3, buffer, &count) != MFRC522::STATUS_OK || count != 18) {
    Serial.println("Cannot read tag capability container."); return false;
  }
  size_t capacity = size_t(buffer[2]) * 8;
  if (buffer[0] != 0xe1 || (buffer[1] >> 4) != 1 || (buffer[3] >> 4) != 0 ||
      capacity < 16 || capacity > 888) {
    Serial.println("Invalid, protected, or unsupported tag capacity."); return false;
  }
  uint8_t data[888];
  // Stay inside advertised memory by overlapping the final 16-byte read.
  for (size_t offset = 0; offset < capacity;) {
    size_t start = min(offset, capacity - 16);
    count = sizeof(buffer);
    auto status = rfid.MIFARE_Read(byte(4 + start / 4), buffer, &count);
    if (status != MFRC522::STATUS_OK || count != 18) {
      Serial.println("Tag read incomplete; keep the tag still and try again."); return false;
    }
    memcpy(data + start, buffer, 16);
    offset = start + 16;
  }
  std::string uri;
  if (!music::decodeUri(data, capacity, uri)) {
    Serial.println("No supported Spotify NDEF URL. Use an open.spotify.com track, album, artist, or playlist link.");
    return false;
  }
  Serial.printf("Scanned URL: %s\n", uri.c_str());
  if (!music::parseSpotify(uri, selection)) {
    Serial.println("No supported Spotify NDEF URL. Use an open.spotify.com track, album, artist, or playlist link.");
    return false;
  }
  return true;
}

void submit(const music::Selection& selection) {
  if (busy.exchange(true)) { Serial.println("Playback request in progress; scan ignored."); return; }
  PlaybackRequest request{};
  request.kind = selection.kind;
  memcpy(request.id, selection.id.c_str(), sizeof(request.id));
  if (xQueueSend(requests, &request, 0) != pdTRUE) busy.store(false);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  analogWrite(LED_PIN, 0);
  SPI.begin(18, 19, 23, SS_PIN);
  rfid.PCD_Init();
  byte version = rfid.PCD_ReadRegister(MFRC522::VersionReg);
  readerReady = version != 0 && version != 0xff;
  Serial.printf("RC522 version: 0x%02X. %s\n", version, readerReady ? "Ready." : "Check 3.3V power and wiring.");
  requests = xQueueCreate(1, sizeof(PlaybackRequest));
  networkReady = requests && xTaskCreate(networkTask, "sonos", 16384, nullptr, 1, nullptr) == pdPASS;
  if (!networkReady) Serial.println("Cannot start network task. Restart device.");
  Serial.println("Scan a tag, or send a Spotify URL followed by a newline over Serial to test playback without NFC.");
}

void loop() {
  uint32_t now = millis();
  if (ledOn && now - ledStarted >= LED_MS) {
    analogWrite(LED_PIN, 0); ledOn = false;
  }
  // Bounded, nonblocking input for speaker tests even without the RC522.
  static std::string line;
  static bool overflow = false;
  for (int i = 0; i < 64 && Serial.available(); ++i) {
    char ch = Serial.read();
    if (ch == '\n') {
      music::Selection selection;
      if (networkReady && !overflow && music::parseSpotify(line, selection)) submit(selection);
      else Serial.println("Invalid test URL or network task not ready.");
      line.clear(); overflow = false;
    } else if (ch != '\r') {
      if (line.size() < 1024) line += ch;
      else overflow = true;
    }
  }
  if (!readerReady || !networkReady || now - lastPoll < POLL_MS) { delay(1); return; }
  lastPoll = now;
  // WUPA detects halted tags too; IsNewCardPresent cannot detect removal.
  byte atqa[2], atqaSize = sizeof(atqa);
  auto status = rfid.PICC_WakeupA(atqa, &atqaSize);
  if (status != MFRC522::STATUS_OK && status != MFRC522::STATUS_COLLISION) {
    if (heldSize && now - lastSeen >= REMOVAL_MS) heldSize = 0;
    return;
  }
  lastSeen = now;
  if (!rfid.PICC_ReadCardSerial()) return;
  bool same = heldSize == rfid.uid.size && memcmp(heldUid, rfid.uid.uidByte, heldSize) == 0;
  if (!same) {
    heldSize = rfid.uid.size;
    memcpy(heldUid, rfid.uid.uidByte, heldSize);
    analogWrite(LED_PIN, LED_BRIGHTNESS); ledOn = true; ledStarted = millis();
    music::Selection selection;
    if (readSelection(selection)) submit(selection);
  }
  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();
}
