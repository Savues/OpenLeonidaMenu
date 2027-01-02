#include "core/leaving.hpp"

#include "core/api.hpp"
#include "core/host.hpp"
#include "core/music.hpp"
#include "core/render.hpp"
#include "core/spawn.hpp"
#include "core/teleport.hpp"
#include "ol/clothes.hpp"
#include "ol/feature.hpp"
#include "ol/game.hpp"
#include "ol/log.hpp"
#include "ol/player.hpp"

namespace ol {

namespace {

using Stage = LeaveBox::Stage;

enum class Step : uint8_t { None, StoppingFeatures, LeavingHud };

Step step;
uint32_t frames;      /* in this step */
uint32_t quietFrames; /* since nothing had to be waited for */

LeaveBox &box() {
    return host()->shared->leave;
}

/* The loader writes one of the two fields and reads the other, and the core the other way round. Without this order,
 * both could miss what the other one wrote. */
bool isAsked() {
    return __atomic_load_n(&box().isAsked, __ATOMIC_SEQ_CST) != 0;
}

void tell(Stage stage) {
    __atomic_store(&box().stage, &stage, __ATOMIC_SEQ_CST);
}

void switchOff(List<const Setting> settings) {
    for (const Setting &setting : settings) {
        if (setting.toggle() && !setting.isOnAtFirst()) {
            *setting.toggle() = false;
        }
    }
}

void goTo(Step next) {
    step = next;
    frames = 0;
    quietFrames = 0;
}

/* Returns whether all of them are done. */
bool stopFeatures() {
    bool areDone = true;
    for (const Feature *feature : menuDefinition.features) {
        areDone = (!feature->stop || feature->stop()) && areDone;
    }
    return areDone;
}

/* Returns whether the features had their time to undo what they did. */
bool haveFeaturesStopped() {
    constexpr uint32_t mostFrames = 900;
    constexpr uint32_t enoughFrames = 60; /* for what `frame` does only now and then */
    const bool isQuiet = stopFeatures() && !Clothes::isChanging() && !Player::isTeleporting();
    quietFrames = isQuiet ? quietFrames + 1 : 0;
    if (frames >= mostFrames) {
        log("[ol] a feature did not stop in time");
        return true;
    }
    return quietFrames >= enoughFrames;
}

} // namespace

void resetLeaving() {
    goTo(Step::None);
}

bool isLeaving() {
    return step != Step::None;
}

bool agreeToLeave() {
    if (isLeaving() || !isAsked()) {
        return false;
    }
    tell(Stage::Leaving);
    if (!isAsked()) { /* it was taken back in this moment */
        tell(Stage::Here);
        return false;
    }
    goTo(Step::StoppingFeatures);
    return true;
}

void startLeaving() {
    log("[ol] leaving, another build takes over");
    closeApi();
    for (const Feature *feature : menuDefinition.features) {
        if (!feature->stop) {
            switchOff(feature->settings);
        }
    }
}

bool continueLeaving() {
    constexpr uint32_t hudPatience = 300;
    if (!isInPlay()) { /* a save is loaded meanwhile */
        return false;
    }
    frames++;
    if (step == Step::StoppingFeatures) {
        if (haveFeaturesStopped()) {
            goTo(Step::LeavingHud);
            leaveHud();
        }
        return false;
    }
    /* The game may not draw its HUD now. Then the objects of the menu stay in it, unseen. */
    if (!hasLeftHud() && frames < hudPatience) {
        return false;
    }
    stopPersonSpawning();
    stopPropSpawning();
    stopVehicleSpawning();
    stopClothes();
    stopTeleport();
    stopMusic();
    return true;
}

void tellGone() {
    log("[ol] left the game");
    tell(Stage::Gone);
}

} // namespace ol
