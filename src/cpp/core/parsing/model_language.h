// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../lpy_config.h"
#include <optional>
#include <string>
#include <string_view>

namespace lpy::core::syntax {

struct ModelLanguage {
    std::string name;
    std::size_t line;
};

// Extract the optional language and replace its header line with whitespace.
// If expected is set, reject a declaration for a different backend.
LPY_API std::optional<ModelLanguage> takeModelLanguage(std::string& source, std::string_view filename,
                                                       std::string_view expected = {});
bool isModelLanguageDirective(std::string_view line);

} // namespace lpy::core::syntax
