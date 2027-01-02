#include "ol_loader/picture_fit.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace ol::loader {

namespace {

using Light = std::array<float, 3>;

/* Which pixels of a line one new pixel is made of, and how much of each. */
struct Mix {
    uint32_t first = 0;
    std::vector<float> parts;
};

/* For all new pixels of a line that takes `length` old ones from `start` on. The parts get less towards both ends. */
std::vector<Mix> mixesOf(float start, float length, uint32_t oldSize, uint32_t newSize) {
    const float step = length / static_cast<float>(newSize);
    const float reach = std::max(step, 1.0F);
    const auto last = static_cast<float>(oldSize - 1);
    std::vector<Mix> mixes(newSize);
    for (uint32_t i = 0; i < newSize; i++) {
        const float middle = start + ((static_cast<float>(i) + 0.5F) * step) - 0.5F;
        const auto from = static_cast<uint32_t>(std::clamp(std::ceil(middle - reach), 0.0F, last));
        const auto to = static_cast<uint32_t>(std::clamp(std::floor(middle + reach), 0.0F, last));
        Mix &mix = mixes[i];
        mix.first = from;
        float sum = 0.0F;
        for (uint32_t pixel = from; pixel <= to; pixel++) {
            const float part = std::max(1.0F - (std::abs(static_cast<float>(pixel) - middle) / reach), 0.0F);
            mix.parts.push_back(part);
            sum += part;
        }
        for (float &part : mix.parts) {
            part = sum > 0.0F ? part / sum : 1.0F / static_cast<float>(mix.parts.size());
        }
    }
    return mixes;
}

/* `at` gives the old pixel with a number. */
template <typename At> Light mixed(const Mix &mix, const At &at) {
    Light sum = {};
    for (uint32_t i = 0; i < mix.parts.size(); i++) {
        const Light light = at(mix.first + i);
        for (size_t channel = 0; channel < sum.size(); channel++) {
            sum[channel] += light[channel] * mix.parts[i];
        }
    }
    return sum;
}

Light over(const Color &color, const Light &background) {
    const float opacity = static_cast<float>(color[3]) / 255.0F;
    Light light = {};
    for (size_t channel = 0; channel < light.size(); channel++) {
        light[channel] = (static_cast<float>(color[channel]) * opacity) + (background[channel] * (1.0F - opacity));
    }
    return light;
}

} // namespace

std::vector<uint8_t> fitPicture(const Image &image, uint32_t width, uint32_t height, uint32_t background) {
    const auto oldWidth = static_cast<float>(image.width);
    const auto oldHeight = static_cast<float>(image.height);
    const float shape = static_cast<float>(width) / static_cast<float>(height);
    const float usedWidth = std::min(oldWidth, oldHeight * shape);
    const float usedHeight = std::min(oldHeight, oldWidth / shape);
    const std::vector<Mix> across = mixesOf((oldWidth - usedWidth) / 2, usedWidth, image.width, width);
    const std::vector<Mix> down = mixesOf((oldHeight - usedHeight) / 2, usedHeight, image.height, height);

    const Light behind = {
        static_cast<float>((background >> 16U) & 0xffU),
        static_cast<float>((background >> 8U) & 0xffU),
        static_cast<float>(background & 0xffU),
    };
    const uint32_t firstRow = down.front().first;
    const uint32_t rows = down.back().first + static_cast<uint32_t>(down.back().parts.size()) - firstRow;
    std::vector<Light> narrow; /* the rows that are used, with the new width */
    narrow.reserve(size_t{rows} * width);
    for (uint32_t y = 0; y < rows; y++) {
        const Color *const row = &image.pixels[size_t{firstRow + y} * image.width];
        for (const Mix &mix : across) {
            narrow.push_back(mixed(mix, [&](uint32_t x) { return over(row[x], behind); }));
        }
    }

    std::vector<uint8_t> out;
    out.reserve(size_t{width} * height * behind.size());
    for (const Mix &mix : down) {
        for (uint32_t x = 0; x < width; x++) {
            const Light light = mixed(mix, [&](uint32_t y) { return narrow[(size_t{y - firstRow} * width) + x]; });
            for (const float channel : light) {
                out.push_back(static_cast<uint8_t>(std::lround(std::clamp(channel, 0.0F, 255.0F))));
            }
        }
    }
    return out;
}

} // namespace ol::loader
