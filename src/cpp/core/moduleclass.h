// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../lpy_config.h"
#include <algorithm>
#include <cstddef>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

LPY_BEGIN_NAMESPACE
namespace core {

using ParameterNameDict = std::unordered_map<std::string, std::size_t>;

class ModuleClass {
public:
    static constexpr std::size_t NOPOS = std::string::npos;
    static constexpr int DEFAULT_SCALE = std::numeric_limits<int>::max();

    ModuleClass(std::string name, std::size_t id) : name(std::move(name)), id_(id) {}

    std::string name;
    std::vector<std::string> aliases;

    std::size_t getId() const { return id_; }
    bool isActive() const { return active_; }
    bool isOnlyInPattern() const { return onlyInPattern; }

    void setParameterNames(const std::vector<std::string>& names) {
        ParameterNameDict parameters;
        for (std::size_t index = 0; index < names.size(); ++index)
            parameters[names[index]] = index;
        parameters_ = std::move(parameters);
    }

    std::vector<std::string> getParameterNames() const {
        std::vector<std::string> names;
        names.reserve(parameters_.size());
        for (const auto& entry : parameters_) names.push_back(entry.first);
        std::sort(names.begin(), names.end(), [&](const auto& a, const auto& b) {
            return parameters_.at(a) < parameters_.at(b);
        });
        return names;
    }

    const ParameterNameDict& getParameterNameDict() const { return parameters_; }
    std::size_t getNamedParameterNb() const { return parameters_.size(); }
    std::size_t getParameterPosition(const std::string& name) const {
        const auto found = parameters_.find(name);
        return found == parameters_.end() ? NOPOS : found->second;
    }
    bool hasParameter(const std::string& name) const { return getParameterPosition(name) != NOPOS; }

protected:
    bool onlyInPattern = false;
    void setActive(bool active) { active_ = active; }

private:
    std::size_t id_;
    bool active_ = true;
    ParameterNameDict parameters_;
};

template<class Class>
Class* moduleClassAddress(Class* type) { return type; }

template<class Handle>
auto moduleClassAddress(const Handle& type) { return type.get(); }

// Python attaches these attributes to its active context. A native class
// holds them directly. The inheritance order and parameter merge are common.
template<class Class, class Handle>
class ModuleClassAttributes {
public:
    explicit ModuleClassAttributes(int defaultScale) : scale(defaultScale) {}

    int scale;
    const std::vector<Handle>& bases() const { return bases_; }
    bool hasBaseClasses() const { return !bases_.empty(); }
    bool hasBase(const Class* type) const { return baseIds_.count(type) != 0; }
    std::vector<std::size_t> getAllBaseIds() const {
        std::vector<std::size_t> ids;
        ids.reserve(baseIds_.size());
        for (const auto& entry : baseIds_) ids.push_back(entry.second);
        return ids;
    }

    void setBases(Class& owner, std::vector<Handle> bases, int defaultScale) {
        std::unordered_map<const Class*, std::size_t> ids;
        std::vector<const Class*> pending;
        for (auto it = bases.rbegin(); it != bases.rend(); ++it)
            pending.push_back(moduleClassAddress(*it));
        int inheritedScale = scale;
        while (!pending.empty()) {
            const auto* base = pending.back();
            pending.pop_back();
            if (!base) throw std::invalid_argument("Invalid base module");
            if (base == &owner) throw std::invalid_argument("Cyclic inheritance");
            if (!ids.emplace(base, base->getId()).second) continue;
            if (inheritedScale == defaultScale) inheritedScale = base->getScale();
            const auto inherited = base->getBases();
            for (auto it = inherited.rbegin(); it != inherited.rend(); ++it)
                pending.push_back(moduleClassAddress(*it));
        }

        if (!bases.empty()) {
            auto parameters = owner.getParameterNames();
            for (const auto& base : bases) {
                const auto inherited = base->getParameterNames();
                parameters.insert(parameters.end(), inherited.begin(), inherited.end());
            }
            owner.setParameterNames(parameters);
        }
        scale = inheritedScale;
        bases_ = std::move(bases);
        baseIds_ = std::move(ids);
    }

private:
    std::vector<Handle> bases_;
    std::unordered_map<const Class*, std::size_t> baseIds_;
};

template<class Class, class Handle>
class ModuleClassTable {
public:
    std::size_t size() const { return ids_.size(); }
    bool empty() const { return ids_.empty(); }

    Handle findRegistered(const std::string& name) const {
        const auto found = names_.find(name);
        return found == names_.end() ? Handle{} : found->second;
    }
    Handle find(const std::string& name) const { return active(findRegistered(name)); }
    Handle find(std::size_t id) const {
        const auto found = ids_.find(id);
        return found == ids_.end() ? Handle{} : active(found->second);
    }

    bool isDeclared(const Class* type) const {
        const auto found = ids_.find(type->getId());
        return found != ids_.end() && moduleClassAddress(found->second) == type;
    }
    bool registerClass(const Handle& type) {
        if (!ids_.emplace(type->getId(), type).second) return false;
        setName(type->name, type);
        for (const auto& alias : type->aliases) setName(alias, type);
        return true;
    }
    bool addAlias(const std::string& alias, const Handle& type) {
        if (names_.count(alias)) return false;
        type->aliases.push_back(alias);
        setName(alias, type);
        return true;
    }

    std::vector<Handle> getClasses() const {
        std::vector<Handle> classes;
        for (const auto& entry : ids_)
            if (entry.second->isActive()) classes.push_back(entry.second);
        return classes;
    }
    std::vector<std::string> getNames() const {
        std::vector<std::string> names;
        for (const auto& entry : names_)
            if (entry.second->isActive()) names.push_back(entry.first);
        return names;
    }

    bool remove(const std::string& name) {
        const auto found = names_.find(name);
        if (found == names_.end() || !found->second->isActive()) return false;
        const auto type = found->second;
        if (type->name == name) {
            if (type->aliases.empty()) ids_.erase(type->getId());
            else {
                type->name = type->aliases.front();
                type->aliases.erase(type->aliases.begin());
            }
        }
        else {
            const auto alias = std::find(type->aliases.begin(), type->aliases.end(), name);
            if (alias != type->aliases.end()) type->aliases.erase(alias);
        }
        names_.erase(found);
        return true;
    }

    bool remove(const Class* type) {
        const auto id = ids_.find(type->getId());
        bool removed = false;
        for (auto it = names_.begin(); it != names_.end();) {
            if (moduleClassAddress(it->second) == type) {
                it = names_.erase(it);
                removed = true;
            }
            else ++it;
        }
        if (id != ids_.end() && moduleClassAddress(id->second) == type) ids_.erase(id);
        return removed;
    }

    template<class Iterator>
    Handle findPrefix(Iterator begin, Iterator end, std::size_t& length) const {
        length = 0;
        for (auto size = std::min(maxNameLength_, static_cast<std::size_t>(std::distance(begin, end)));
             size > 0; --size) {
            if (auto type = find(std::string(begin, begin + size))) {
                length = size;
                return type;
            }
        }
        return {};
    }

protected:
    void clear() {
        names_.clear();
        ids_.clear();
        maxNameLength_ = 0;
    }

private:
    static Handle active(const Handle& type) { return type && type->isActive() ? type : Handle{}; }

    void setName(const std::string& name, const Handle& type) {
        names_[name] = type;
        maxNameLength_ = std::max(maxNameLength_, name.size());
    }

    std::unordered_map<std::string, Handle> names_;
    std::unordered_map<std::size_t, Handle> ids_;
    std::size_t maxNameLength_ = 0;
};

} // namespace core
LPY_END_NAMESPACE
