#pragma once

#include <cstdint>
#include <span>

namespace ol::loader {

/* Unpacks the zlib data that is in a PNG file. False when it is damaged or does not fill `out` exactly. */
[[nodiscard]] bool inflate(std::span<const uint8_t> packed, std::span<uint8_t> out);

} // namespace ol::loader
