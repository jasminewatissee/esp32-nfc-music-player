#pragma once
#define WIFI_SSID "your-2.4GHz-network"
#define WIFI_PASSWORD "your-password"
#define SONOS_IP "192.168.1.100"
// SoCo uses 2311 for Spotify, 3079 for Spotify US. Validate on your system.
#define SPOTIFY_SERVICE_ID 2311
// Leave empty initially. Override only if your installation requires its own
// Sonos Spotify metadata descriptor; never put this value on NFC tags.
#define SPOTIFY_DESCRIPTOR ""

// When enabled, the first Wi-Fi connection each boot triggers playback.
#define SONOS_TEST_ON_BOOT false
constexpr char SONOS_TEST_URL[] = "https://open.spotify.com/track/0DiWol3AO6WpXZgp0goxAV";
