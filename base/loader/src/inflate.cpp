#include "ol_loader/inflate.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <vector>

/* The format is in RFC 1950 and RFC 1951. Nothing that the data says is trusted: every length, distance and code is
 * checked before it is used. */

namespace ol::loader {

namespace {

constexpr uint32_t longestCode = 15;
constexpr uint32_t endOfBlock = 256;

/* Gives zeros after the end of the data, and remembers that. */
class BitReader {
  public:
    explicit BitReader(std::span<const uint8_t> bytes) : bytes_(bytes) {}

    uint32_t peek(uint32_t size) {
        constexpr uint32_t mostWaiting = 56;
        while (waiting_ <= mostWaiting && place_ < bytes_.size()) {
            bits_ |= uint64_t{bytes_[place_++]} << waiting_;
            waiting_ += 8;
        }
        return static_cast<uint32_t>(bits_ & ((uint64_t{1} << size) - 1));
    }

    void skip(uint32_t size) {
        if (size > waiting_) {
            isOver_ = true;
            size = waiting_;
        }
        bits_ = size < 64 ? bits_ >> size : 0;
        waiting_ -= size;
    }

    uint32_t take(uint32_t size) {
        const uint32_t value = peek(size);
        skip(size);
        return value;
    }

    void goToNextByte() { skip(waiting_ % 8); }

    [[nodiscard]] bool isOver() const { return isOver_; }

  private:
    std::span<const uint8_t> bytes_;
    size_t place_ = 0;
    uint64_t bits_ = 0;
    uint32_t waiting_ = 0; /* how many of them there are */
    bool isOver_ = false;
};

/* A Huffman code. The table has an entry for all that the next bits can be. */
class Code {
  public:
    /* From the length of the code of each symbol, 0 for one that is not used. */
    static std::optional<Code> of(std::span<const uint8_t> lengths) {
        std::array<uint32_t, longestCode + 1> counts = {};
        Code code;
        for (const uint8_t length : lengths) {
            counts[length]++;
            code.bits_ = std::max<uint32_t>(code.bits_, length);
        }
        counts[0] = 0;
        std::array<uint32_t, longestCode + 2> next = {};
        for (uint32_t length = 1; length <= longestCode; length++) {
            next[length + 1] = (next[length] + counts[length]) << 1U;
            if (next[length] + counts[length] > (1U << length)) {
                return std::nullopt;
            }
        }
        code.table_.resize(size_t{1} << code.bits_);
        for (uint32_t symbol = 0; symbol < lengths.size(); symbol++) {
            const uint32_t length = lengths[symbol];
            if (length > 0) {
                code.add(symbol, length, next[length]++);
            }
        }
        return code;
    }

    /* Nothing for bits that are no code. */
    std::optional<uint32_t> read(BitReader &bits) const {
        const uint16_t entry = table_[bits.peek(bits_)];
        bits.skip(entry & lengthMask);
        return entry != 0 ? std::optional<uint32_t>(entry >> lengthBits) : std::nullopt;
    }

  private:
    static constexpr uint32_t lengthBits = 4;
    static constexpr uint32_t lengthMask = (1U << lengthBits) - 1;

    /* The data has the highest bit of a code first. */
    void add(uint32_t symbol, uint32_t length, uint32_t code) {
        uint32_t place = 0;
        for (uint32_t bit = 0; bit < length; bit++) {
            place |= ((code >> bit) & 1U) << (length - 1 - bit);
        }
        for (; place < table_.size(); place += 1U << length) {
            table_[place] = static_cast<uint16_t>((symbol << lengthBits) | length);
        }
    }

    uint32_t bits_ = 0; /* of the longest code */
    std::vector<uint16_t> table_;
};

struct Codes {
    Code symbols;
    Code distances;
};

std::optional<Codes> codesOf(std::span<const uint8_t> symbols, std::span<const uint8_t> distances) {
    std::optional<Code> ofSymbols = Code::of(symbols);
    std::optional<Code> ofDistances = Code::of(distances);
    if (!ofSymbols || !ofDistances) {
        return std::nullopt;
    }
    return Codes{.symbols = std::move(*ofSymbols), .distances = std::move(*ofDistances)};
}

std::optional<Codes> usualCodes() {
    std::array<uint8_t, 288> symbols = {};
    std::fill_n(symbols.begin(), 144, uint8_t{8});
    std::fill_n(symbols.begin() + 144, 112, uint8_t{9});
    std::fill_n(symbols.begin() + 256, 24, uint8_t{7});
    std::fill_n(symbols.begin() + 280, 8, uint8_t{8});
    std::array<uint8_t, 32> distances = {};
    distances.fill(5);
    return codesOf(symbols, distances);
}

/* The block starts with its own codes, which are packed too. */
std::optional<Codes> readCodes(BitReader &bits) {
    constexpr std::array<uint8_t, 19> order = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    constexpr uint32_t mostSymbols = 286;
    constexpr uint32_t mostDistances = 30;
    const uint32_t symbolCount = bits.take(5) + 257;
    const uint32_t distanceCount = bits.take(5) + 1;
    const uint32_t orderCount = bits.take(4) + 4;
    if (symbolCount > mostSymbols || distanceCount > mostDistances) {
        return std::nullopt;
    }
    std::array<uint8_t, order.size()> ofLengths = {};
    for (uint32_t i = 0; i < orderCount; i++) {
        ofLengths[order[i]] = static_cast<uint8_t>(bits.take(3));
    }
    const std::optional<Code> code = Code::of(ofLengths);
    if (!code) {
        return std::nullopt;
    }
    std::array<uint8_t, mostSymbols + mostDistances> lengths = {};
    const uint32_t all = symbolCount + distanceCount;
    for (uint32_t i = 0; i < all;) {
        const std::optional<uint32_t> symbol = code->read(bits);
        if (!symbol || bits.isOver()) {
            return std::nullopt;
        }
        if (*symbol < 16) {
            lengths[i++] = static_cast<uint8_t>(*symbol);
            continue;
        }
        if (*symbol == 16 && i == 0) {
            return std::nullopt;
        }
        const uint8_t length = *symbol == 16 ? lengths[i - 1] : 0;
        const uint32_t times =
            *symbol == 16 ? bits.take(2) + 3 : (*symbol == 17 ? bits.take(3) + 3 : bits.take(7) + 11);
        if (times > all - i) {
            return std::nullopt;
        }
        std::fill_n(lengths.begin() + i, times, length);
        i += times;
    }
    const std::span<const uint8_t> used(lengths);
    return codesOf(used.first(symbolCount), used.subspan(symbolCount, distanceCount));
}

class Inflater {
  public:
    Inflater(std::span<const uint8_t> packed, std::span<uint8_t> out) : bits_(packed), out_(out) {}

    bool run() {
        if (!readHeader()) {
            return false;
        }
        bool isLast = false;
        while (!isLast) {
            isLast = bits_.take(1) != 0;
            if (!readBlock(bits_.take(2)) || bits_.isOver()) {
                return false;
            }
        }
        return size_ == out_.size() && isChecksumRight();
    }

  private:
    enum Kind : uint8_t { Plain, UsualCodes, OwnCodes };

    bool readHeader() {
        constexpr uint32_t deflate = 8;
        constexpr uint32_t largestWindow = 7;
        const uint32_t method = bits_.take(8);
        const uint32_t flags = bits_.take(8);
        const bool hasDictionary = (flags & 0x20U) != 0;
        return (method & 0xfU) == deflate && method >> 4U <= largestWindow && ((method << 8U) | flags) % 31 == 0 &&
               !hasDictionary;
    }

    bool readBlock(uint32_t kind) {
        switch (kind) {
        case Plain:
            return readPlain();
        case UsualCodes:
            return readPacked(usualCodes());
        case OwnCodes:
            return readPacked(readCodes(bits_));
        default:
            return false;
        }
    }

    bool readPlain() {
        bits_.goToNextByte();
        const uint32_t length = bits_.take(16);
        const uint32_t inverse = bits_.take(16);
        if ((length ^ inverse) != 0xffff || length > out_.size() - size_) {
            return false;
        }
        for (uint32_t i = 0; i < length; i++) {
            out_[size_++] = static_cast<uint8_t>(bits_.take(8));
        }
        return true;
    }

    bool readPacked(const std::optional<Codes> &codes) {
        while (codes && !bits_.isOver()) {
            const std::optional<uint32_t> symbol = codes->symbols.read(bits_);
            if (!symbol) {
                return false;
            }
            if (*symbol == endOfBlock) {
                return true;
            }
            if (*symbol > endOfBlock) {
                if (!copy(*symbol - endOfBlock - 1, codes->distances)) {
                    return false;
                }
            } else if (size_ < out_.size()) {
                out_[size_++] = static_cast<uint8_t>(*symbol);
            } else {
                return false;
            }
        }
        return false;
    }

    /* Repeats a part of what is there already. The two may overlap. */
    bool copy(uint32_t lengthSymbol, const Code &distances) {
        struct Step {
            uint16_t first;
            uint8_t bits; /* what comes on top is in so many more */
        };
        static constexpr std::array<Step, 29> lengthSteps = {{
            {3, 0},  {4, 0},  {5, 0},  {6, 0},   {7, 0},   {8, 0},   {9, 0},   {10, 0},  {11, 1},  {13, 1},
            {15, 1}, {17, 1}, {19, 2}, {23, 2},  {27, 2},  {31, 2},  {35, 3},  {43, 3},  {51, 3},  {59, 3},
            {67, 4}, {83, 4}, {99, 4}, {115, 4}, {131, 5}, {163, 5}, {195, 5}, {227, 5}, {258, 0},
        }};
        static constexpr std::array<Step, 30> distanceSteps = {{
            {1, 0},     {2, 0},     {3, 0},     {4, 0},      {5, 1},      {7, 1},      {9, 2},     {13, 2},
            {17, 3},    {25, 3},    {33, 4},    {49, 4},     {65, 5},     {97, 5},     {129, 6},   {193, 6},
            {257, 7},   {385, 7},   {513, 8},   {769, 8},    {1025, 9},   {1537, 9},   {2049, 10}, {3073, 10},
            {4097, 11}, {6145, 11}, {8193, 12}, {12289, 12}, {16385, 13}, {24577, 13},
        }};
        if (lengthSymbol >= lengthSteps.size()) {
            return false;
        }
        const Step &lengthStep = lengthSteps[lengthSymbol];
        const uint32_t length = lengthStep.first + bits_.take(lengthStep.bits);
        const std::optional<uint32_t> distanceSymbol = distances.read(bits_);
        if (!distanceSymbol || *distanceSymbol >= distanceSteps.size()) {
            return false;
        }
        const Step &distanceStep = distanceSteps[*distanceSymbol];
        const uint32_t distance = distanceStep.first + bits_.take(distanceStep.bits);
        if (distance > size_ || length > out_.size() - size_) {
            return false;
        }
        for (uint32_t i = 0; i < length; i++, size_++) {
            out_[size_] = out_[size_ - distance];
        }
        return true;
    }

    bool isChecksumRight() {
        constexpr uint32_t prime = 65521;
        constexpr size_t mostWithoutOverflow = 5552;
        uint32_t low = 1;
        uint32_t high = 0;
        for (size_t start = 0; start < out_.size(); start += mostWithoutOverflow) {
            for (const uint8_t byte : out_.subspan(start, std::min(mostWithoutOverflow, out_.size() - start))) {
                low += byte;
                high += low;
            }
            low %= prime;
            high %= prime;
        }
        bits_.goToNextByte();
        uint32_t expected = 0;
        for (int32_t i = 0; i < 4; i++) {
            expected = (expected << 8U) | bits_.take(8);
        }
        return !bits_.isOver() && expected == ((high << 16U) | low);
    }

    BitReader bits_;
    std::span<uint8_t> out_;
    size_t size_ = 0; /* of what is there already */
};

} // namespace

bool inflate(std::span<const uint8_t> packed, std::span<uint8_t> out) {
    return Inflater(packed, out).run();
}

} // namespace ol::loader
