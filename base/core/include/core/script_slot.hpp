#pragma once

#include "ol/types.hpp"

namespace ol {

/* Where the memory of the running thread's own variables ends. The tests put another function here. */
extern uintptr_t (*threadEnd)();

/* Lets the log say once more whether the menu can take part in a script. */
void resetScriptSlot();

} // namespace ol
