#include "misc/police_call.hpp"

#include "common/people.hpp"

using namespace ol;

namespace {

/* What the game's scripts hand over about a crime. The layout is the one of the game: the converter takes the crime hash
 * at 0x28, the thing the crime happened at at 0x2c (it reads the place of the crime from it), the suspect at 0x3c, and
 * four bytes at 0x97 (the description of the person), 0x98 (the description of the vehicle), 0x9a (that somebody saw
 * it) and 0x9d (that the suspect is certain). What is 0 is left to the game. */
struct CrimeRecord {
    uint32_t unknown1[10];
    uint32_t crime;
    uint32_t place[4]; /* a handle: the game takes the place of the crime from it */
    uint32_t suspect[4]; /* a handle */
    uint32_t unknown2[4];
    uint32_t unknown3[4];
    uint32_t unknown4[2];
    uint32_t unknown5;
    uint32_t unknown6;
    uint32_t unknown7[4];
    int32_t unknown8; /* -1 for the usual */
    uint8_t unknown9[7];
    bool describesPerson; /* the police record what the suspect looks like and wears */
    bool describesVehicle; /* the police record what the suspect drives */
    uint8_t unknown10;
    bool isSeen; /* by somebody who tells the police */
    uint8_t unknown11[2];
    bool isCertain; /* nobody has to recognize the suspect first */
    uint8_t unknown12[18];
};
static_assert(offsetof(CrimeRecord, crime) == 0x28);
static_assert(offsetof(CrimeRecord, place) == 0x2c);
static_assert(offsetof(CrimeRecord, suspect) == 0x3c);
static_assert(offsetof(CrimeRecord, describesPerson) == 0x97);
static_assert(offsetof(CrimeRecord, describesVehicle) == 0x98);
static_assert(offsetof(CrimeRecord, isSeen) == 0x9a);
static_assert(offsetof(CrimeRecord, isCertain) == 0x9d);
static_assert(sizeof(CrimeRecord) == 0xb0, "the record must match the game");

constexpr int32_t starLimit = 6;

/* The crimes, in the order of PoliceCalls::crimeNames. */
constexpr const char *crimeKeys[] = {"crime_kidnapping",       "crime_unarmed_assault", "crime_assault",
                                     "crime_attempted_murder", "crime_murder",          "crime_robbery"};
constexpr int32_t crimeCount = static_cast<int32_t>(sizeof(crimeKeys) / sizeof(crimeKeys[0]));
static_assert(crimeCount == 6, "one key for each crime name");

/* For each of PoliceCalls::tipNames, how many frames the caller keeps telling where they are. */
constexpr int32_t tipFrames[] = {0, 900, 2700, 7200, 36000};
constexpr int32_t tipCount = static_cast<int32_t>(sizeof(tipFrames) / sizeof(tipFrames[0]));
static_assert(tipCount == 5, "one span for each tip name");

constexpr int32_t clampChoice(int32_t index, int32_t choices) {
    return index < 1 ? (index < 0 ? 0 : index) : (index >= choices ? choices - 1 : index);
}

uint32_t crimeHash() {
    return textKeyOf(crimeKeys[clampChoice(policeCall::crime, crimeCount)]);
}

int32_t tipSpan() {
    return tipFrames[clampChoice(policeCall::tip, tipCount)];
}

int32_t mostStars() {
    return natives::wantedMax.call<int32_t>(0);
}

/* A kidnapping needs no victim, vehicle or stolen thing. */
void reportCrime(const Person &person) {
    CrimeRecord record = {};
    record.crime = crimeHash();
    record.unknown8 = -1;
    record.describesPerson = policeCall::describes;
    record.describesVehicle = policeCall::vehicle;
    record.isSeen = policeCall::witnessed;
    record.isCertain = policeCall::certain;
    /* The game takes the place of the crime from the thing that is there, so the suspect's own place is used. */
    __builtin_memcpy(record.place, &person.handle(), sizeof record.place);
    __builtin_memcpy(record.suspect, &person.handle(), sizeof record.suspect);
    menu::natives::crimeReport.call(&record);
}

/* Not above the highest level, which the game would raise, and never 0, which ends all chases, also the player's. */
void makeWanted(const Person &person) {
    const int32_t most = mostStars();
    const int32_t wanted = policeCall::stars < 1 ? 1 : policeCall::stars > starLimit ? starLimit : policeCall::stars;
    if (most > 0) {
        natives::wantedSet.call(person, most < wanted ? most : wanted);
    }
}

/* The level alone is 0 during some chases. */
bool isWanted(const Person &person) {
    return natives::wantedLevel.call<int32_t>(person) > 0 || menu::natives::policeActive.call<bool>(person, 0, 1);
}

} // namespace

/* --- One call -------------------------------------------------------------------------------- */

bool PoliceCalls::Call::update() {
    if (!person || !person.isAlive()) {
        return false;
    }
    return number < 0 ? open() : follow();
}

/* The game may need some frames before it accepts them as a suspect. */
bool PoliceCalls::Call::open() {
    constexpr uint32_t mostFrames = 30;
    number = menu::natives::policeCaseOpen.call<int32_t>(person, person.position(), 0, 0, 0, 0, false);
    if (number >= 0) {
        makeWanted(person);
        menu::natives::policeCaseSeen.call(number);
        showHelp("The police are on their way.");
        return true;
    }
    if (frameNumber() - since < mostFrames) {
        showWorking();
        return true;
    }
    showProblem("The police cannot come here now.");
    cancel();
    return false;
}

bool PoliceCalls::Call::follow() {
    constexpr uint32_t framesBetween = 60;
    constexpr uint32_t startFrames = 300; /* until they have to be wanted */
    const uint32_t tipSpan_ = static_cast<uint32_t>(tipSpan()); /* the caller tells the police that long where they are */
    const uint32_t age = frameNumber() - since;
    if (age % framesBetween != 0) {
        return true;
    }
    if (isWanted(person)) {
        wasWanted = true;
        if (age < tipSpan_) {
            menu::natives::policeCaseSeen.call(number);
        }
        return true;
    }
    if (!wasWanted && age < startFrames) {
        makeWanted(person);
        return true;
    }
    leaveAlone();
    return false;
}

void PoliceCalls::Call::leaveAlone() const {
    if (self) {
        return;
    }
    if (groupOf(person) != PersonGroup::Police) {
        setGroup(person, group);
    }
}

/* The crime is forgotten too, or the police might still come later. */
void PoliceCalls::Call::cancel() const {
    constexpr uint32_t usualPolice = 0x11ca4541;
    natives::wantedEndChase.call(person, usualPolice, 0, 0);
    natives::wantedForgetCrimes.call(person);
    natives::wantedEndSearch.call(person);
    natives::wantedClear.call(person, 0);
    leaveAlone();
}

/* --- All of them ----------------------------------------------------------------------------- */

const char *PoliceCalls::whyNot() {
    return mostStars() <= 0 ? "Set \"Max wanted level\" above 0 first." : nullptr;
}

const char *PoliceCalls::whyNot(const Person &person) const {
    const uint64_t model = person.model();
    for (const Call &call : calls_) {
        if (call.person == person) {
            return "The police are already after them.";
        }
    }
    if (calls_.size() >= policeCall::limit) {
        return "The police are busy with your other calls.";
    }
    if (!person.isAlive()) {
        return "They are dead.";
    }
    if (person.isAnimal()) {
        return "The police do not arrest animals.";
    }
    if (person == Player::current()) {
        return "They are you."; /* there is a button for that */
    }
    if (groupOf(person) == PersonGroup::Player) {
        return "They are on your side.";
    }
    if (groupOf(person) == PersonGroup::Police || isOfficer(model)) {
        return "They are officers themselves.";
    }
    return isFromStory(model) || isYoung(model) ? "The police leave this one alone." : nullptr;
}

void PoliceCalls::report(const Person &person) {
    const Call call = {.person = person, .group = groupOf(person), .since = frameNumber()};
    if (calls_.add(call)) {
        menu::natives::pedIgnoreEvents.call(person, false); /* or they would not notice the officers */
        reportCrime(person);
    }
}

void PoliceCalls::reportSelf() {
    const Person me = Player::current();
    const Call call = {.person = me, .group = groupOf(me), .since = frameNumber(), .self = true};
    if (calls_.add(call)) {
        reportCrime(me);
    }
}

void PoliceCalls::update() {
    for (int32_t i = calls_.size() - 1; i >= 0; i--) {
        if (!calls_[i].update()) {
            calls_.remove(i);
        }
    }
    /* When fewer are wanted than there are calls, the oldest ones go. */
    while (calls_.size() > policeCall::limit) {
        calls_[0].cancel();
        calls_.remove(0);
    }
}

void PoliceCalls::callOff() {
    for (const Call &call : calls_) {
        if (call.person) {
            call.cancel();
        }
    }
    calls_.clear();
}

namespace policeCall {
int32_t crime = 0;
int32_t stars = 2;
int32_t limit = 6;
bool witnessed = true;
bool describes = false;
bool vehicle = false;
bool certain = true;
int32_t tip = 2;
} // namespace policeCall
