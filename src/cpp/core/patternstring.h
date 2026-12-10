// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "axialsequence.h"
#include <cstddef>
#include <string>
#include <vector>

namespace lpy::core {

template<class PatternModule, class IndexError = std::out_of_range>
class PatternString : public AxialSequence<PatternModule, IndexError> {
    using Storage = AxialSequence<PatternModule, IndexError>;
public:
    using Storage::Storage;

    std::vector<std::string> getVarNames() const {
        std::vector<std::string> names;
        for (const auto& module : *this) {
            const auto captures = module.getVarNames();
            names.insert(names.end(), captures.begin(), captures.end());
        }
        return names;
    }

    std::size_t getVarNb() const {
        std::size_t count = 0;
        for (const auto& module : *this) count += module.getVarNb();
        return count;
    }

    void setUnnamedVariables() {
        for (auto& module : *this) module.setUnnamedVariables();
    }

    void setUnnamedVariable(std::size_t capture) {
        for (auto& module : *this) {
            const auto count = module.getVarNb();
            if (capture < count) {
                module.setUnnamedVariable(capture);
                return;
            }
            capture -= count;
        }
    }

    std::vector<std::size_t> getFirstClassId() const {
        for (auto it = this->begin(); it != this->end(); ++it)
            if (!it->isGetIterator()) return it->getFirstClassId();
        return {};
    }

    std::vector<std::size_t> getLastClassId() const {
        for (auto it = this->rbegin(); it != this->rend(); ++it)
            if (!it->isGetIterator()) return it->getLastClassId();
        return {};
    }

    std::string str() const {
        std::string text;
        for (const auto& module : *this) text += module.str();
        return text;
    }

    std::string repr() const {
        std::string text = "PatternString(";
        for (const auto& module : *this) text += module.repr();
        return text + ')';
    }
};

} // namespace core
