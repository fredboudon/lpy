// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../axialtree.h"
#include <cstdint>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <string_view>

namespace lpy::core::render {

// The caller chooses scalar spelling (e.g. Python's repr). The layout knows
// how to read a field, including objects with backend-specific display methods.
struct TextFormat {
    std::string (*boolean)(bool, bool);
    std::string (*integer)(std::int64_t, bool);
    std::string (*unsignedInteger)(std::uint64_t, bool);
    std::string (*real)(double, bool);
    std::string (*text)(std::string_view, bool);
};

inline const TextFormat& defaultTextFormat() {
    static const TextFormat format{
        [](bool value, bool) { return std::string(value ? "true" : "false"); },
        [](std::int64_t value, bool) { return std::to_string(value); },
        [](std::uint64_t value, bool) { return std::to_string(value); },
        [](double value, bool) {
            std::ostringstream stream;
            stream.imbue(std::locale::classic());
            stream << std::setprecision(std::numeric_limits<double>::max_digits10) << value;
            return stream.str();
        },
        [](std::string_view value, bool repr) {
            if (!repr) return std::string(value);
            std::ostringstream stream;
            stream << std::quoted(std::string(value));
            return stream.str();
        }
    };
    return format;
}

inline std::string formatModule(const ParamModule& module, const TextFormat& format, bool repr) {
    return module.format([&](std::size_t i) { return module.formatField(i, format, repr); });
}

inline std::string formatTree(AxialTree::const_iterator first, AxialTree::const_iterator last,
                              const TextFormat& format, bool repr = false) {
    std::string result = repr ? "AxialTree(" : "";
    for (; first != last; ++first) result += formatModule(*first, format, repr);
    if (repr) result += ')';
    return result;
}

inline std::string formatTree(const AxialTree& tree, bool repr = false) {
    return formatTree(tree.begin(), tree.end(), defaultTextFormat(), repr);
}

} // namespace lpy::core::render
