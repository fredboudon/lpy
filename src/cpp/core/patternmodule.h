// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "module.h"
#include "../global.h"
#include <algorithm>
#include <optional>

LPY_BEGIN_NAMESPACE
namespace core {

class PatternVariable {
public:
    explicit PatternVariable(std::string name = {}) : name_(std::move(name)) {}

    const std::string& name() const { return name_; }
    void setName(const std::string& name) { name_ = name; }
    std::string varname() const { return name_.substr(prefixSize()); }
    bool isNamed() const {
        const auto prefix = prefixSize();
        return !name_.empty() && (prefix == name_.size() || name_[prefix] != '-');
    }
    bool isArgs() const { return prefixSize() == 1; }
    bool isKwds() const { return prefixSize() == 2; }
    void setUnnamed() { name_ = name_.substr(0, prefixSize()) + '-'; }
    bool operator==(const PatternVariable& other) const { return name_ == other.name_; }

private:
    std::string name_;

    std::size_t prefixSize() const {
        if (name_.empty() || name_.front() != '*') return 0;
        return name_.size() > 1 && name_[1] == '*' ? 2 : 1;
    }
};

// Access exposes the stored subpattern (const and mutable) and the optional
// class ID used to index a module-capture rule.
template<class Storage, class Access>
class PatternModule : public Storage {
public:
    using Storage::Storage;

    std::vector<std::string> getVarNames() const {
        std::vector<std::string> names;
        if (this->isRE()) {
            visitSubpatterns(*this, [&](const auto& pattern) {
                const auto nestedNames = pattern.getVarNames();
                names.insert(names.end(), nestedNames.begin(), nestedNames.end());
                return false;
            });
        } else {
            for (std::size_t index = 0; index < captureSlots(); ++index) {
                const auto& variable = this->getAt(index);
                if (this->isGetModule() || variable.isNamed()) names.push_back(variable.varname());
            }
        }
        return names;
    }

    std::size_t getVarNb() const {
        std::size_t count = 0;
        if (this->isRE()) {
            visitSubpatterns(*this, [&](const auto& pattern) {
                count += pattern.getVarNb();
                return false;
            });
        } else {
            for (std::size_t index = 0; index < captureSlots(); ++index)
                count += this->getAt(index).isNamed();
        }
        return count;
    }

    void setUnnamedVariables() {
        if (this->isRE()) {
            visitSubpatterns(*this, [](auto& pattern) {
                pattern.setUnnamedVariables();
                return false;
            });
        } else {
            for (std::size_t index = 0; index < captureSlots(); ++index) {
                auto& variable = this->getAt(index);
                if (variable.isNamed()) variable.setUnnamed();
            }
        }
    }

    void setUnnamedVariable(std::size_t capture) {
        if (this->isRE()) {
            visitSubpatterns(*this, [&](auto& pattern) {
                const auto count = pattern.getVarNb();
                if (capture < count) {
                    pattern.setUnnamedVariable(capture);
                    return true;
                }
                capture -= count;
                return false;
            });
        } else {
            for (std::size_t index = 0; index < captureSlots(); ++index) {
                auto& variable = this->getAt(index);
                if (variable.isNamed() && capture-- == 0) {
                    variable.setUnnamed();
                    return;
                }
            }
        }
    }

    std::vector<std::size_t> getFirstClassId() const { return getBorderClassId(eForward); }
    std::vector<std::size_t> getLastClassId() const { return getBorderClassId(eBackward); }
    std::vector<std::size_t> getBorderClassId(eDirection direction = eForward) const {
        if (this->isRE()) {
            std::vector<std::size_t> classes;
            visitSubpatterns(*this, [&](const auto& pattern) {
                const auto border = direction == eForward ? pattern.getFirstClassId() : pattern.getLastClassId();
                classes.insert(classes.end(), border.begin(), border.end());
                return false;
            });
            return classes;
        }
        if (this->isGetModule()) {
            if (this->size() > 1) {
                if (const auto captured = Access::capturedClassId(this->getAt(1))) return {*captured};
            }
            return {ModuleClassTable::get().getClass("*")->getId()};
        }
        return {this->getClassId()};
    }

private:
    std::size_t captureSlots() const {
        return this->isGetModule() ? std::min<std::size_t>(1, this->size()) : this->size();
    }

    template<class Pattern, class Visitor>
    static void visitSubpatterns(Pattern& module, Visitor visit) {
        const auto count = module.isRepExp() ? std::min<std::size_t>(1, module.size()) : module.size();
        for (std::size_t index = 0; index < count; ++index) {
            if (auto* subpattern = Access::subpattern(module.getAt(index)); subpattern && visit(*subpattern))
                return;
        }
    }
};

} // namespace core
LPY_END_NAMESPACE
