// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "moduleclass.h"
#include <string_view>

LPY_BEGIN_NAMESPACE
namespace core {

inline std::vector<std::size_t> keywordArgumentPositions(const ModuleClass& module, std::size_t positional,
                                                         const std::vector<std::string_view>& names)
{
    const auto count = module.getNamedParameterNb();
    std::vector<bool> assigned(count, false);
    std::vector<std::size_t> positions;
    positions.reserve(names.size());
    for (const auto name : names) {
        const auto position = module.getParameterPosition(std::string(name));
        if (position >= count)
            throw std::invalid_argument("Invalid parameter name '" + std::string(name) + "' for module '" + module.name + "'.");
        if (position < positional || assigned[position])
            throw std::invalid_argument(module.name + " got multiple values for parameter '" + std::string(name) + "'.");
        assigned[position] = true;
        positions.push_back(position);
    }
    if (positional + positions.size() < count)
        throw std::invalid_argument(module.name + " takes exactly " + std::to_string(count) +
                                    " (" + std::to_string(positional + positions.size()) + " given)");
    return positions;
}

} // namespace core
LPY_END_NAMESPACE
