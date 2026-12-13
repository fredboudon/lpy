// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "module.h"
#include "global.h"
#include <unordered_map>

namespace lpy::core {

struct ModuleFilter {
    virtual ~ModuleFilter() = default;
    virtual bool isIgnored(const Module&) const = 0;
};

// The backend supplies tokens and the lookup appropriate to the source scope.
template<class Tokens, class Resolve>
ModuleClassList resolveFilterClasses(const Tokens& tokens, Resolve resolve) {
    ModuleClassList classes;
    classes.reserve(tokens.size());
    for (const auto& token : tokens) classes.push_back(resolve(token));
    return classes;
}

class ConsiderFilter;
using ConsiderFilterPtr = std::shared_ptr<ConsiderFilter>;

class ConsiderFilter : public ModuleFilter {
public:
    explicit ConsiderFilter(const ModuleClassList& modules, eConsiderMethod method = eConsider) : method_(method) {
        for (const auto& module : modules) modules_.insert_or_assign(module->getId(), module);
    }

    bool isIgnored(const Module& module) const override { return isIgnored(*module.getClass()); }
    bool isIgnored(const ModuleClassPtr& module) const { return isIgnored(*module); }
    bool isIgnored(const std::string& module) const { return isIgnored(ModuleClassTable::get().getClass(module)); }
    bool isConsidered(const Module& module) const { return !isIgnored(module); }
    bool isConsidered(const ModuleClassPtr& module) const { return !isIgnored(module); }
    bool isConsidered(const std::string& module) const { return !isIgnored(module); }

    bool isIgnored(const ModuleClass& module) const {
        if (modules_.empty()) return false;
        const bool listed = modules_.find(module.getId()) != modules_.end();
        return method_ == eIgnore ? listed : !listed && !module.isBracket();
    }

    eConsiderMethod method() const { return method_; }
    bool ignoring() const { return method_ == eIgnore; }

    static ConsiderFilterPtr make(const ModuleClassList& modules, eConsiderMethod method) {
        return modules.empty() ? ConsiderFilterPtr{} : std::make_shared<ConsiderFilter>(modules, method);
    }

    static ConsiderFilterPtr consider(const ModuleClassList& modules) { return make(modules, eConsider); }
    static ConsiderFilterPtr ignore(const ModuleClassList& modules) { return make(modules, eIgnore); }

    static ConsiderFilterPtr ignorePredefined() {
        ModuleClassList modules;
        for (const auto& module : ModuleClass::getPredefinedClasses()) {
            if (!module->name.empty() && !module->isLeftBracket() && !module->isRightBracket())
                modules.push_back(module);
        }
        return std::make_shared<ConsiderFilter>(modules, eIgnore);
    }

    std::string keyword() const {
        std::string result;
        for (const auto& entry : modules_) {
            if (!result.empty()) result += ' ';
            result += entry.second->name;
        }
        return result;
    }

    std::string str() const {
        if (modules_.empty()) return {};
        return (method_ == eIgnore ? "ignore: " : "consider: ") + keyword();
    }

private:
    std::unordered_map<std::size_t, ModuleClassPtr> modules_;
    eConsiderMethod method_;
};

using ModuleClassFilter = ConsiderFilter;

} // namespace core
