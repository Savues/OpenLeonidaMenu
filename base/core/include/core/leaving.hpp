#pragma once

/* The way out of the game, for when another build of the menu takes the place of this one: see LeaveBox. The features
 * give the game back as it was, and then the menu goes out of the HUD. */

namespace ol {

void resetLeaving();

/* Whether the loader asks for it. After true there is no way back. Only call it while the menu can be shown. */
bool agreeToLeave();

/* Since agreeToLeave returned true. */
bool isLeaving();

/* Call it once. */
void startLeaving();

/* Call once per game frame after that. Returns true when nothing of the menu is left in the game. */
bool continueLeaving();

/* Tells the loader. The core may not do anything from here on. */
void tellGone();

} // namespace ol
