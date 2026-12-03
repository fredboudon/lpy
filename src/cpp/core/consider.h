// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "module.h"
#include "../global.h"
#include <unordered_map>

LPY_BEGIN_NAMESPACE
namespace core {

struct ModuleFilter {
    virtual ~ModuleFilter() = default;
    virtual bool isIgnored(const Module&) const = 0;
};

class ModuleClassFilter : public ModuleFilter {
public:
    ModuleClassFilter(const ModuleClassList& modules, eConsiderMethod method) : method_(method) {
        for (const auto& module : modules) modules_.insert_or_assign(module->getId(), module);
    }

    bool isIgnored(const Module& module) const override { return isIgnored(*module.getClass()); }

    bool isIgnored(const ModuleClass& module) const {
        if (modules_.empty()) return false;
        const bool listed = modules_.find(module.getId()) != modules_.end();
        return method_ == eIgnore ? listed : !listed && !module.isBracket();
    }

    eConsiderMethod method() const { return method_; }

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

} // namespace core
LPY_END_NAMESPACE
