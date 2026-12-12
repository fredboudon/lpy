// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "parsing/syntax_tree.h"
#include "ruleexecution.h"
#include "render/animation.h"
#include "render/axialtree.h"
#include "render/interpretation.h"
#include <functional>
#include <tuple>
#include <type_traits>

namespace lpy::core {

// Host API for a typed backend. See doc/backend-execution-contract.md for the hooks.
template<class Backend, class Rule, class ModuleArguments = std::tuple<>>
class SystemExecution : public RuleExecution<Rule>,
                        public render::FrameExecution<Backend>,
                        public render::InterpretationExecution<Backend> {
    friend class render::FrameExecution<Backend>;
    friend class render::InterpretationExecution<Backend>;
    using Base = RuleExecution<Rule>;
    using Run = typename Base::DerivationRun;

public:
    void read(const std::string& filename) { readModel(filename); }
    void setCode(const std::string& source) { setModelCode(source); }

    void clear() {
        [[maybe_unused]] auto lock = backend().acquireExecutionLock();
        clearModel();
    }

    ParamModule makeModule(const std::string& name, const ModuleArguments& values) const {
        const auto& system = backend();
        ContextMaintainer scope(&checkedBackendContext());
        static_assert(std::is_convertible_v<decltype(system.makeBackendModule(name, values)), ParamModule>,
                      "SystemExecution: makeBackendModule(name, values) const must return a ParamModule");
        return system.makeBackendModule(name, values);
    }

    auto* context() { return &checkedBackendContext(); }
    const auto* context() const { return &checkedBackendContext(); }
    LsysContext& executionContext() { return *context(); }
    const LsysContext& executionContext() const { return *context(); }

    void makeCurrent() { context()->makeCurrent(); }
    bool isCurrent() const { return context()->isCurrent(); }
    void done() { context()->done(); }
    void enableEarlyReturn(bool enabled) { executionContext().enableEarlyReturn(enabled); }
    bool isEarlyReturnEnabled() const { return executionContext().isEarlyReturnEnabled(); }

    void setGroup(std::size_t group) { executionContext().useGroup(group); }
    std::size_t getGroup() const { return executionContext().getGroup(); }
    void setDirection(eDirection direction) { executionContext().setDirection(direction); }
    eDirection getDirection() const { return executionContext().getDirection(); }
    std::size_t getLastIterationNb() const { return executionContext().getIterationNb(); }

    void setAxiom(const AxialTree& source) {
        [[maybe_unused]] auto lock = backend().acquireExecutionLock();
        this->setAxiomInContext(source, checkedBackendContext());
    }

    AxialTree derive() { return deriveStandalone(nullptr, 0, std::nullopt, false); }
    AxialTree derive(std::size_t count) { return deriveStandalone(nullptr, 0, count, false); }
    AxialTree derive(const AxialTree& source) { return deriveStandalone(&source, 0, std::nullopt, false); }
    AxialTree derive(const AxialTree& source, std::size_t count) { return derive(source, 0, count); }

    // The source is the tree after start steps. The axiom is step zero.
    AxialTree derive(const AxialTree& source, std::size_t start, std::size_t count) {
        return derive(source, start, count, false);
    }
    AxialTree derive(const AxialTree& source, std::size_t start, std::size_t count, bool previouslyInterpreted) {
        return deriveStandalone(&source, start, count, previouslyInterpreted);
    }

    AxialTree partial_derivation(const AxialTree& source, std::size_t offset, std::size_t length) const {
        const auto lock = backend().acquireExecutionLock();
        return this->partialRewrite(checkedBackendContext(), source, offset, length);
    }

    AxialTree decompose(const AxialTree& source) const {
        [[maybe_unused]] auto lock = backend().acquireExecutionLock();
        auto& context = checkedBackendContext();
        const typename Base::ScopedStopReset stopReset(context);
        ContextMaintainer scope(&context);
        return decomposeWorkingTree(source);
    }

    AxialTree applyInterpretationRules(const AxialTree& source) const {
        const auto& system = backend();
        [[maybe_unused]] auto lock = system.acquireExecutionLock();
        auto& context = checkedBackendContext();
        ContextMaintainer scope(&context);
        const auto rules = this->selectInterpretationRules(context.getGroup());
        if (source.empty() || rules.empty()) return source;
        const auto prepare = system.prepareInterpretationRuleArguments();
        if (prepare) return this->rewriteRecursively(source, rules, this->interpretationMaxDepth(), prepare);
        return this->rewriteRecursively(source, rules, this->interpretationMaxDepth());
    }

    void plot(const AxialTree& source, bool reuseScene = false) const {
        [[maybe_unused]] auto lock = backend().acquireExecutionLock();
        plotTree(source, reuseScene, [&](const AxialTree& tree) {
            auto working = tree;
            return this->sceneForWorkingTree(working);
        });
    }

protected:
    // Reloaders can reset the working model while already holding its lock.
    void clearModel() {
        this->clearDerivation();
        this->lastComputedScene_.clear();
        checkedBackendContext().clear();
        backend().clearBackendState();
    }

    void clearBackendState() {}

    static ModuleClassPtr resolveModuleClass(const std::string& name) {
        return ModuleClassTable::get().getClass(name);
    }

    template<class... Options>
    void readModel(const std::string& filename, Options&&... options) {
        auto& system = backend();
        const auto lock = system.acquireExecutionLock();
        std::string source;
        try {
            source = syntax::readSourceFile(filename);
        } catch (const std::runtime_error& error) {
            system.reportModelReadError(filename, error);
            return;
        }
        system.reloadModel(std::move(source), filename, std::forward<Options>(options)...);
    }

    template<class... Options>
    void setModelCode(const std::string& source, Options&&... options) {
        auto& system = backend();
        [[maybe_unused]] auto lock = system.acquireExecutionLock();
        system.reloadModel(source, this->getFilename(), std::forward<Options>(options)...);
    }

    // A loader can prepare a model without touching the live derivation. Its
    // publication callback installs the matching context and backend resources.
    template<class Prepare, class Publish>
    void reloadPreparedModel(const std::string& filename, Prepare prepare, Publish publish) {
        Lsystem loaded;
        loaded.setFilename(filename);
        prepare(loaded);
        this->validateRuleBackends(loaded);
        publish();
        const auto revision = this->ruleRevision_ + 1;
        this->swapDerivation(loaded);
        this->ruleRevision_ = revision;
        finishModelLoad();
    }

    // A loader that runs code against the live system can roll back its shared
    // state while keeping the context and language namespace objects in place.
    template<class Load, class RestoreNamespace, class RestoreResources>
    void reloadWorkingModel(const std::string& filename, Load load,
                            RestoreNamespace restoreNamespace, RestoreResources restoreResources) {
        LsysContext::LoadCheckpoint context(executionContext());
        const auto scene = this->lastComputedScene_.get();
        const auto revision = this->ruleRevision_;
        Lsystem previous;
        const auto restore = [&] {
            this->swapDerivation(previous);
            context.restoreBindings();
            restoreNamespace();
            context.restoreExecution();
            this->lastComputedScene_.set(scene);
            restoreResources();
        };

        context.detachDeclarations();
        this->swapDerivation(previous);
        this->ruleRevision_ = revision;
        try {
            clearModel();
            if (!filename.empty()) this->setFilename(filename);
            if (load()) {
                finishModelLoad();
                return;
            }
        } catch (...) {
            backend().restoreModelAfterLoadError(restore);
            throw;
        }
        restore();
    }

    void restoreModelAfterLoadError(const std::function<void()>& restore) { restore(); }

    void reportModelReadError(const std::string& filename, const std::runtime_error& error) const {
        throw std::runtime_error(filename + ": " + error.what());
    }

    using InterpretationInterpreter = render::RuleInterpreter<typename Base::Arguments>;
    using PrepareInterpretationArguments = typename InterpretationInterpreter::PrepareArguments;
    PrepareInterpretationArguments prepareInterpretationRuleArguments() const { return {}; }
    PrepareInterpretationArguments prepareInterpretationRuleArguments(PGL::Turtle&) const { return {}; }

    PGL::PglTurtle interpretationTurtle() const { return PGL::PglTurtle(); }
    PGL::Turtle productionQueryTurtle() const { return PGL::Turtle(); }

    static render::TreeInterpreter::Error turtleErrorHandler() {
        return +[](const std::string& message) { throw std::invalid_argument(message); };
    }

    render::TreeInterpreter commandInterpreter(PGL::Turtle& turtle) const {
        const auto& system = backend();
        static_assert(std::is_convertible_v<decltype(system.turtleFallbackAdapter()), const render::TurtleAdapter&>,
                      "SystemExecution: turtleFallbackAdapter() const must supply a TurtleAdapter");
        return {turtle, system.turtleFallbackAdapter(), system.turtleErrorHandler()};
    }

    AxialTree interpretWorkingTree(AxialTree& source, PGL::Turtle& turtle, bool collect) const {
        const auto& system = backend();
        return runInterpretation(source, collect ? InterpretationMode::Collect : InterpretationMode::Render, [&] {
            return InterpretationInterpreter(system.commandInterpreter(turtle),
                                             system.prepareInterpretationRuleArguments(turtle));
        });
    }

    enum class InterpretationMode { Render, Collect, Stepped };
    bool activateContextForDirectInterpretation() const { return true; }

    template<class MakeInterpreter>
    AxialTree runInterpretation(AxialTree& source, InterpretationMode mode, MakeInterpreter makeInterpreter) const {
        auto& context = checkedBackendContext();
        const bool stepped = mode == InterpretationMode::Stepped;
        const bool activateForCommands = backend().activateContextForDirectInterpretation();
        ContextMaintainer directContext(&context, activateForCommands);
        if (source.empty()) {
            if (mode == InterpretationMode::Render) makeInterpreter().run(source);
            return {};
        }
        auto interpreter = makeInterpreter();
        interpreter.setHookContext(context);
        const auto candidates = this->selectCandidates(Base::eInterpretation, context.getGroup(), eForward);
        ContextMaintainer ruleContext(&context, !stepped && !activateForCommands && !candidates.empty());
        const auto rules = candidates.empty() ? typename Base::RuleMap{} : typename Base::RuleMap(candidates, eForward);
        // A stepped interpretation visits commands individually even with no rules.
        const auto* selectedRules = stepped || !rules.empty() ? &rules : nullptr;
        return this->interpretTree(source, selectedRules, interpreter, this->interpretationMaxDepth(),
                                   mode == InterpretationMode::Collect);
    }

    void beforeDerivationStep(AxialTree& source) {
        auto& context = executionContext();
        if (!context.isSelectionAlwaysRequired() && !context.isSelectionRequested()) return;
        std::vector<uint_t> selected;
        if (context.isSelectionRequested()) {
            selected.push_back(render::waitSelection(context.getSelectionMessage()));
            context.selectionAcquired();
        } else {
            selected = render::getSelection();
        }
        const auto size = source.size();
        std::sort(selected.begin(), selected.end());
        std::size_t added = 0;
        for (const auto position : selected) {
            if (position < size) source.insertAt(position + added++, ParamModule("X"));
        }
    }

    void afterDerivationStep(AxialTree& source) {
        if (executionContext().isSelectionRequested()) plotWorkingTree(source, true);
    }
    void validateRuleGroup(std::size_t) const {}

    render::HookSceneResult dispatchDerivationHook(DerivationHook hook, AxialTree& tree) {
        auto& context = executionContext();
        if (hook != DerivationHook::EndEach && hook != DerivationHook::End)
            return context.invokeHook({hook, tree, &tree}).scene;

        const auto original = tree;
        return context.invokeHook({hook, tree, &tree, nullptr, [&](HookSceneInput input) {
            if (input == HookSceneInput::Current) {
                auto copy = tree;
                return this->sceneForWorkingTree(copy);
            }
            return render::callbackScene(context.isFrameDisplayed(), [&] {
                if (input == HookSceneInput::Working) return this->sceneForWorkingTree(tree);
                auto copy = original;
                return this->sceneForWorkingTree(copy);
            });
        }}).scene;
    }

    void plotWorkingTree(AxialTree& source, bool reuseScene) const {
        plotTree(source, reuseScene, [&](AxialTree& tree) { return this->sceneForWorkingTree(tree); });
    }

    void postDraw(const AxialTree& tree) const {
        auto& context = checkedBackendContext();
        ContextMaintainer scope(&context);
        context.invokeHook({DerivationHook::PostDraw, tree});
    }

    AxialTree decomposeWorkingTree(const AxialTree& source) const {
        const auto group = getGroup();
        if (!source.empty() && !this->empty()) backend().validateRuleGroup(group);
        return this->decomposeString(source, group);
    }

private:
    AxialTree deriveStandalone(const AxialTree* source, std::size_t start, std::optional<std::size_t> count,
                               bool previouslyInterpreted) {
        const auto lock = backend().acquireExecutionLock();
        return deriveTree(source ? *source : this->getAxiom(), start, count.value_or(this->derivationLength()),
                          previouslyInterpreted, Run::Standalone);
    }

    void finishModelLoad() { this->lastComputedScene_.clear(); }

    template<class Tree, class Interpret>
    void plotTree(Tree& tree, bool reuseScene, Interpret interpret) const {
        render::plotWorkingTree(tree, this->lastComputedScene_, reuseScene, interpret,
            [&](DerivationHook) { backend().postDraw(tree); });
    }

    void prepareProductionQueries(AxialTree& source) override {
        const auto& system = backend();
        decltype(auto) turtle = system.productionQueryTurtle();
        system.interpretWorkingTree(source, turtle, false);
    }

    // These checks run in member bodies, once the CRTP backend is complete.
    decltype(auto) checkedBackendContext() const {
        using Context = decltype(backend().backendContext());
        static_assert(std::is_lvalue_reference_v<Context> && std::is_convertible_v<Context, LsysContext&>,
                      "SystemExecution: backendContext() const must return a mutable LsysContext reference");
        return backend().backendContext();
    }

    Backend& backend() { return static_cast<Backend&>(*this); }
    const Backend& backend() const { return static_cast<const Backend&>(*this); }

    AxialTree deriveTree(const AxialTree& source, std::size_t start, std::size_t count,
                         bool previouslyInterpreted, Run run) {
        auto& system = backend();
        return this->runDerivation(checkedBackendContext(), source, start, count, previouslyInterpreted, run,
            [&](DerivationHook hook, AxialTree& tree) { return system.dispatchDerivationHook(hook, tree); },
            [&](AxialTree& tree) { system.beforeDerivationStep(tree); },
            [&](AxialTree& tree) { system.afterDerivationStep(tree); },
            [&](std::size_t group) { system.validateRuleGroup(group); });
    }

    AxialTree deriveFrame(const AxialTree& tree, std::size_t step, bool previouslyInterpreted) {
        return deriveTree(tree, step, 1, previouslyInterpreted, Run::Continuation);
    }
};

} // namespace lpy::core
