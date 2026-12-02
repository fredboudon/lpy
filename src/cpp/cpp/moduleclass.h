// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/module.h"
#include "../core/moduleclass.h"

LPY_BEGIN_NAMESPACE
namespace cpp {

class ModuleClass;
using ModuleClassPtr = std::shared_ptr<ModuleClass>;
using ModuleClassList = std::vector<ModuleClassPtr>;

class ModuleClass : public core::ModuleClass {
public:
    ModuleClass(std::string name, std::size_t id, core::ModuleKind kind = core::ModuleKind::Symbol)
        : core::ModuleClass(std::move(name), id), kind_(kind) {}
    ModuleClass(const ModuleClass&) = delete;
    ModuleClass& operator=(const ModuleClass&) = delete;

    core::ModuleKind kind() const { return kind_; }
    void activate(bool active = true) { setActive(active); }
    int getScale() const { return attributes_.scale; }
    void setScale(int scale) { attributes_.scale = scale; }
    bool hasBaseClasses() const { return attributes_.hasBaseClasses(); }
    const ModuleClassList& getBases() const { return attributes_.bases(); }
    void setBases(ModuleClassList bases) { attributes_.setBases(*this, std::move(bases), DEFAULT_SCALE); }
    bool issubclass(const ModuleClassPtr& other) const {
        return other.get() == this || attributes_.hasBase(other.get());
    }

private:
    core::ModuleKind kind_;
    core::ModuleClassAttributes<ModuleClass, ModuleClassPtr> attributes_{DEFAULT_SCALE};
};

class ModuleClassTable : private core::ModuleClassTable<ModuleClass, ModuleClassPtr> {
    using Registry = core::ModuleClassTable<ModuleClass, ModuleClassPtr>;
public:
    ModuleClassTable() = default;
    ModuleClassTable(const ModuleClassTable&) = delete;
    ModuleClassTable& operator=(const ModuleClassTable&) = delete;

    using Registry::empty;
    using Registry::find;
    using Registry::findPrefix;
    using Registry::getClasses;
    using Registry::getNames;
    using Registry::remove;
    using Registry::size;

    ModuleClassPtr declare(const std::string& name, core::ModuleKind kind = core::ModuleKind::Symbol) {
        if (auto existing = findRegistered(name)) {
            existing->activate();
            return existing;
        }
        auto type = std::make_shared<ModuleClass>(name, nextId_, kind);
        registerClass(type);
        ++nextId_;
        return type;
    }

    ModuleClassPtr alias(const std::string& aliasName, const std::string& name) {
        auto type = find(name);
        if (!type) throw std::invalid_argument("Undefined or inactive module '" + name + "' for alias.");
        if (!addAlias(aliasName, type))
            throw std::invalid_argument("Redeclaration of alias '" + aliasName + "'.");
        return type;
    }

private:
    std::size_t nextId_ = 0;
};

} // namespace cpp
LPY_END_NAMESPACE
