#pragma once
#include <cstddef>
#include <cstdint>
#include <array>

namespace PoggetCore::Personalization {
enum class BlendMode : unsigned char { Normal, Multiply, LinearDodge };
struct GradientStop {
    float position = 0, opacity = 1;
    std::uint32_t color = 0;
    bool operator==(const GradientStop&) const = default;
};
// Coordinates are relative to the element's bounds, independent of DPI.
struct Gradient {
    static constexpr std::size_t MaxStops = 16;
    std::array<GradientStop, MaxStops> stops{};
    std::size_t count = 0;
    bool radial = false;
    float x1 = 0, y1 = 0, x2 = 1, y2 = 0;
    bool operator==(const Gradient&) const = default;
};

}
