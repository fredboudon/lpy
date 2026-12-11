// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "matching.h"
#include "../core/lsyscontext.h"
#include <functional>
#include "../core/render/scene_cache.h"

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
    void frameDisplay(bool enabled) { frameDisplayed_ = enabled; }
    bool isFrameDisplayed() const { return frameDisplayed_; }
    void setAnimationEnabled(bool enabled) { animationEnabled_ = enabled; }
    bool isAnimationEnabled() const { return animationEnabled_; }
    double get_animation_timestep() const { return animationTimestep_; }
    void set_animation_timestep(double step) { animationTimestep_ = step; }

    core::ModuleClassPtr declare(const std::string& name, const std::vector<std::string>& parameters = {}) {
        return declareModule(name, parameters);
    }

    void undeclare(const std::string& name) { undeclareModule(name); }

    using SceneProvider = std::function<PGL::ScenePtr(bool currentTree)>;

    void onDerivationHook(DerivationHook hook, core::AxialTree& source) override { runHook(hook, source); }

    bool hasHook(DerivationHook hook) const { return bool(hooks_[static_cast<std::size_t>(hook)]); }

    PGL::ScenePtr runHook(DerivationHook hook, core::AxialTree& source, const SceneProvider& scene = {}) {
        auto result = runSceneHook(hook, source, scene);
        if (result.replacement) return std::move(*result.replacement);
        return std::move(result.snapshot).value_or(PGL::ScenePtr{});
    }

    void runHook(DerivationHook hook, const core::AxialTree& source) {
        if (const auto& callback = hooks_[static_cast<std::size_t>(hook)]) callback(*this, source, nullptr, {});
    }

    void clear() {
        hooks_ = {};
        resetDerivationState();
        clearDeclarations();
        reset_nproduction();
    }

private:
    friend class Lsystem;
    using Hook = std::function<core::render::HookSceneResult(LsysContext&, const core::AxialTree&,
                                                            core::AxialTree*, const SceneProvider&)>;
    std::array<Hook, 7> hooks_;

    core::render::HookSceneResult runSceneHook(DerivationHook hook, core::AxialTree& source, const SceneProvider& scene) {
        if (const auto& callback = hooks_[static_cast<std::size_t>(hook)])
            return callback(*this, source, &source, scene);
        return {};
    }
    bool frameDisplayed_ = true;
    bool animationEnabled_ = false;
    double animationTimestep_ = 0.05;

    using LoadedAliases = std::vector<std::pair<std::string, core::ModuleClassPtr>>;
    using LoadedAttributes = std::vector<std::pair<core::ModuleClassPtr, std::shared_ptr<core::ModuleClassAttributes>>>;

    void replaceLoadedDeclarations(const core::ModuleClassList& modules, const LoadedAliases& aliases,
                                   LoadedAttributes attributes) {
        LsysContext loaded;
        loaded.declareModules(modules);
        for (auto& [type, metadata] : attributes) loaded.setModuleAttributes(type, std::move(metadata));
        for (const auto& [name, type] : aliases) loaded.declareAlias(name, type);
        Declarations declarations;
        loaded.swapDeclarations(declarations);
        try {
            swapDeclarations(declarations);
        } catch (...) {
            swapDeclarations(declarations);
            throw;
        }
        resetDerivationState();
        reset_nproduction();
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
