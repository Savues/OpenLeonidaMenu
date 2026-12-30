#pragma once

#include "ol/types.hpp"

/* The name the game itself gives a place on the map, in the language of the player, when its records have a text for
 * the label that the menu shows. False when they do not, and the label stays as it was. */
bool gamePlaceName(const char *label, char *out, int32_t room);
