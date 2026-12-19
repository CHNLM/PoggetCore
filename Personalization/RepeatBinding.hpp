#pragma once
#include "VinaStyle.hpp"

namespace PoggetCore::Personalization {
struct RepeatPlan {
    std::size_t count = 0, columns = 1;
    double stepX = 0, stepY = 0, originX = 0, originY = 0, stagger = 0;
    Instance::RepeatItem Item(std::size_t index, std::uint64_t key) const noexcept {
        const auto column = index % columns, row = index / columns;
        return {{{static_cast<double>(index), static_cast<double>(column), static_cast<double>(row),
            originX + (static_cast<double>(column) + (row % 2 ? stagger : 0)) * stepX,
            originY + static_cast<double>(row) * stepY}}, key};
    }
};
// Only metadata is compiled here. No expansion of source, nodes, or bytecode.
class RepeatBinding {
    std::array<std::size_t, 8> fields_{};
    bool grid_ = false;
public:
    static constexpr std::size_t MaxCount = 256, MaxGrid = 4096;
    RepeatBinding(const Document& document, const Block& block) {
        constexpr std::array<std::wstring_view, 8> names{L"count", L"columns", L"rows", L"stepX", L"stepY", L"originX", L"originY", L"stagger"};
        if (!block.children.empty()) throw std::runtime_error("repeat contains properties only");
        for (std::size_t i = 0; i < names.size(); ++i) fields_[i] = document.Find(block.path + L"." + std::wstring(names[i]));
        if (block.properties.size() != static_cast<std::size_t>(std::count_if(fields_.begin(), fields_.end(), [](auto id) { return id != std::wstring::npos; })))
            throw std::runtime_error("unknown repeat property");
        grid_ = fields_[0] == std::wstring::npos;
        if (grid_) {
            for (std::size_t i = 1; i <= 4; ++i) if (fields_[i] == std::wstring::npos)
                throw std::runtime_error("grid repeat requires columns, rows, stepX and stepY");
        } else if (std::any_of(fields_.begin() + 1, fields_.end(), [](auto id) { return id != std::wstring::npos; }))
            throw std::runtime_error("repeat count and grid properties are mutually exclusive");
    }
    bool Changed(const Instance& values, std::uint64_t revision) const noexcept {
        return std::any_of(fields_.begin(), fields_.end(), [&](auto id) { return id != std::wstring::npos && values.PropertyRevision(id) > revision; });
    }
    RepeatPlan Read(Instance& values) const {
        const auto read = [&](std::size_t i, double fallback = 0) {
            const auto value = Number(values.Require(fields_[i], fallback));
            if (!std::isfinite(value)) throw std::runtime_error("repeat properties must be finite numbers");
            return value;
        };
        const auto integer = [&](std::size_t i, std::size_t max) {
            const auto value = read(i);
            if (value < 0 || value > static_cast<double>(max) || std::floor(value) != value)
                throw std::runtime_error("repeat count/dimensions must be bounded nonnegative integers");
            return static_cast<std::size_t>(value);
        };
        RepeatPlan result;
        if (!grid_) { result.count = integer(0, MaxCount); result.columns = (std::max)(std::size_t{1}, result.count); return result; }
        const auto columns = integer(1, MaxGrid), rows = integer(2, MaxGrid);
        // Division checks the product without overflow. An empty grid is a
        // valid empty layer, but its other fields must still be well formed.
        if (columns && rows > MaxGrid / columns) throw std::runtime_error("grid repeat exceeds 4096 passes");
        result.count = columns * rows; result.columns = (std::max)(std::size_t{1}, columns);
        result.stepX = read(3); result.stepY = read(4); result.originX = read(5); result.originY = read(6); result.stagger = read(7);
        if (result.stepX <= 0 || result.stepY <= 0 || result.stepX > 32768 || result.stepY > 32768 ||
            std::abs(result.originX) > 32768 || std::abs(result.originY) > 32768 || result.stagger < 0 || result.stagger > 1)
            throw std::runtime_error("invalid grid step, origin or stagger");
        if (result.count) {
            const auto maxX = result.originX + (static_cast<double>(columns - 1) + (rows > 1 ? result.stagger : 0)) * result.stepX;
            const auto maxY = result.originY + static_cast<double>(rows - 1) * result.stepY;
            if (maxX > 32768 || maxY > 32768) throw std::runtime_error("grid coordinates exceed 32768 DIP");
        }
        return result;
    }
};
}
