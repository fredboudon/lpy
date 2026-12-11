// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "axialtree.h"
#include "global.h"
#include "lsysoptions.h"
#include "render/scene_cache.h"
#include <functional>
#include <atomic>
#include <optional>
#include <stdexcept>

PGL_BEGIN_NAMESPACE
class Turtle;
PGL_END_NAMESPACE

namespace lpy::core {

class LsysContextWithProduction;
class Lsystem;
template<class Backend, class Rule, class ModuleArguments> class SystemExecution;
namespace syntax { struct ModuleDeclaration; }

enum class DerivationHook { Start, End, StartEach, EndEach, PostDraw, StartInterpretation, EndInterpretation };

// A working-tree scene retains turtle-query writes. Original and current
// scenes render copies of the input before and during the hook, respectively.
enum class HookSceneInput { Original, Current, Working };
struct HookEvent {
    DerivationHook hook;
    const AxialTree& input;
    AxialTree* editable = nullptr;
    PGL::Turtle* turtle = nullptr;
    std::function<PGL::ScenePtr(HookSceneInput)> scene;
};

struct HookResult {
    render::HookSceneResult scene;
    AxialTree commands;
};

class LPY_API LsysContext {
    friend class Lsystem;
    template<class, class, class> friend class SystemExecution;
    struct Alias {
        ModuleClassPtr type;
        bool installed;
    };
public:
    virtual ~LsysContext() = 0;
    virtual HookResult invokeHook(const HookEvent& event);
    virtual void onDerivationHook(DerivationHook, AxialTree&) {}

    static constexpr int DEFAULT_OPTIMIZATION_LEVEL = 1;
    bool return_if_no_matching = false;
    int optimizationLevel = DEFAULT_OPTIMIZATION_LEVEL;

    LsysOptions options;
    void activateOptions();

    virtual void setReturnIfNoMatching(bool enabled);
    void enableAxiomDecomposition(bool enabled);
    void setOptimizationLevel(int level) { optimizationLevel = level; }
    void setDirection(eDirection direction) { direction_ = direction; }
    eDirection getDirection() const { return direction_; }
    bool isForward() const { return direction_ == eForward; }
    void forward() { setDirection(eForward); }
    void backward() { setDirection(eBackward); }
    void useGroup(std::size_t group) { group_ = group; }
    std::size_t getGroup() const { return group_; }
    int brackectMappingOptimLevel() const { return bracketMapping_; }
    void setBracketMappingOptimLevel(int level) { bracketMapping_ = level; }
    bool axiomDecompositionEnabled() const { return axiomDecomposition_; }
    std::size_t getIterationNb() const { return iteration_.load(std::memory_order_relaxed); }
    void enableEarlyReturn(bool enabled) { earlyReturn_.store(enabled, std::memory_order_relaxed); }
    bool isEarlyReturnEnabled() const { return earlyReturn_.load(std::memory_order_relaxed); }
    void stop() { enableEarlyReturn(true); }
    virtual void clear();

    void makeCurrent() { enterContext(); }
    void done() {
        if (!leaveContext()) throw std::logic_error("Not current context trying to be done.");
    }
    virtual void frameDisplay(bool enabled) { frameDisplayed_ = enabled; }
    virtual bool isFrameDisplayed() const { return frameDisplayed_; }
    virtual void setAnimationEnabled(bool enabled) { animationEnabled_ = enabled; }
    virtual bool isAnimationEnabled() const { return animationEnabled_; }
    virtual double get_animation_timestep() const { return animationTimestep_.load(std::memory_order_relaxed); }
    virtual void set_animation_timestep(double step) { animationTimestep_.store(step, std::memory_order_relaxed); }

    bool isSelectionAlwaysRequired() const { return selection_.alwaysRequired; }
    void setSelectionAlwaysRequired(bool enabled);
    void requestSelection(const std::string& message);
    bool isSelectionRequested() const { return selection_.requested; }
    const std::string& getSelectionMessage() const { return selection_.message; }
    void selectionAcquired() { selection_.requested = false; }

    static LsysContext* activeContext();
    virtual LsysContextWithProduction* productionContext() { return nullptr; }
    bool isCurrent() const { return activeContext() == this; }
    bool empty() const { return modules_.empty(); }
    ModuleClassList declaredModules() const { return modules_; }
    bool isDeclared(const ModuleClassPtr& type) const;
    bool isDeclared(const std::string& name) const;
    ModuleClassPtr declareModule(const std::string& name, const std::vector<std::string>& parameters);
    void declareModules(const ModuleClassList& types);
    void applyModuleDeclarations(const std::vector<syntax::ModuleDeclaration>& declarations);
    void undeclareModules(const std::vector<std::string>& names);
    void setModuleScales(const std::vector<std::string>& names, int scale);
    void declareAlias(const std::string& alias, const ModuleClassPtr& type);
    ModuleClassPtr declareAlias(const std::string& alias, const std::string& target);
    void undeclareModule(const ModuleClassPtr& type);
    void undeclareModule(const std::string& name);

protected:
    enum class OptionRegistration { Standard, Deferred };
    explicit LsysContext(OptionRegistration registration = OptionRegistration::Standard);
    LsysContext(const LsysContext& other, OptionRegistration registration = OptionRegistration::Standard);
    enum class ExecutionOption { Optimization, NoMatch, AxiomDecomposition, BracketMapping, Selection };
    void addExecutionOption(ExecutionOption option);
    void addModuleDeclarationOption();

    template<class Matching>
    void addMatchingOptions() {
        auto* option = options.add("Module matching", "Select how a module matches a rule pattern.", "Matching");
        option->addValue("Simple", &Matching::setModuleMatchingMethod, Matching::eMSimple,
                         "Match module names and argument counts.");
        option->addValue("Extension : *args", &Matching::setModuleMatchingMethod, Matching::eMWithStar,
                         "Allow variadic module arguments.");
        option->addValue("Extensions : *args and arg value constraints", &Matching::setModuleMatchingMethod,
                         Matching::eMWithStarNValueConstraint, "Allow variadic arguments and value constraints.");
        option->setDefault(Matching::eDefaultModuleMatching);
        option->setGlobal(true);

        option = options.add("Module inheritance", "Allow matching through module inheritance.", "Matching");
        option->addValue("Disabled", &Matching::setInheritanceModuleMatchingActivated, false,
                         "Match independently of module inheritance.");
        option->addValue("Enabled", &Matching::setInheritanceModuleMatchingActivated, true,
                         "Match derived modules when their parameters are compatible.");
        option->setGlobal(true);

        option = options.add("String matching", "Select how context queries traverse the input.", "Matching");
        option->addValue("As String", &Matching::setStringMatchingMethod, Matching::eString, "Traverse a flat sequence.");
        option->addValue("As AxialTree", &Matching::setStringMatchingMethod, Matching::eAxialTree,
                         "Traverse according to the tree connectivity.");
        option->addValue("As Multi-level AxialTree", &Matching::setStringMatchingMethod, Matching::eMLevelAxialTree,
                         "Traverse using module levels.");
        option->addValue("As Multiscale AxialTree", &Matching::setStringMatchingMethod, Matching::eMScaleAxialTree,
                         "Traverse using module scales.");
        option->setDefault(Matching::eDefaultStringMatching);
        option->setGlobal(true);
    }
    void syncOptionSelection(const char* name, std::size_t selection);
    LsysContext& operator=(const LsysContext& other);

    void setIterationNb(std::size_t index) { iteration_.store(index, std::memory_order_relaxed); }
    void setAxiomDecomposition(bool enabled) { axiomDecomposition_ = enabled; }
    void resetDerivationState();
    virtual void resetBackendState() {}
    virtual void clearBackendResources() {}

    struct SelectionState {
        bool alwaysRequired = false;
        bool requested = false;
        std::string message;
    };

    struct ExecutionState {
        eDirection direction;
        std::size_t group;
        std::size_t iteration;
        int bracketMapping;
        int optimizationLevel;
        bool axiomDecomposition;
        bool earlyReturn;
        bool returnIfNoMatching;
        bool frameDisplayed;
        bool animationEnabled;
        double animationTimestep;
        SelectionState selection;
    };
    ExecutionState executionState() const;
    void restoreExecutionState(const ExecutionState& state);

    static LsysContext* installDefaultContext(LsysContext& context);
    void enterContext();
    bool leaveContext();
    void detachContext() noexcept;
    static void unwindTo(LsysContext& context);

    virtual void activate();
    virtual void deactivate();
    virtual void suspend(LsysContext*) { deactivate(); }
    virtual void resume(LsysContext*) { activate(); }

    void addModule(const ModuleClassPtr& type);
    std::size_t moduleCount() const { return modules_.size(); }
    ModuleClassPtr declareModule(const std::string& name);
    static void validateScopedAliasName(const std::string& name);
    void clearDeclarations();
    void setModuleAttributes(const ModuleClassPtr& type, std::shared_ptr<ModuleClassAttributes> attributes);
    void importModuleDeclarations(const LsysContext& other);
    virtual void prepareModuleMetadata(ModuleClass&) {}

    using LoadedAliases = std::vector<std::pair<std::string, ModuleClassPtr>>;
    using LoadedAttributes = std::vector<std::pair<ModuleClassPtr, std::shared_ptr<ModuleClassAttributes>>>;
    void replaceLoadedDeclarations(const ModuleClassList& modules, const LoadedAliases& aliases,
                                   LoadedAttributes attributes);

    struct Declarations {
        ModuleClassList modules;
        std::unordered_map<std::string, Alias> aliases;
        std::unordered_map<ModuleClassPtr, std::shared_ptr<ModuleClassAttributes>> attributes;
    };
    void swapDeclarations(Declarations& other);

private:
    // Snapshot the shared context state of an in-place load. The loader can
    // restore its language namespace between bindings and execution settings.
    class LPY_API LoadCheckpoint {
    public:
        explicit LoadCheckpoint(LsysContext& context);
        void detachDeclarations();
        void restoreBindings();
        void restoreExecution();

    private:
        LsysContext& context_;
        ExecutionState execution_;
        LsysContextWithProduction* productionContext_;
        AxialTree production_;
        Declarations declarations_;
        std::vector<std::pair<ModuleClassPtr, ParameterNameDict>> parameterNames_;
        std::vector<std::pair<LsysOption*, std::size_t>> selections_;
    };

    void addStandardOptions();
    ModuleClassPtr findScopedModule(const std::string& name) const;
    static void removeAlias(const std::string& name, const Alias& alias);
    void activateModules();
    void activateAliases();
    void deactivateAliases();
    void deactivateModules();
    void attachModuleAttributes();
    void detachModuleAttributes();
    eDirection direction_ = eForward;
    std::size_t group_ = 0;
    int bracketMapping_ = 0;
    bool axiomDecomposition_ = false;
    std::atomic<std::size_t> iteration_{0};
    std::atomic<bool> earlyReturn_{false};
    bool frameDisplayed_ = true;
    bool animationEnabled_ = false;
    std::atomic<double> animationTimestep_{0.05};
    SelectionState selection_;
    ModuleClassList modules_;
    std::unordered_map<std::string, Alias> aliases_;
    std::unordered_map<ModuleClassPtr, std::shared_ptr<ModuleClassAttributes>> attributes_;
};

template<class Context>
class ContextMaintainer {
public:
    explicit ContextMaintainer(Context* context, bool activate = true)
        : context_(context), entered_(activate && !context->isCurrent()) {
        if (entered_) context_->makeCurrent();
    }
    ContextMaintainer(const ContextMaintainer&) = delete;
    ContextMaintainer& operator=(const ContextMaintainer&) = delete;
    ~ContextMaintainer() { if (entered_) context_->done(); }

private:
    Context* context_;
    bool entered_;
};

class ProductionBuffer {
public:
    void append(const AxialTree& production) { pending_.append(production); }
    void reset() { if (!pending_.empty()) pending_.clear(); }
    const AxialTree& get() const { return pending_; }
    void set(const AxialTree& production) { pending_ = production; }
    void swap(AxialTree& production) noexcept { pending_.swap(production); }

    std::optional<AxialTree> finish(std::optional<AxialTree> production) {
        if (pending_.empty()) return production;
        AxialTree result;
        using std::swap;
        swap(result, pending_);
        if (production) result.append(*production);
        return result;
    }

private:
    AxialTree pending_;
};

// Shared production operations with storage selected by the backend.
class LsysContextWithProduction : public LsysContext {
    friend class LsysContext;
public:
    class LPY_API ProductionScope {
    public:
        explicit ProductionScope(LsysContextWithProduction* context);
        ~ProductionScope();
        ProductionScope(const ProductionScope&) = delete;
        ProductionScope& operator=(const ProductionScope&) = delete;

    private:
        friend class LsysContextWithProduction;
        LsysContextWithProduction* context_;
        ProductionScope* previous_;
        ProductionBuffer buffer_;
    };

    LsysContextWithProduction* productionContext() final { return this; }
    static LsysContextWithProduction* currentProductionContext() {
        if (const auto* scope = activeProductionScope()) return scope->context_;
        auto* context = activeContext();
        return context ? context->productionContext() : nullptr;
    }

    void nproduce(const AxialTree& production) { activeProductionBuffer(true)->append(production); }
    void reset_nproduction() { if (auto* buffer = activeProductionBuffer(false)) buffer->reset(); }
    AxialTree get_nproduction() const {
        const auto* buffer = activeProductionBuffer(false);
        return buffer ? buffer->get() : AxialTree{};
    }
    void set_nproduction(const AxialTree& production) { activeProductionBuffer(true)->set(production); }
    bool hasPendingProduction() const {
        const auto* buffer = activeProductionBuffer(false);
        return buffer && !buffer->get().empty();
    }
    std::optional<AxialTree> finishProduction(std::optional<AxialTree> production) {
        auto* buffer = activeProductionBuffer(false);
        return buffer ? buffer->finish(std::move(production)) : std::move(production);
    }

protected:
    using LsysContext::LsysContext;
    LsysContextWithProduction() = default;
    LsysContextWithProduction(const LsysContextWithProduction& other, OptionRegistration registration)
        : LsysContext(other, registration) {}
    using PendingProduction = ProductionBuffer;

    virtual PendingProduction* productionBuffer(bool) const { return &pendingProduction_; }

private:
    mutable PendingProduction pendingProduction_;
    static LPY_API ProductionScope*& activeProductionScope();
    PendingProduction* activeProductionBuffer(bool create) const {
        if (auto* scope = activeProductionScope(); scope && scope->context_ == this)
            return &scope->buffer_;
        return productionBuffer(create);
    }
};

} // namespace core
