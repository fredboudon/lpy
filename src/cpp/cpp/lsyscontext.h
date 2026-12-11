// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "matching.h"
#include "../core/lsyscontext.h"
#include <functional>
#include "../core/render/scene_cache.h"

namespace lpy::cpp {

using core::DerivationHook;

class LsysContext : public core::LsysContextWithProduction {
    using Base = core::LsysContextWithProduction;
public:
    LsysContext() { addMatchingOptions<MatchingEngine>(); }
    LsysContext(const LsysContext& other) : Base(other), hooks_(other.hooks_) { addMatchingOptions<MatchingEngine>(); }
    LsysContext& operator=(const LsysContext&) = default;
    ~LsysContext() override { detachContext(); }

    static LsysContext* current() { return dynamic_cast<LsysContext*>(activeContext()); }
    static LsysContext* currentContext() { return current(); }
    using core::LsysContext::setIterationNb;

    core::ModuleClassPtr declare(const std::string& name, const std::vector<std::string>& parameters = {}) {
        return declareModule(name, parameters);
    }

    void undeclare(const std::string& name) { undeclareModule(name); }

    using SceneProvider = std::function<PGL::ScenePtr(bool currentTree)>;

    void onDerivationHook(DerivationHook hook, core::AxialTree& source) override { runHook(hook, source); }

    core::HookResult invokeHook(const core::HookEvent& event) override {
        const auto& callback = hooks_[static_cast<std::size_t>(event.hook)];
        if (!callback) return Base::invokeHook(event);
        SceneProvider scene;
        if (event.scene) scene = [&](bool current) {
            return event.scene(current ? core::HookSceneInput::Current : core::HookSceneInput::Original);
        };
        return {callback(*this, event.input, event.editable, scene), {}};
    }

    bool hasHook(DerivationHook hook) const { return bool(hooks_[static_cast<std::size_t>(hook)]); }

    PGL::ScenePtr runHook(DerivationHook hook, core::AxialTree& source, const SceneProvider& scene = {}) {
        auto result = runSceneHook(hook, source, scene);
        if (result.replacement) return std::move(*result.replacement);
        return std::move(result.snapshot).value_or(PGL::ScenePtr{});
    }

    void runHook(DerivationHook hook, const core::AxialTree& source) {
        if (const auto& callback = hooks_[static_cast<std::size_t>(hook)]) callback(*this, source, nullptr, {});
    }

private:
    void resetBackendState() override { hooks_ = {}; }


    friend class Lsystem;
    using Hook = std::function<core::render::HookSceneResult(LsysContext&, const core::AxialTree&,
                                                            core::AxialTree*, const SceneProvider&)>;
    std::array<Hook, 7> hooks_;

    core::render::HookSceneResult runSceneHook(DerivationHook hook, core::AxialTree& source, const SceneProvider& scene) {
        if (const auto& callback = hooks_[static_cast<std::size_t>(hook)])
            return callback(*this, source, &source, scene);
        return {};
    }

};

inline void nproduce(const core::AxialTree& production)
{
    auto* context = core::LsysContextWithProduction::currentProductionContext();
    if (!context) throw std::logic_error("nproduce requires an active L-system production context");
    context->nproduce(production);
}

} // namespace lpy::cpp
