#pragma once
#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string_view>

namespace Vina::Random {
// Stateless, portable mixing. No shared PRNG state, locks, or allocations on
// the evaluation thread. The upper 53 bits map exactly into a double in [0,1).
inline std::uint64_t Mix(std::uint64_t value) noexcept {
    value += 0x9e3779b97f4a7c15ULL;
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
    return value ^ (value >> 31);
}
inline double Unit(std::uint64_t seed) noexcept {
    return static_cast<double>(Mix(seed) >> 11) * 0x1.0p-53;
}
inline std::uint64_t Name(std::wstring_view text) noexcept {
    std::uint64_t hash = 0xcbf29ce484222325ULL;
    for (const auto value : text) { hash ^= static_cast<std::uint64_t>(value); hash *= 0x100000001b3ULL; }
    return hash;
}
inline std::uint64_t Seed(double value) {
    if (!std::isfinite(value)) throw std::runtime_error("random seed must be finite");
    return std::bit_cast<std::uint64_t>(value == 0 ? 0.0 : value);
}
inline std::uint64_t NewSeed() noexcept {
    static std::atomic<std::uint64_t> serial{static_cast<std::uint64_t>(
        std::chrono::steady_clock::now().time_since_epoch().count())};
    return Mix(serial.fetch_add(1, std::memory_order_relaxed));
}
inline double Range(double low, double high, std::uint64_t seed) {
    if (!std::isfinite(low) || !std::isfinite(high) || low > high)
        throw std::runtime_error("random requires a finite ordered range");
    if (low == high) return low;
    const auto unit = Unit(seed);
    // A convex combination also supports finite ranges whose difference
    // overflows. Rounding must not accidentally include the upper endpoint.
    const auto result = low * (1 - unit) + high * unit;
    return (std::min)((std::max)(result, low), std::nextafter(high, low));
}
}
