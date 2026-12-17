#include "sonos_client.h"
#include "config.h"
#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <tinyxml2.h>

using namespace tinyxml2;
namespace {
constexpr uint16_t TIMEOUT_MS = 2500;
constexpr uint16_t ENQUEUE_TIMEOUT_MS = 5000;
constexpr size_t MAX_RESPONSE = 65536;
const char* AV = "urn:schemas-upnp-org:service:AVTransport:1";
const char* TOPOLOGY = "urn:schemas-upnp-org:service:ZoneGroupTopology:1";

// HTTPClient handles chunked encoding while this sink limits memory use.
class ResponseSink : public Stream {
 public:
  String body;
  size_t write(uint8_t ch) override { return write(&ch, 1); }
  size_t write(const uint8_t* data, size_t size) override {
    if (size > MAX_RESPONSE - body.length()) return 0;
    return body.concat(reinterpret_cast<const char*>(data), size) ? size : 0;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
};
bool named(const XMLElement* el, const char* name) {
  if (!el) return false;
  const char* local = strrchr(el->Name(), ':');
  return strcmp(local ? local + 1 : el->Name(), name) == 0;
}
XMLElement* find(XMLElement* el, const char* name) {
  if (!el) return nullptr;
  if (named(el, name)) return el;
  for (auto* child = el->FirstChildElement(); child; child = child->NextSiblingElement())
    if (auto* result = find(child, name)) return result;
  return nullptr;
}
String value(XMLDocument& doc, const char* name) {
  auto* el = find(doc.RootElement(), name);
  return el && el->GetText() ? el->GetText() : "";
}
String arg(const char* name, const std::string& text) {
  return String("<") + name + ">" + music::xmlEscape(text).c_str() + "</" + name + ">";
}
bool request(const String& ip, const char* path, const char* service,
             const char* action, const String& args, XMLDocument& result) {
  IPAddress address;
  if (!address.fromString(ip)) { Serial.println("Invalid Sonos IPv4 address."); return false; }
  WiFiClient socket;
  HTTPClient http;
  http.setConnectTimeout(TIMEOUT_MS);
  http.setTimeout(action && strcmp(action, "AddURIToQueue") == 0 ? ENQUEUE_TIMEOUT_MS : TIMEOUT_MS);
  if (!http.begin(socket, "http://" + ip + ":1400" + path)) return false;
  int code;
  if (action) {
    http.addHeader("Content-Type", "text/xml; charset=\"utf-8\"");
    http.addHeader("SOAPACTION", String("\"") + service + "#" + action + "\"");
    String body = String("<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" ") +
      "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:" + action +
      " xmlns:u=\"" + service + "\">" + args + "</u:" + action + "></s:Body></s:Envelope>";
    code = http.POST(body);
  } else code = http.GET();
  ResponseSink sink;
  bool received = code > 0 && (http.getSize() < 0 || http.getSize() <= int(MAX_RESPONSE)) &&
                  http.writeToStream(&sink) >= 0;
  http.end();
  bool parsed = received && result.Parse(sink.body.c_str(), sink.body.length()) == XML_SUCCESS;
  if (code != 200 || !parsed || find(result.RootElement(), "Fault")) {
    // Never log request bodies: metadata can contain installation credentials.
    Serial.printf("Sonos %s failed (HTTP %d, SOAP %s). No automatic retry.\n",
                  action ? action : "description", code, value(result, "errorCode").c_str());
    return false;
  }
  return true;
}
bool transport(const String& ip, const char* action, const String& args, XMLDocument& result) {
  return request(ip, "/MediaRenderer/AVTransport/Control", AV, action,
                 "<InstanceID>0</InstanceID>" + args, result);
}
bool transport(const String& ip, const char* action, const String& args = "") {
  XMLDocument result;
  return transport(ip, action, args, result);
}
bool coordinator(String& ip, String& uuid) {
  XMLDocument description;
  if (!request(SONOS_IP, "/xml/device_description.xml", nullptr, nullptr, "", description)) return false;
  String target = value(description, "UDN");
  if (!target.startsWith("uuid:")) return false;
  target.remove(0, 5);
  XMLDocument response;
  if (!request(SONOS_IP, "/ZoneGroupTopology/Control", TOPOLOGY, "GetZoneGroupState", "", response)) return false;
  XMLDocument topology;
  String state = value(response, "ZoneGroupState");
  if (topology.Parse(state.c_str()) != XML_SUCCESS) return false;
  auto* groups = find(topology.RootElement(), "ZoneGroups");
  if (!groups) return false;
  for (auto* group = groups->FirstChildElement(); group; group = group->NextSiblingElement()) {
    if (!named(group, "ZoneGroup")) continue;
    const char* coord = group->Attribute("Coordinator");
    if (!coord) continue;
    bool containsTarget = false;
    const char* location = nullptr;
    for (auto* member = group->FirstChildElement(); member; member = member->NextSiblingElement()) {
      const char* id = member->Attribute("UUID");
      if (id && target == id) containsTarget = true;
      // Bonded speakers may appear as Satellite children.
      for (auto* satellite = member->FirstChildElement(); satellite; satellite = satellite->NextSiblingElement()) {
        const char* sid = satellite->Attribute("UUID");
        if (sid && target == sid) containsTarget = true;
      }
      if (id && strcmp(id, coord) == 0) location = member->Attribute("Location");
    }
    if (!containsTarget || !location) continue;
    String url(location);
    if (!url.startsWith("http://")) return false;
    int port = url.indexOf(":1400/", 7);
    if (port < 0) return false;
    ip = url.substring(7, port);
    IPAddress address;
    if (!address.fromString(ip)) return false;
    uuid = coord;
    return true;
  }
  Serial.println("Target speaker's group coordinator was not found.");
  return false;
}
}

bool playOnSonos(const music::Selection& selection) {
  String ip, uuid;
  if (!coordinator(ip, uuid)) return false;
  Serial.printf("Controlling Sonos group coordinator at %s.\n", ip.c_str());
  // Validate/construct everything before altering the current queue.
  std::string uri = music::enqueueUri(selection);
  std::string metadata = music::metadata(selection, SPOTIFY_SERVICE_ID, SPOTIFY_DESCRIPTOR);
  if (!transport(ip, "Stop") || !transport(ip, "RemoveAllTracksFromQueue")) return false;
  XMLDocument added;
  if (!transport(ip, "AddURIToQueue", arg("EnqueuedURI", uri) + arg("EnqueuedURIMetaData", metadata) +
      "<DesiredFirstTrackNumberEnqueued>0</DesiredFirstTrackNumberEnqueued><EnqueueAsNext>0</EnqueueAsNext>", added)) return false;
  String first = value(added, "FirstTrackNumberEnqueued");
  if (first.toInt() < 1) return false;
  if (!transport(ip, "SetAVTransportURI", arg("CurrentURI", std::string("x-rincon-queue:") + uuid.c_str() + "#0") +
      "<CurrentURIMetaData></CurrentURIMetaData>") ||
      !transport(ip, "SetPlayMode", "<NewPlayMode>NORMAL</NewPlayMode>") ||
      !transport(ip, "Seek", "<Unit>TRACK_NR</Unit>" + arg("Target", first.c_str())) ||
      !transport(ip, "Play", "<Speed>1</Speed>")) return false;
  // Read-only polling is safe; never replay an uncertain queue mutation.
  for (int i = 0; i < 5; ++i) {
    XMLDocument status;
    if (!transport(ip, "GetTransportInfo", "", status)) return false;
    if (value(status, "CurrentTransportState") == "PLAYING") {
      Serial.println("Sonos reports PLAYING.");
      return true;
    }
    delay(500);
  }
  Serial.println("Commands accepted, but PLAYING was not confirmed.");
  return false;
}
