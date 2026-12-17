#include "music_core.h"
#include <cassert>
#include <iostream>
#include <vector>
using namespace music;

static std::vector<uint8_t> tag(const std::string& suffix, uint8_t prefix = 4) {
  std::vector<uint8_t> v{3, uint8_t(5 + suffix.size()), 0xd1, 1,
                         uint8_t(1 + suffix.size()), 'U', prefix};
  v.insert(v.end(), suffix.begin(), suffix.end());
  v.push_back(0xfe);
  return v;
}
int main() {
  const std::string id = "6sH1FvX2nqd7ZFMeKyi0cs";
  Selection s;
  for (const auto* kind : {"track", "album", "playlist", "artist"}) {
    std::string url = std::string("https://open.spotify.com/") + kind + "/" + id;
    assert(parseSpotify(url, s));
    assert(s.id == id);
    assert(parseSpotify(url + "?si=abc#fragment", s));
    assert(parseSpotify(std::string("https://open.spotify.com/intl-fr/") + kind + "/" + id, s));
    auto bytes = tag(url.substr(8));
    std::string decoded;
    assert(decodeUri(bytes.data(), bytes.size(), decoded) && decoded == url);
    // Every truncation before the end of the NDEF message must fail.
    for (size_t n = 0; n < bytes.size() - 1; ++n) assert(!decodeUri(bytes.data(), n, decoded));
    // The entire NFC memory may exceed NTAG213 capacity.
    bytes.resize(872, 0);
    assert(decodeUri(bytes.data(), bytes.size(), decoded));
  }
  for (auto bad : {"https://open.spotify.com.evil/track/", "http://open.spotify.com/track/",
                  "https://spotify.link/", "spotify:track:", "https://open.spotify.com/show/",
                  "https://open.spotify.com/track/extra/", "https://open.spotify.com@evil/track/"})
    assert(!parseSpotify(std::string(bad) + id, s));
  assert(!parseSpotify("https://open.spotify.com/track/short", s));
  assert(!parseSpotify("https://open.spotify.com/track/" + id + "/", s));
  assert(!parseSpotify("https://open.spotify.com/track/" + id + "\n", s));
  assert(!parseSpotify("https://open.spotify.com/intl-english/track/" + id, s));
  std::string out;
  auto bytes = tag("open.spotify.com/track/" + id);
  for (uint8_t flags : {0x91, 0xf1, 0xd2}) {
    auto bad = bytes; bad[2] = flags;
    assert(!decodeUri(bad.data(), bad.size(), out));
  }
  auto bad = bytes; bad[6] = 255;
  assert(!decodeUri(bad.data(), bad.size(), out));
  bad = bytes; bad[4] = 255;
  assert(!decodeUri(bad.data(), bad.size(), out));
  bad = {3, 255, 255, 255};
  assert(!decodeUri(bad.data(), bad.size(), out));
  // Extended TLV, long NDEF payload length, and optional ID field.
  auto extended = bytes;
  extended.insert(extended.begin() + 2, {0, bytes[1]}); extended[1] = 255;
  assert(decodeUri(extended.data(), extended.size(), out));
  auto longRecord = bytes;
  longRecord[2] = 0xc1;
  longRecord.insert(longRecord.begin() + 4, {0, 0, 0}); longRecord[1] += 3;
  assert(decodeUri(longRecord.data(), longRecord.size(), out));
  auto withId = bytes;
  withId[2] |= 8; withId[1] += 2;
  withId.insert(withId.begin() + 5, 1); withId.insert(withId.begin() + 7, 'x');
  assert(decodeUri(withId.data(), withId.size(), out));
  auto uncompressed = tag("https://open.spotify.com/track/" + id, 0);
  assert(decodeUri(uncompressed.data(), uncompressed.size(), out));
  assert(xmlEscape("<&>\"'") == "&lt;&amp;&gt;&quot;&apos;");
  s = {Kind::Track, id};
  assert(enqueueUri(s) == "spotify%3atrack%3a" + id);
  assert(metadata(s, 2311, "").find("SA_RINCON2311_X_#Svc2311-0-Token") != std::string::npos);
  assert(metadata(s, 3079, "a&<b").find("a&amp;&lt;b") != std::string::npos);
  s.kind = Kind::Album;
  assert(enqueueUri(s) == "x-rincon-cpcontainer:1004206cspotify%3aalbum%3a" + id);
  s.kind = Kind::Playlist;
  assert(enqueueUri(s) == "x-rincon-cpcontainer:1006206cspotify%3aplaylist%3a" + id);
  assert(parseSpotify("https://open.spotify.com/artist/" + id, s) && s.kind == Kind::Artist);
  assert(enqueueUri(s) == "x-rincon-cpcontainer:100e206cspotify%3aartistTopTracks%3a" + id);
  const auto artistMetadata = metadata(s, 2311, "");
  assert(artistMetadata.find("100c206cspotify%3aartistTopTracks%3a" + id) != std::string::npos);
  assert(artistMetadata.find("<upnp:class>object.container.playlistContainer</upnp:class>") != std::string::npos);
  // Exercise malformed lengths and flags under the sanitizers.
  for (size_t i = 0; i < bytes.size(); ++i)
    for (unsigned v = 0; v < 256; ++v) {
      auto mutated = bytes; mutated[i] = uint8_t(v);
      decodeUri(mutated.data(), mutated.size(), out);
    }
  std::cout << "Core tests passed\n";
}
