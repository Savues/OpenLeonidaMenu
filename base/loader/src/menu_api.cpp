#include "ol_loader/menu_api.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <string>
#include <vector>
#include <cstddef>
#include <utility>

#include "ol_build.hpp"
#include "ol_loader/log.hpp"
#include "ol_loader/picture.hpp"
#include "ol_version.hpp"

namespace ol::loader {

namespace {

using Call = ApiBox::Call;

constexpr size_t mostJobs = 8;

HttpAnswer refuse(int32_t status, const std::string &error, const std::string &message) {
    /* With its namespace, or a std::string would find std::quoted instead. */
    return {.status = status,
            .body =
                R"({"ok":false,"error":)" + loader::quoted(error) + R"(,"message":)" + loader::quoted(message) + "}"};
}

struct Route {
    std::string_view path;
    std::string_view method;
    Call call;
};

constexpr Route routes[] = {
    {"/v1/info", "GET", Call::None},           {"/v1/events", "GET", Call::None},
    {"/v1/menu", "GET", Call::Menu},           {"/v1/page", "GET", Call::Page},
    {"/v1/menu/open", "POST", Call::Open},     {"/v1/menu/close", "POST", Call::Close},
    {"/v1/menu/button", "POST", Call::Button}, {"/v1/set", "POST", Call::Set},
    {"/v1/picture", "GET", Call::Picture},     {"/v1/press", "POST", Call::Press},
    {"/v1/teleport", "POST", Call::Teleport},  {"/v1/shortcuts", "GET", Call::Shortcuts},
    {"/v1/shortcuts/add", "POST", Call::Add},  {"/v1/shortcuts/remove", "POST", Call::Remove},
    {"/v1/call", "POST", Call::CallNative},
};

/* Reads what a request says into the one for the core. Nothing may be missing or of another kind. */
class Fields {
  public:
    explicit Fields(JsonObject fields) : fields_(std::move(fields)) {}

    /* Fails for a text that is too long. An optional one may be missing. */
    template <size_t size> bool text(const char *name, char (&out)[size], bool isOptional = false) const {
        const auto found = fields_.find(name);
        if (found == fields_.end()) {
            return isOptional;
        }
        const auto *const value = std::get_if<std::string>(&found->second);
        if (!value || value->size() >= size) {
            return false;
        }
        std::ranges::copy(*value, out);
        return true;
    }

    bool place(const char *name, float &out) const {
        constexpr double mostAway = 20'000.0; /* far outside of the map */
        const auto found = fields_.find(name);
        const auto *const value = found != fields_.end() ? std::get_if<double>(&found->second) : nullptr;
        out = value ? static_cast<float>(*value) : 0.0F;
        return value && *value >= -mostAway && *value <= mostAway;
    }

    /* May be missing. */
    bool flag(const char *name, uint32_t &out) const {
        const auto found = fields_.find(name);
        const bool *const isOn = found != fields_.end() ? std::get_if<bool>(&found->second) : nullptr;
        out = isOn && *isOn ? 1 : 0;
        return isOn || !has(name);
    }

    /* A place in a list, from 0, and the number of a page of the wheel. Both may be missing. */
    bool placeInList(ApiBox::Request &out) const {
        const std::optional<double> place = count("place", 0.0);
        const std::optional<double> wheelPage = count("wheelPage", 1.0);
        out.hasPlace = has("place") ? 1 : 0;
        out.place = static_cast<int32_t>(place.value_or(0.0));
        out.wheelPage = static_cast<uint32_t>(wheelPage.value_or(0.0));
        return place.has_value() == has("place") && wheelPage.has_value() == has("wheelPage");
    }

    [[nodiscard]] bool has(const char *name) const { return fields_.contains(name); }

    /* As it stands in a row, such as "0x1b9c". */
    bool picture(uint64_t &out) const {
        char text[24] = {};
        const std::string_view start = "0x";
        if (!this->text("name", text) || !std::string_view(text).starts_with(start)) {
            return false;
        }
        const std::string_view digits = std::string_view(text).substr(start.size());
        const auto [stop, error] = std::from_chars(digits.data(), digits.data() + digits.size(), out, 16);
        return error == std::errc() && stop == digits.data() + digits.size() && out != 0;
    }

    bool value(ApiBox::Request &out) const {
        const auto found = fields_.find("value");
        if (found == fields_.end()) {
            return false;
        }
        if (const auto *const text = std::get_if<std::string>(&found->second)) {
            return color(*text, out);
        }
        const bool *const isOn = std::get_if<bool>(&found->second);
        out.kind = isOn ? ApiBox::Value::Switch : ApiBox::Value::Number;
        out.value = isOn ? (*isOn ? 1.0 : 0.0) : std::get<double>(found->second);
        return true;
    }

  private:
    /* Such as "#1E5BFF", or "none". */
    static bool color(const std::string &text, ApiBox::Request &out) {
        uint32_t color = noColor;
        if (text != "none" && !parseColor(text.data(), text.size(), color)) {
            return false;
        }
        out.kind = ApiBox::Value::Color;
        out.value = color;
        return true;
    }

    /* Nothing for one that is missing, too small or of another kind. */
    [[nodiscard]] std::optional<double> count(const char *name, double least) const {
        constexpr double most = 1000.0;
        const auto found = fields_.find(name);
        const auto *const value = found != fields_.end() ? std::get_if<double>(&found->second) : nullptr;
        return value && *value >= least && *value <= most ? std::optional(*value) : std::nullopt;
    }

  public:
    [[nodiscard]] const JsonObject &object() const { return fields_; }

  private:
    JsonObject fields_;
};

std::optional<ApiBox::Request> requestFor(Call call, const Fields &fields) {
    ApiBox::Request request = {.call = call};
    bool isGood = true;
    switch (call) {
    case Call::Page:
    case Call::Open:
        isGood = fields.text("path", request.path, true);
        break;
    case Call::Button:
        isGood = fields.text("button", request.button);
        break;
    case Call::Set:
    case Call::Press:
        isGood = fields.text("path", request.path, true) && fields.text("row", request.row) &&
                 (call == Call::Press ? fields.flag("yes", request.saysYes) : fields.value(request));
        break;
    case Call::Add:
        isGood = fields.text("list", request.list) && fields.text("path", request.path, true) &&
                 fields.text("row", request.row) && fields.text("button", request.button, true) &&
                 fields.placeInList(request);
        break;
    case Call::Remove:
        isGood = fields.text("list", request.list) && fields.text("path", request.path, true) &&
                 fields.text("row", request.row, fields.has("button")) && fields.text("button", request.button, true);
        break;
    case Call::Picture:
        isGood = fields.picture(request.picture);
        break;
    case Call::Teleport:
        request.hasHeight = fields.has("z") ? 1 : 0;
        isGood = fields.place("x", request.x) && fields.place("y", request.y) &&
                 (request.hasHeight == 0 || fields.place("z", request.z));
        break;
    default:
        break;
    }
    return isGood ? std::optional(request) : std::nullopt;
}


/* Parses a 64-bit unsigned integer written as "0x..." or decimal or a negative decimal. */
std::optional<uint64_t> parseWord(std::string_view text) {
    if (text.empty()) {
        return std::nullopt;
    }
    uint64_t value = 0;
    if (text.starts_with("-")) {
        int64_t neg = 0;
        const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), neg, 10);
        if (ec != std::errc{} || end != text.data() + text.size()) {
            return std::nullopt;
        }
        return static_cast<uint64_t>(neg);
    }
    int base = 10;
    if (text.starts_with("0x") || text.starts_with("0X")) {
        text.remove_prefix(2);
        base = 16;
    }
    if (text.empty()) {
        return std::nullopt;
    }
    const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value, base);
    if (ec != std::errc{} || end != text.data() + text.size()) {
        return std::nullopt;
    }
    return value;
}

std::optional<uint64_t> parseHexBytes(std::string_view hex, std::vector<uint8_t> &out) {
    if (hex.size() % 2 != 0 || hex.size() / 2 > 32768) {
        return std::nullopt;
    }
    out.clear();
    out.reserve(hex.size() / 2);
    auto nib = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (size_t i = 0; i < hex.size(); i += 2) {
        const int a = nib(hex[i]);
        const int b = nib(hex[i + 1]);
        if (a < 0 || b < 0) {
            return std::nullopt;
        }
        out.push_back(static_cast<uint8_t>((a << 4) | b));
    }
    return out.size();
}

/* What a request says: in its address, or as JSON. */
std::optional<Fields> fieldsOf(const HttpRequest &request) {
    if (request.method == "GET") {
        return Fields(JsonObject(request.query.begin(), request.query.end()));
    }
    auto object = parseJsonObject(request.body.empty() ? "{}" : request.body);
    return object ? std::optional(Fields(std::move(*object))) : std::nullopt;
}

HttpAnswer pictureAnswer(std::string_view bytes) {
    const auto image = readPicture({reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size()});
    if (!image) {
        return refuse(500, "picture_gone", "The picture could not be read.");
    }
    return {.body = writePng(*image), .type = "image/png", .staysSame = true};
}

} // namespace

MenuApi::MenuApi(const Process &process, uint64_t box, uint16_t port, std::chrono::milliseconds patience)
    : process_(process), box_(box), port_(port), patience_(patience) {}

uint32_t MenuApi::readNumber(size_t place) const {
    return process_.read<uint32_t>(box_ + place).value_or(0);
}

template <typename T> bool MenuApi::write(size_t place, const T &value) const {
    return process_.write(box_ + place, bytesOf(value));
}

void MenuApi::poll() {
    openOrClose();
    if (!server_) {
        return;
    }
    server_->poll();
    takeAnswer();
    passEvents();
    askNext();
}

void MenuApi::openOrClose() {
    const bool isAllowed = readNumber(offsetof(ApiBox, isAllowed)) != 0;
    if (isAllowed == server_.has_value()) {
        return;
    }
    if (isAllowed) {
        asked_ = readNumber(offsetof(ApiBox, asked));
        server_.emplace(port_, [this](const HttpRequest &request) { return handle(request); });
        log(server_->port() != 0 ? "api: open on port " : "api: could not open port ", port_);
        return;
    }
    server_.reset();
    jobs_.clear();
    isAsking_ = false;
    wantsMenu_ = false;
    listeners_ = 0;
    static_cast<void>(write(offsetof(ApiBox, listeners), listeners_));
    log("api: closed");
}

std::optional<HttpAnswer> MenuApi::handle(const HttpRequest &request) {
    if (request.method == "OPTIONS") {
        return HttpAnswer{.body = "{}"}; /* a browser asks whether the page may */
    }
    const auto *const route = std::ranges::find(routes, request.path, &Route::path);
    if (route == std::end(routes)) {
        return refuse(404, "bad_request", "There is no such request.");
    }
    if (route->method != request.method) {
        return refuse(405, "bad_request", "This request needs " + std::string(route->method) + ".");
    }
    if (request.path == "/v1/info") {
        return info();
    }
    if (request.path == "/v1/events") {
        wantsMenu_ = true;
        return HttpAnswer{.isStream = true};
    }
    const auto fields = fieldsOf(request);
    if (route->call == Call::CallNative) {
        if (!fields || !fields->has("handler")) {
            return refuse(400, "bad_request", "call needs a handler.");
        }
        const auto *handlerText = std::get_if<std::string>(&fields->object().at("handler"));
        if (!handlerText) {
            return refuse(400, "bad_request", "handler must be a text.");
        }
        const auto target = parseWord(*handlerText);
        if (!target || *target == 0) {
            return refuse(400, "bad_request", "handler is not an address.");
        }
        ApiBox::Request req = {.call = Call::CallNative};
        req.nativeTarget = *target;
        if (fields->has("args")) {
            const auto *argText = std::get_if<std::string>(&fields->object().at("args"));
            if (!argText) {
                return refuse(400, "bad_request", "args must be a text.");
            }
            std::string_view rest(*argText);
            while (!rest.empty()) {
                const size_t sep = rest.find_first_of(" ,\t\n");
                const std::string_view token = rest.substr(0, sep);
                rest = (sep == std::string_view::npos) ? std::string_view{} : rest.substr(sep + 1);
                if (token.empty()) {
                    continue;
                }
                if (req.nativeArgCount >= ApiBox::Request::mostNativeArgs - 1) {
                    return refuse(400, "bad_request", "too many native arguments.");
                }
                if (token == "me" || token == "ME") {
                    req.nativeArgs[req.nativeArgCount++] = ApiBox::Request::meMagic;
                    req.nativeArgs[req.nativeArgCount++] = 0;
                } else if (token == "buf" || token == "BUF" || token.starts_with("buf+") || token.starts_with("BUF+")) {
                    uint64_t off = 0;
                    if (token.size() > 4) {
                        const auto parsed = parseWord(token.substr(4));
                        if (!parsed || *parsed > 0xffff) {
                            return refuse(400, "bad_request", "bad buffer offset.");
                        }
                        off = *parsed;
                    }
                    req.nativeArgs[req.nativeArgCount++] = ApiBox::Request::bufMagic | off;
                } else {
                    const auto value = parseWord(token);
                    if (!value) {
                        return refuse(400, "bad_request", "bad argument word: " + std::string(token));
                    }
                    req.nativeArgs[req.nativeArgCount++] = *value;
                }
            }
        }
        std::vector<uint8_t> bytes;
        if (fields->has("buf")) {
            const auto *hexText = std::get_if<std::string>(&fields->object().at("buf"));
            if (!hexText || !parseHexBytes(*hexText, bytes)) {
                return refuse(400, "bad_request", "buf must be an even hex string up to 32768 bytes.");
            }
        }
        req.callDataLength = static_cast<uint32_t>(bytes.size());
        if (!bytes.empty()) {
            static_cast<void>(process_.write(box_ + offsetof(ApiBox, callData), std::span<const uint8_t>(bytes)));
        } else {
            uint8_t zeros[4096] = {};
            for (size_t at = 0; at < sizeof(ApiBox::callData); at += sizeof zeros) {
                static_cast<void>(process_.write(box_ + offsetof(ApiBox, callData) + at, std::span<const uint8_t>(zeros, sizeof zeros)));
            }
        }
        return enqueue(request.ticket, req);
    }
    const auto forCore = fields ? requestFor(route->call, *fields) : std::nullopt;
    if (!forCore) {
        return refuse(400, "bad_request", "Something is missing in this request, or not of the right kind.");
    }
    return enqueue(request.ticket, *forCore);
}

HttpAnswer MenuApi::info() const {
    const bool isInGame = readNumber(offsetof(ApiBox, isInGame)) != 0;
    return {.body = R"({"api":1,"menu":)" + quoted(version::menuName) + R"(,"version":)" + quoted(version::menu) +
                    R"(,"base":)" + quoted(version::base) + R"(,"build":)" + quoted(version::build) + R"(,"inGame":)" +
                    (isInGame ? "true" : "false") + R"(,"frames":{"game":)" +
                    std::to_string(readNumber(offsetof(ApiBox, gameFrames))) + R"(,"menu":)" +
                    std::to_string(readNumber(offsetof(ApiBox, menuFrames))) + "}}"};
}

std::optional<HttpAnswer> MenuApi::enqueue(uint32_t ticket, const ApiBox::Request &request) {
    if (jobs_.size() >= mostJobs) {
        return refuse(503, "busy", "Too many requests wait.");
    }
    jobs_.push_back({.ticket = ticket, .request = request});
    return std::nullopt;
}

/* The number comes last, so that the core does not see half a request. */
void MenuApi::askNext() {
    if (isAsking_ || jobs_.empty()) {
        return;
    }
    jobs_.front().request.number = ++asked_;
    isAsking_ = write(offsetof(ApiBox, request), jobs_.front().request) && write(offsetof(ApiBox, asked), asked_);
    deadline_ = Clock::now() + patience_;
}

void MenuApi::takeAnswer() {
    if (!isAsking_) {
        return;
    }
    if (readNumber(offsetof(ApiBox, answered)) != asked_) {
        if (Clock::now() >= deadline_) {
            /* The core would still do it after the pause menu, when nobody expects it any more. */
            static_cast<void>(write(offsetof(ApiBox, request), ApiBox::Request{}));
            finish(refuse(503, "busy", "The game did not answer. It may be in its pause menu."));
        }
        return;
    }
    const uint32_t length = std::min<uint32_t>(readNumber(offsetof(ApiBox, length)), ApiBox::answerSize);
    std::string text(length, '\0');
    const std::span bytes(reinterpret_cast<uint8_t *>(text.data()), text.size());
    if (process_.readBytes(box_ + offsetof(ApiBox, answer), bytes)) {
        const auto status = static_cast<int32_t>(readNumber(offsetof(ApiBox, status)));
        const bool isPicture = jobs_.front().request.call == Call::Picture && status == 200;
        finish(isPicture ? pictureAnswer(text) : HttpAnswer{.status = status, .body = std::move(text)});
    }
}

void MenuApi::finish(const HttpAnswer &answer) {
    const uint32_t ticket = jobs_.front().ticket;
    jobs_.pop_front();
    isAsking_ = false;
    if (ticket != 0) {
        server_->answerLater(ticket, answer);
    } else if (answer.status == 200) {
        server_->sendEvent("menu", answer.body);
    } else {
        wantsMenu_ = true;
    }
}

/* An event without text says that the menu changed. What follows waits until the listeners know how it looks now. */
void MenuApi::passEvents() {
    const auto listeners = static_cast<uint32_t>(server_->streams());
    if (listeners != listeners_ && write(offsetof(ApiBox, listeners), listeners)) {
        listeners_ = listeners;
    }
    const uint32_t written = readNumber(offsetof(ApiBox, eventsWritten));
    if (listeners_ == 0) {
        eventsRead_ = written;
        wantsMenu_ = false;
    }
    const auto isOurs = [](const Job &job) { return job.ticket == 0; };
    if (wantsMenu_ && std::ranges::none_of(jobs_, isOurs)) {
        wantsMenu_ = false;
        jobs_.push_back({.request = {.call = Call::Menu}});
    }
    while (eventsRead_ != written && !wantsMenu_ && std::ranges::none_of(jobs_, isOurs)) {
        const uint64_t place = offsetof(ApiBox, events) + ((eventsRead_ % ApiBox::eventCount) * sizeof(ApiBox::Event));
        const auto event = process_.read<ApiBox::Event>(box_ + place);
        if (!event) {
            break;
        }
        eventsRead_++;
        if (event->json[0] == '\0') {
            wantsMenu_ = true;
        } else {
            server_->sendEvent(event->name, event->json);
        }
    }
    static_cast<void>(write(offsetof(ApiBox, eventsRead), eventsRead_));
}

} // namespace ol::loader
