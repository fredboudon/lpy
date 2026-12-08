// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "moduleclass.h"
#include "global.h"
#include <atomic>
#include <optional>

namespace lpy::core {

class LPY_API LsysContext {
public:
    virtual ~LsysContext() = 0;

    static constexpr int DEFAULT_OPTIMIZATION_LEVEL = 1;
    bool return_if_no_matching = true;
    int optimizationLevel = DEFAULT_OPTIMIZATION_LEVEL;

    void setReturnIfNoMatching(bool enabled) { return_if_no_matching = enabled; }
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

    static LsysContext* activeContext();
    bool isCurrent() const { return activeContext() == this; }
    bool empty() const { return modules_.empty(); }
    ModuleClassList declaredModules() const { return modules_; }
    bool isDeclared(const ModuleClassPtr& type) const;
    bool isDeclared(const std::string& name) const;
    ModuleClassPtr declareModule(const std::string& name, const std::vector<std::string>& parameters);
    void declareModules(const ModuleClassList& types);
    void declareAlias(const std::string& alias, const ModuleClassPtr& type);
    ModuleClassPtr declareAlias(const std::string& alias, const std::string& target);
    void undeclareModule(const ModuleClassPtr& type);
    void undeclareModule(const std::string& name);

protected:
    LsysContext();
    LsysContext(const LsysContext& other);
    LsysContext& operator=(const LsysContext& other);

    void setIterationNb(std::size_t index) { iteration_.store(index, std::memory_order_relaxed); }
    void setAxiomDecomposition(bool enabled) { axiomDecomposition_ = enabled; }
    void resetDerivationState();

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
    void importModuleAttributes(const LsysContext& other);

private:
    struct Alias {
        ModuleClassPtr type;
        bool installed;
    };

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
    ModuleClassList modules_;
    std::unordered_map<std::string, Alias> aliases_;
    std::unordered_map<ModuleClassPtr, std::shared_ptr<ModuleClassAttributes>> attributes_;
};

template<class Context>
class ContextMaintainer {
public:
    explicit ContextMaintainer(Context* context) : context_(context), entered_(!context->isCurrent()) {
        if (entered_) context_->makeCurrent();
    }
    ContextMaintainer(const ContextMaintainer&) = delete;
    ContextMaintainer& operator=(const ContextMaintainer&) = delete;
    ~ContextMaintainer() { if (entered_) context_->done(); }

private:
    Context* context_;
    bool entered_;
};

template<class String>
class ProductionBuffer {
public:
    void append(const String& production) { pending_.append(production); }
    void reset() { if (!pending_.empty()) pending_.clear(); }
    const String& get() const { return pending_; }
    void set(const String& production) { pending_ = production; }

    std::optional<String> finish(std::optional<String> production) {
        if (pending_.empty()) return production;
        String result;
        using std::swap;
        swap(result, pending_);
        if (production) result.append(*production);
        return result;
    }

private:
    String pending_;
};

// Shared production operations with storage selected by the backend.
template<class String>
class LsysContextWithProduction : public LsysContext {
public:
    void nproduce(const String& production) { productionBuffer(true)->append(production); }
    void reset_nproduction() { if (auto* buffer = productionBuffer(false)) buffer->reset(); }
    String get_nproduction() const {
        const auto* buffer = productionBuffer(false);
        return buffer ? buffer->get() : String{};
    }
    void set_nproduction(const String& production) { productionBuffer(true)->set(production); }
    bool hasPendingProduction() const {
        const auto* buffer = productionBuffer(false);
        return buffer && !buffer->get().empty();
    }
    std::optional<String> finishProduction(std::optional<String> production) {
        auto* buffer = productionBuffer(false);
        return buffer ? buffer->finish(std::move(production)) : std::move(production);
    }

protected:
    using PendingProduction = ProductionBuffer<String>;

    virtual PendingProduction* productionBuffer(bool create) const = 0;
};

} // namespace core
