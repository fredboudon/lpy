// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "matching.h"
#include "../core/lsyscontext.h"

LPY_BEGIN_NAMESPACE
namespace cpp {

class LsysContext : public core::LsysContext {
public:
    ~LsysContext() override { detachContext(); }

    static LsysContext* current() { return dynamic_cast<LsysContext*>(activeContext()); }
    void makeCurrent() { enterContext(); }
    void done() {
        if (!leaveContext()) throw std::logic_error("Not current context trying to be done.");
    }

    using core::LsysContext::isDeclared;
    using core::LsysContext::setIterationNb;
    void enableAxiomDecomposition(bool enabled) { setAxiomDecomposition(enabled); }

    core::ModuleClassPtr declare(const std::string& name, const std::vector<std::string>& parameters = {}) {
        auto& table = core::ModuleClassTable::get();
        const bool wasActive = bool(table.find(name));
        auto type = table.declare(name);
        type->setParameterNames(parameters);
        if (!isDeclared(type)) addModule(type);
        if (!wasActive && !isCurrent()) type->desactivate();
        return type;
    }

    void declareAlias(const std::string& alias, const core::ModuleClassPtr& type) {
        if (!type) throw std::invalid_argument("Invalid module class for alias");
        if (alias == type->name) return;
        const bool active = isCurrent();
        if (active) core::ModuleClassTable::get().alias(alias, type);
        rememberAlias(alias, type, active);
    }

    void clear() {
        detachLoadedAttributes();
        loadedAttributes_.clear();
        resetDerivationState();
        clearDeclarations();
        reset_nproduction();
    }

    void nproduce(const ModuleString& production) { production_.append(production); }
    void reset_nproduction() { production_.reset(); }
    ModuleString get_nproduction() const { return production_.get(); }
    void set_nproduction(const ModuleString& production) { production_.set(production); }
    std::optional<ModuleString> finishProduction(std::optional<ModuleString> production) {
        return production_.finish(std::move(production));
    }

private:
    friend class Lsystem;

    using LoadedAliases = std::vector<std::pair<std::string, core::ModuleClassPtr>>;
    using LoadedAttributes = std::vector<std::pair<core::ModuleClassPtr, std::shared_ptr<core::ModuleClassAttributes>>>;

    void replaceLoadedDeclarations(const core::ModuleClassList& modules, const LoadedAliases& aliases,
                                   LoadedAttributes attributes) {
        clear();
        for (const auto& module : modules) addModule(module);
        loadedAttributes_ = std::move(attributes);
        if (isCurrent()) {
            activateModules();
            attachLoadedAttributes();
        }
        for (const auto& [name, type] : aliases) declareAlias(name, type);
    }

    void activate() override {
        core::LsysContext::activate();
        attachLoadedAttributes();
    }

    void deactivate() override {
        detachLoadedAttributes();
        core::LsysContext::deactivate();
    }

    void attachLoadedAttributes() {
        for (const auto& [type, attributes] : loadedAttributes_) type->setContextAttributes(attributes);
    }

    void detachLoadedAttributes() {
        for (const auto& [type, attributes] : loadedAttributes_) {
            if (type->contextAttributes() == attributes) type->setContextAttributes(nullptr);
        }
    }

    LoadedAttributes loadedAttributes_;

    struct AppendProduction {
        void operator()(ModuleString& destination, const ModuleString& production) const {
            destination.insert(destination.end(), production.begin(), production.end());
        }
    };
    core::ProductionBuffer<ModuleString, AppendProduction> production_;
};

inline void nproduce(const ModuleString& production)
{
    auto* context = LsysContext::current();
    if (!context) throw std::logic_error("nproduce requires an active C++ L-system context");
    context->nproduce(production);
}

} // namespace cpp
LPY_END_NAMESPACE
