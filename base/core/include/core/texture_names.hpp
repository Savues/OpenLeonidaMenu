#pragma once

#include "ol/types.hpp"

namespace ol {

/* Whether the game has a dictionary of textures with this name. The game does not say so when one is requested: it only
 * never loads. Also true when it cannot be told. */
bool hasTexture(uint64_t name);

} // namespace ol
