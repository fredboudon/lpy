// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <variant>

namespace lpy::core {

using RuntimeParameterValue = std::variant<bool, std::int64_t, std::uint64_t, double, std::string>;
using RuntimeParameterValues = std::map<std::string, RuntimeParameterValue>;

struct RuntimeParameterInfo {
    std::string name;
    RuntimeParameterValue defaultValue;
    RuntimeParameterValue value;
};

} // namespace lpy::core
