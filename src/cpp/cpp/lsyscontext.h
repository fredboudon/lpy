// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "matching.h"
#include "../core/lsyscontext.h"
#include <functional>

namespace lpy::cpp {

using core::DerivationHook;

class LsysContext : public core::LsysContextWithProduction {
public:
    ~LsysContext() override { detachContext(); }

    static LsysContext* current() { return dynamic_cast<LsysContext*>(activeContext()); }
    static LsysContext* currentContext() { return current(); }
    void makeCurrent() { enterContext(); }
    void done() {
        if (!leaveContext()) throw std::logic_error("Not current context trying to be done.");
    }

    using core::LsysContext::setIterationNb;
    void enableAxiomDecomposition(bool enabled) { setAxiomDecomposition(enabled); }

    core::ModuleClassPtr declare(const std::string& name, const std::vector<std::string>& parameters = {}) {
        return declareModule(name, parameters);
    }

    void undeclare(const std::string& name) { undeclareModule(name); }

    void onDerivationHook(DerivationHook hook, core::AxialTree& source) override { runHook(hook, source); }

    void runHook(DerivationHook hook, const core::AxialTree& source) {
        if (hooks_) hooks_(hook, *this, source);
    }

    void clear() {
        hooks_ = {};
        resetDerivationState();
        clearDeclarations();
        reset_nproduction();
    }

private:
    friend class Lsystem;
    using Hooks = std::function<void(DerivationHook, LsysContext&, const core::AxialTree&)>;
    Hooks hooks_;

    using LoadedAliases = std::vector<std::pair<std::string, core::ModuleClassPtr>>;
    using LoadedAttributes = std::vector<std::pair<core::ModuleClassPtr, std::shared_ptr<core::ModuleClassAttributes>>>;

    void replaceLoadedDeclarations(const core::ModuleClassList& modules, const LoadedAliases& aliases,
                                   LoadedAttributes attributes) {
        clear();
        declareModules(modules);
        for (auto& [type, metadata] : attributes) setModuleAttributes(type, std::move(metadata));
        for (const auto& [name, type] : aliases) declareAlias(name, type);
    }

    PendingProduction* productionBuffer(bool) const override { return &production_; }
    mutable PendingProduction production_;
};

inline void nproduce(const core::AxialTree& production)
{
    auto* context = core::LsysContextWithProduction::currentProductionContext();
    if (!context) throw std::logic_error("nproduce requires an active L-system production context");
    context->nproduce(production);
}

} // namespace lpy::cpp
