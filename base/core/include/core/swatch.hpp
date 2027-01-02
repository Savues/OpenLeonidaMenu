#pragma once

#include "ol/types.hpp"

/* What the game itself shows for what it sells. A color is 0xRRGGBB, or noColor where the game has none, or no single
 * one, such as for a pattern. */

namespace ol {

enum class Surface : uint8_t {
    Opaque,
    Glass, /* shown as if it lay on white */
};

/* The color that a shop of the game shows for an item. */
uint32_t swatchOf(uint32_t item, Surface surface = Surface::Opaque);

/* The texture that a shop shows instead, or 0. The game does not have all of them: see hasTexture. */
uint64_t swatchPictureOf(uint32_t item);

/* The glass of a light, from the ids of what its part changes. */
uint32_t lightTintOf(uintptr_t changeCount, uintptr_t changes);

} // namespace ol
