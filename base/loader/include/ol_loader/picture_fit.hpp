#pragma once

#include <cstdint>
#include <vector>

#include "ol_loader/picture.hpp"

namespace ol::loader {

/*
 * The picture with exactly this size, three bytes for each pixel. It fills the whole area and keeps its shape: what is
 * too wide or too high for that is cut off on both sides. The background (0xRRGGBB) shows where the picture is
 * transparent.
 */
std::vector<uint8_t> fitPicture(const Image &image, uint32_t width, uint32_t height, uint32_t background);

} // namespace ol::loader
