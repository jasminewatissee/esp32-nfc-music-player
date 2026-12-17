#include "music_core.h"

namespace music {
bool decodeUri(const uint8_t* data, size_t size, std::string& uri) {
  uri.clear();
  size_t pos = 0;
  while (pos < size) {
    uint8_t type = data[pos++];
    if (type == 0) continue;
    if (type == 0xfe || pos == size) return false;
    size_t length = data[pos++];
    if (length == 255) {
      if (size - pos < 2) return false;
      length = (size_t(data[pos]) << 8) | data[pos + 1];
      pos += 2;
    }
    if (length > size - pos) return false;
    if (type != 3) { pos += length; continue; }
    // Exactly one complete, unchunked well-known URI record. IL is supported.
    const size_t end = pos + length;
    if (end - pos < 3) return false;
    uint8_t flags = data[pos++], typeLen = data[pos++];
    if ((flags & 0xe7) != 0xc1 || typeLen != 1) return false;
    size_t payload = 0;
    if (flags & 0x10) payload = data[pos++];
    else {
      if (end - pos < 4) return false;
      for (int i = 0; i < 4; ++i) payload = (payload << 8) | data[pos++];
    }
    size_t idLen = 0;
    if (flags & 0x08) {
      if (pos == end) return false;
      idLen = data[pos++];
    }
    if (end - pos < 1 + idLen || data[pos++] != 'U') return false;
    pos += idLen;
    if (payload < 1 || payload != end - pos) return false;
    static const char* prefixes[] = {"", "http://www.", "https://www.", "http://", "https://"};
    uint8_t prefix = data[pos++];
    if (prefix > 4) return false;
    uri = prefixes[prefix];
    while (pos < end) {
      uint8_t ch = data[pos++];
      if (ch < 0x21 || ch > 0x7e) { uri.clear(); return false; }
      uri += char(ch);
    }
    return true;
  }
  return false;
}

static bool alphaNum(char ch) {
  return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
         (ch >= '0' && ch <= '9');
}
bool parseSpotify(const std::string& uri, Selection& selection) {
  const std::string origin = "https://open.spotify.com/";
  if (uri.size() > 1024 || uri.compare(0, origin.size(), origin) != 0) return false;
  for (char c : uri) if (c <= 0x20 || static_cast<unsigned char>(c) > 0x7e) return false;
  std::string path = uri.substr(origin.size());
  path = path.substr(0, path.find_first_of("?#"));
  if (path.compare(0, 5, "intl-") == 0) {
    size_t slash = path.find('/');
    if (slash != 7 || path[5] < 'a' || path[5] > 'z' || path[6] < 'a' || path[6] > 'z') return false;
    path.erase(0, slash + 1);
  }
  size_t slash = path.find('/');
  if (slash == std::string::npos) return false;
  std::string type = path.substr(0, slash), id = path.substr(slash + 1);
  if (id.size() != 22) return false;
  for (char ch : id) if (!alphaNum(ch)) return false;
  Kind kind;
  if (type == "track") kind = Kind::Track;
  else if (type == "album") kind = Kind::Album;
  else if (type == "playlist") kind = Kind::Playlist;
  else if (type == "artist") kind = Kind::Artist;
  else return false;
  selection = {kind, id};
  return true;
}

std::string xmlEscape(const std::string& value) {
  std::string out;
  for (char ch : value) {
    switch (ch) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '\"': out += "&quot;"; break;
      case '\'': out += "&apos;"; break;
      default: out += ch;
    }
  }
  return out;
}
struct SonosFormat {
  const char* type;
  const char* uriPrefix;
  const char* itemPrefix;
  const char* upnpClass;
};

static SonosFormat formatFor(Kind kind) {
  switch (kind) {
    case Kind::Track:
      return {"track", "", "00032020", "object.item.audioItem.musicTrack"};
    case Kind::Album:
      return {"album", "x-rincon-cpcontainer:1004206c", "00040000", "object.container.album.musicAlbum"};
    case Kind::Artist:
      return {"artistTopTracks", "x-rincon-cpcontainer:100e206c", "100c206c", "object.container.playlistContainer"};
    case Kind::Playlist:
      return {"playlist", "x-rincon-cpcontainer:1006206c", "1006206c", "object.container.playlistContainer"};
  }
  return {};
}
static std::string encoded(const SonosFormat& format, const std::string& id) {
  return std::string("spotify%3a") + format.type + "%3a" + id;
}
std::string enqueueUri(const Selection& s) {
  const auto format = formatFor(s.kind);
  return format.uriPrefix + encoded(format, s.id);
}
std::string metadata(const Selection& s, unsigned serviceId, const std::string& descriptor) {
  const auto format = formatFor(s.kind);
  std::string desc = descriptor.empty() ? "SA_RINCON" + std::to_string(serviceId) +
    "_X_#Svc" + std::to_string(serviceId) + "-0-Token" : descriptor;
  return "<DIDL-Lite xmlns:dc=\"http://purl.org/dc/elements/1.1/\" "
    "xmlns:upnp=\"urn:schemas-upnp-org:metadata-1-0/upnp/\" "
    "xmlns=\"urn:schemas-upnp-org:metadata-1-0/DIDL-Lite/\"><item id=\"" +
    xmlEscape(format.itemPrefix + encoded(format, s.id)) + "\" parentID=\"-1\" restricted=\"true\"><dc:title></dc:title><upnp:class>" +
    format.upnpClass + "</upnp:class><desc id=\"cdudn\" nameSpace=\"urn:schemas-rinconnetworks-com:metadata-1-0/\">" +
    xmlEscape(desc) + "</desc></item></DIDL-Lite>";
}
}
