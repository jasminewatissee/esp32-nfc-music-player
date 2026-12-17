#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace music {
enum class Kind { Track, Album, Playlist, Artist };
struct Selection { Kind kind; std::string id; };
// The tag user-memory area begins at page 4; all inputs are bounded.
bool decodeUri(const uint8_t* data, size_t size, std::string& uri);
bool parseSpotify(const std::string& uri, Selection& selection);
std::string xmlEscape(const std::string& value);
std::string enqueueUri(const Selection& selection);
std::string metadata(const Selection& selection, unsigned serviceId,
                     const std::string& descriptor);
}
