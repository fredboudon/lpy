// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <iosfwd>
#include <string>
#include <string_view>

namespace lpy::cpp::detail {

struct SourceModel;

inline std::string ruleSymbol(std::size_t index) { return "lpy_rule_" + std::to_string(index); }
inline std::string scaleSymbol(std::size_t index) { return "lpy_scale_" + std::to_string(index); }
inline std::string groupSymbol(std::size_t index) { return "lpy_group_" + std::to_string(index); }
inline std::string numericSymbol(std::size_t index) { return "lpy_numeric_" + std::to_string(index); }
inline std::string constraintSymbol(std::size_t index) { return "lpy_constraint_" + std::to_string(index); }
inline std::string fixedValueSymbol(std::size_t index) { return "lpy_fixed_" + std::to_string(index); }

inline constexpr const char* hookNames[] = {
    "Start", "End", "StartEach", "EndEach", "PostDraw", "StartInterpretation", "EndInterpretation"
};

void writeSource(std::ostream& output, const SourceModel& model, std::string_view sourceLabel);

} // namespace lpy::cpp::detail
