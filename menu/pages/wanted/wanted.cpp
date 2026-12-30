#include "wanted/wanted.hpp"

#include "common/fight.hpp"
#include "common/fixed_list.hpp"
#include "common/game_marks.hpp"
#include "common/map_mark.hpp"

using namespace ol;

bool incognito;

namespace {

/* The game changes these by itself, so what the player chose is repeated. */
constexpr uint32_t repeatFrames = 30;

bool neverWanted;
bool frozen;
bool ignored;
bool noCrimes;
bool policeOnMap;
bool policeBlink = true;
int32_t blinkSpeed = 2; /* index into blinkNames: 1 is fast, 2 the 30 frames it was */
int32_t difficulty;
int32_t limit;            /* 0 for the game's own, or one more than the stars */
int32_t stars;            /* on the page: what the player has, or has just chosen */
int32_t framesToShow;     /* until the game has taken over a choice */
int32_t frozenStars = -1; /* before the switch has seen the level */

/* Also on in incognito mode. */
bool isIgnoredByPolice;

EntitySwitch switches[] = {
    {
        incognito,
        [](const Entity &player, bool on) {
            menu::natives::peopleIgnore.call(player, on);
            menu::natives::alarmsClear.call(0);
        },
    },
    {isIgnoredByPolice, [](const Entity &player, bool on) { menu::natives::policeIgnore.call(player, on); }},
};

void applyDifficulty(const Player &player) {
    constexpr float difficulties[] = {0.0F, 0.01F, 0.25F, 0.5F, 0.75F, 1.0F};
    static bool changed;
    if (difficulty != 0) {
        if (!changed || frameNumber() % repeatFrames == 0) {
            menu::natives::policeDifficulty.call(player, difficulties[difficulty]);
            changed = true;
        }
    } else if (changed) {
        menu::natives::policeResetDifficulty.call(player);
        changed = false;
    }
}

int32_t mostStarsNow() {
    return natives::wantedMax.call<int32_t>(0);
}

void setMostStars(int32_t level) {
    const bool isLast = level >= Player::mostStars;
    const auto points = natives::wantedPoints.call<int32_t>(isLast ? Player::mostStars : level + 1);
    natives::wantedSetMaxPoints.call(isLast ? points : points - 1);
}

/* The game keeps the last limit it was given, so its own goes back afterwards. */
void applyLimit() {
    static int32_t normal = -1;
    if (limit == 0) {
        if (normal >= 0) {
            setMostStars(normal);
            normal = -1;
        }
        return;
    }
    if (frameNumber() % repeatFrames != 0) {
        return;
    }
    const int32_t now = mostStarsNow();
    if (normal < 0) {
        normal = now;
    }
    if (now != limit - 1) {
        setMostStars(limit - 1);
    }
}

/* The level is 0 during some chases. */
bool isWanted(const Player &player) {
    return player.wantedLevel() > 0 || menu::natives::policeActive.call<bool>(player, 0, 1);
}

void keepLevel(const Player &player) {
    const int32_t level = player.wantedLevel();
    if (frozenStars < 0) {
        frozenStars = level;
    } else if (level != frozenStars) {
        player.setWantedLevel(frozenStars);
    }
}

constexpr uint32_t blinkFramesFor[] = {8, 15, 30, 60};

/* The police near the player. */
class PoliceMarks {
  public:
    static void update() {
        constexpr uint32_t framesBetween = 4;
        const uint32_t blinkFrames = blinkFramesFor[blinkSpeed >= 0 && blinkSpeed < 4 ? blinkSpeed : 1];
        constexpr uint32_t redStyle = 0x66c728b8;  /* BLIP_STYLE_DEBUG_RED: the small dot of the game, red */
        constexpr uint32_t blueStyle = 0x29bd62ed; /* BLIP_STYLE_DEBUG_BLUE: the small dot of the game, blue */
        constexpr float reach = 250.0F;            /* metres */
        if (policeOnMap && frameNumber() % framesBetween != 0) {
            return;
        }
        const uint32_t style = !policeBlink ? 0 : (frameNumber() / blinkFrames) % 2 == 0 ? blueStyle : redStyle;
        found_ = 0;
        if (policeOnMap) {
            eachNear(EntityKind::Person, reach, [](const Entity &entity) {
                if (found_ < count(places_) && groupOf(entity.asPerson()) == PersonGroup::Police &&
                    entity.asPerson().isAlive()) {
                    places_[found_++] = entity.asPerson().position();
                }
            });
        }
        for (int32_t i = 0; i < count(marks_); i++) {
            if (i < found_) {
                marks_[i].show(places_[i], style); /* a new style makes a new mark, which the game paints anew */
            } else {
                marks_[i].hide();
            }
        }
    }

  private:
    static inline MapMark marks_[16];
    static inline Vec3 places_[16];
    static inline int32_t found_ = 0;
};

/* The game's own switch for people leaves out animals and those who noticed the player before. */
class Unaware {
  public:
    static void update(const Player &player) {
        constexpr uint32_t framesBetween = 10;
        constexpr float radius = 40.0F; /* metres */
        if (frameNumber() % framesBetween != 0) {
            return;
        }
        for (int32_t i = people_.size() - 1; i >= 0; i--) {
            const Person person = people_[i];
            const bool isNear = person && person.distanceTo(player) < radius;
            if (incognito && isNear) {
                continue;
            }
            if (person) {
                menu::natives::pedIgnoreEvents.call(person, false);
            }
            people_.remove(i);
        }
        if (incognito) {
            constexpr float nearRadius = 30.0F;
            eachNear(EntityKind::Person, nearRadius, [](const Entity &entity) { consider(entity.asPerson()); });
        }
    }

  private:
    static void consider(const Person &person) {
        const bool isKnown = people_.has(person);
        if (isKnown || people_.isFull() || person == Player::current() || !person.isAlive() || isFriend(person)) {
            return;
        }
        menu::natives::pedIgnoreEvents.call(person, true);
        people_.add(person);
    }

    static inline FixedList<Person, 64> people_;
};

void showStars(const Player &player) {
    if (framesToShow > 0) {
        framesToShow--;
    } else {
        stars = player.wantedLevel();
    }
}

void frame() {
    const Player player = Player::current();
    showStars(player);
    isIgnoredByPolice = ignored || incognito;
    for (EntitySwitch &each : switches) {
        each.update(player);
    }
    if (noCrimes || incognito) {
        menu::natives::crimesIgnore.call(player, true); /* the game forgets it after each frame */
    }
    if (incognito) {
        menu::natives::alarmsOff.call();
        menu::natives::angerOff.call();
    }
    Unaware::update(player);
    PoliceMarks::update();
    applyLimit();
    applyDifficulty(player);
    if (neverWanted || incognito) {
        if (isWanted(player)) {
            player.setWantedLevel(0);
        }
    } else if (frozen) {
        keepLevel(player);
    } else {
        frozenStars = -1;
    }
}

void setStars() {
    framesToShow = 60;
    frozenStars = stars;
    Player::current().setWantedLevel(stars);
}

void clear() {
    stars = 0;
    setStars();
}

/* One stage of what the game itself does when it lets a suspect go, each as its own step. */
void endChaseStep() {
    natives::wantedEndChase.call(Player::current(), 0x11ca4541, 0, 0);
}

void endSearchStep() {
    natives::wantedEndSearch.call(Player::current());
}

void clearRecordStep() {
    const Player player = Player::current();
    natives::wantedForgetCrimes.call(player);
    natives::wantedClear.call(player, 0);
    natives::wantedSet.call(player, 0);
    stars = 0;
}

constexpr const char *blinkNames[] = {"Very fast", "Fast", "Normal", "Slow", nullptr};

constexpr Setting settings[] = {
    {"never_wanted", neverWanted, false},     {"police_ignore", ignored, false},
    {"crimes_add_no_stars", noCrimes, false}, {"police_on_map", policeOnMap, false},
    {"police_blink", policeBlink, true},      {"police_blink_speed", blinkSpeed, blinkNames, 2},
    {"incognito", incognito, false},
};

constexpr const char *difficultyNames[] = {"Game's own", "Very easy", "Easy", "Normal", "Hard", "Very hard", nullptr};
constexpr const char *limitNames[] = {"Game's own", "0/6", "1/6", "2/6", "3/6", "4/6", "5/6", "6/6", nullptr};
constexpr IntRange starRange = {.min = 0, .max = Player::mostStars, .step = 1, .initial = 0};

constexpr const OffsetId *levelNeeds = needs<Player::wantedNeeds>;

constexpr Item wantedItems[] = {
    Number("Wanted level", stars, starRange, "/6")
        .icon(icons::star)
        .onChange(setStars)
        .needs(levelNeeds)
        .about("Your stars now; Left and Right change them"),
    Toggle("Never wanted", neverWanted)
        .icon(icons::cctvOff)
        .needs(needs<Player::wantedNeeds, menu::natives::policeActive>)
        .about("You lose your stars at once whenever you get any"),
    Action("Clear wanted level", clear).icon(icons::starOutline).needs(levelNeeds).about("Takes away all your stars"),
    Toggle("Police ignore me", ignored)
        .icon(icons::policeStation)
        .needs(needs<menu::natives::policeIgnore>)
        .about("The police leave you alone and do not act against you; new crimes still add stars"),
};

constexpr Item policeItems[] = {
    Toggle("Lock wanted level", frozen)
        .foundBy("freeze")
        .icon(icons::cctv)
        .needs(levelNeeds)
        .about("You keep the number of stars that you have now"),
    Toggle("Crimes add no stars", noCrimes)
        .needs(needs<menu::natives::crimesIgnore>)
        .about("New crimes give you no stars; the ones you have stay"),
    Choice("Max wanted level", limit, limitNames)
        .withoutPosition()
        .needs(needs<natives::wantedMax, natives::wantedPoints, natives::wantedSetMaxPoints>)
        .about("You never get more stars than this"),
    Action("End the chase", endChaseStep)
        .icon(icons::starOutline)
        .needs(levelNeeds)
        .about("Stops the chase but keeps your stars, so the police start searching"),
    Action("End the search", endSearchStep)
        .icon(icons::starOutline)
        .needs(levelNeeds)
        .about("Stops the police searching for you; they do not know where you are"),
    Action("Forget my crimes", clearRecordStep)
        .icon(icons::starOutline)
        .needs(levelNeeds)
        .about("The police forget the crime and lose your stars: no record left"),
    Toggle("Police on the map", policeOnMap)
        .needs(needs<mapMarkNeeds, nearbyNeeds, menu::natives::pedGroup, natives::entityHealth>)
        .about("Marks up to 16 police officers within 250 m"),
    Toggle("Blink police on the map", policeBlink)
        .needs(needs<mapMarkNeeds, nearbyNeeds, menu::natives::pedGroup, natives::entityHealth>)
        .about("The police marks blink red and blue; off leaves them one steady blue dot"),
    Choice("Blink speed", blinkSpeed, blinkNames)
        .needs(needs<mapMarkNeeds, nearbyNeeds, menu::natives::pedGroup, natives::entityHealth>)
        .about("How often the police marks change colour while they blink"),
    Choice("Police difficulty", difficulty, difficultyNames)
        .icon(icons::policeStation)
        .needs(needs<menu::natives::policeDifficulty, menu::natives::policeResetDifficulty>)
        .about("How dangerous the police are"),
};

} // namespace

const Feature wantedFeature = {.settings = settings, .frame = frame};

const Rows wantedRows = wantedItems;
const Rows policeRows = policeItems;
