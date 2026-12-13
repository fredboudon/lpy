// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lsyscontext.h"
#include "parsing/syntax_tree.h"
#include <algorithm>
#include <optional>
#include <stdexcept>
#include <unordered_map>

namespace lpy::core {

// An interpreted loader can bind directly in its active, rollback-protected context.
class ActiveModuleDeclarations {
public:
    explicit ActiveModuleDeclarations(LsysContext& context) : context_(context) {}

    ModuleClassPtr findClass(const std::string& name) const { return ModuleClassTable::get().find(name); }

    ModuleClassPtr declare(const syntax::ModuleDeclaration& declaration) {
        if (declaration.alias) return context_.declareAlias(declaration.name, *declaration.alias);
        return context_.declareModule(declaration.name, declaration.parameters);
    }

    void applyMetadata(const ModuleClassPtr& type, int scale, const ModuleClassList& bases) const {
        context_.prepareModuleMetadata(*type);
        auto& attributes = type->mutableAttributes();
        if (scale != ModuleClass::DEFAULT_SCALE) attributes.scale = scale;
        if (!bases.empty()) attributes.setBases(*type, bases);
    }

private:
    LsysContext& context_;
};

// Compiled rules can retain these bindings after the builder goes away.
class SourceModuleClasses {
public:
    ModuleClassPtr findClass(const std::string& name) const {
        const auto declared = declarations_.find(name);
        if (declared != declarations_.end()) return declared->second;
        return ModuleClassTable::get().find(name);
    }

    ModuleClassPtr getClass(const std::string& name) const {
        if (auto type = findClass(name)) return type;
        return ModuleClassTable::get().getClass(name);
    }

private:
    friend class StagedModuleDeclarations;
    std::unordered_map<std::string, ModuleClassPtr> declarations_;
};

// Resolve names and inheritance while the current model remains active. Publish
// to the target context only when the compiled model is ready to install.
class StagedModuleDeclarations {
public:
    explicit StagedModuleDeclarations(SourceModuleClasses& classes) : classes_(classes) {}

    ModuleClassPtr findClass(const std::string& name) const { return classes_.findClass(name); }

    ModuleClassPtr declare(const syntax::ModuleDeclaration& declaration) {
        if (declaration.alias) return declareAlias(declaration.name, *declaration.alias);
        const auto& name = declaration.name;
        if (std::any_of(aliases_.begin(), aliases_.end(), [&](const auto& alias) { return alias.first == name; }))
            throw std::invalid_argument("Redeclaration of alias '" + name + "' as a module");
        auto type = findClass(name);
        if (!type) {
            type = ModuleClassTable::get().declare(name);
            type->desactivate();
        }
        classes_.declarations_.emplace(name, type);
        rememberClass(type);
        metadataFor(type).parameters = declaration.parameters;
        return type;
    }

    void applyMetadata(const ModuleClassPtr& type, int scale, const ModuleClassList& bases) {
        auto& staged = metadataFor(type);
        auto& attributes = ensureAttributes(staged);
        if (scale != ModuleClass::DEFAULT_SCALE) attributes.scale = scale;
        if (bases.empty()) return;
        const auto attributesOf = [&](const ModuleClass& base) -> const ModuleClassAttributes* {
            const auto entry = metadata_.find(&base);
            return entry == metadata_.end() ? nullptr : entry->second.attributes.get();
        };
        const auto parametersOf = [&](const ModuleClass& base) {
            const auto entry = metadata_.find(&base);
            return entry != metadata_.end() && entry->second.parameters ? *entry->second.parameters
                                                                       : base.getParameterNames();
        };
        if (!staged.parameters) staged.parameters = type->getParameterNames();
        attributes.setBases(*type, bases, *staged.parameters, attributesOf, parametersOf);
    }

    void publish(LsysContext& context) {
        LsysContext::LoadedAttributes attributes;
        std::vector<std::pair<ModuleClassPtr, ParameterNameDict>> parameterNames;
        for (auto& [type, staged] : metadata_) {
            if (staged.parameters) {
                ParameterNameDict names;
                if (type->isPredefined()) {
                    for (std::size_t i = 0; i < staged.parameters->size(); ++i)
                        names.emplace((*staged.parameters)[i], i);
                    ensureAttributes(staged).scopedParameterNames = std::move(names);
                } else {
                    for (std::size_t i = 0; i < staged.parameters->size(); ++i)
                        names[(*staged.parameters)[i]] = i;
                    parameterNames.emplace_back(staged.type, std::move(names));
                }
            }
            if (staged.attributes) attributes.emplace_back(staged.type, staged.attributes);
        }
        context.replaceLoadedDeclarations(declarations_, aliases_, std::move(attributes));
        for (auto& [type, names] : parameterNames) type->swapParameterNames(names);
    }

private:
    struct Metadata {
        ModuleClassPtr type;
        std::optional<std::vector<std::string>> parameters;
        std::shared_ptr<ModuleClassAttributes> attributes;
    };

    Metadata& metadataFor(const ModuleClassPtr& type) {
        return metadata_.try_emplace(type.get(), Metadata{type, {}, {}}).first->second;
    }

    static ModuleClassAttributes& ensureAttributes(Metadata& metadata) {
        if (!metadata.attributes) metadata.attributes = std::make_shared<ModuleClassAttributes>();
        return *metadata.attributes;
    }

    ModuleClassPtr declareAlias(const std::string& name, const std::string& target) {
        const auto type = findClass(target);
        if (!type) throw std::invalid_argument("Undefined module '" + target + "' for alias '" + name + "'");
        if (name == target) return type;
        LsysContext::validateScopedAliasName(name);
        if (!classes_.declarations_.emplace(name, type).second)
            throw std::invalid_argument("Redeclaration of alias '" + name + "'");
        aliases_.emplace_back(name, type);
        const auto* active = LsysContext::activeContext();
        if (active && active->isDeclared(type)) rememberClass(type);
        return type;
    }

    void rememberClass(const ModuleClassPtr& type) {
        if (type->isPredefined()) return;
        if (std::find(declarations_.begin(), declarations_.end(), type) == declarations_.end())
            declarations_.push_back(type);
    }

    SourceModuleClasses& classes_;
    ModuleClassList declarations_;
    LsysContext::LoadedAliases aliases_;
    std::unordered_map<const ModuleClass*, Metadata> metadata_;
};

} // namespace lpy::core
