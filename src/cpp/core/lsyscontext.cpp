// SPDX-License-Identifier: GPL-2.0-or-later
#include "lsyscontext.h"
#include "parsing/lpy_parser.h"
#include <exception>
#include <mutex>

namespace lpy::core {
namespace {
struct ContextStack {
    LsysContext* current = nullptr;
    std::vector<LsysContext*> suspended;
    std::recursive_mutex mutex;
};

ContextStack& stack()
{
    static ContextStack state;
    return state;
}
} // namespace

std::array<std::atomic<int>, MatchingOverrides::Count> MatchingOverrides::active_{{-1, -1, -1}};

void MatchingOverrides::publish(const Values& values)
{
    for (std::size_t i = 0; i < values.size(); ++i)
        active_[i].store(values[i], std::memory_order_relaxed);
}

LsysContextWithProduction::ProductionScope*& LsysContextWithProduction::activeProductionScope()
{
    static thread_local ProductionScope* scope = nullptr;
    return scope;
}

LsysContextWithProduction::ProductionScope::ProductionScope(LsysContextWithProduction* context)
    : context_(context), previous_(activeProductionScope())
{
    activeProductionScope() = this;
}

LsysContextWithProduction::ProductionScope::~ProductionScope()
{
    activeProductionScope() = previous_;
}

LsysContext::LsysContext(OptionRegistration registration)
{
    // Keep both shared registries alive through destruction of static contexts.
    (void)stack();
    (void)ModuleClassTable::get();
    if (registration == OptionRegistration::Standard) addStandardOptions();
}

LsysContext::LsysContext(const LsysContext& other, OptionRegistration registration)
    : return_if_no_matching(other.return_if_no_matching), optimizationLevel(other.optimizationLevel),
      direction_(other.direction_), cyclic_(other.cyclic_), group_(other.group_), axiomDecomposition_(other.axiomDecomposition_),
      frameDisplayed_(other.frameDisplayed_), animationEnabled_(other.animationEnabled_),
      animationTimestep_(other.get_animation_timestep()), selection_{other.isSelectionAlwaysRequired(), false, {}}
{
    (void)stack();
    if (registration == OptionRegistration::Standard) {
        addStandardOptions();
        copyMatchingOptions(other);
    }
}

LsysContext& LsysContext::operator=(const LsysContext& other)
{
    return_if_no_matching = other.return_if_no_matching;
    optimizationLevel = other.optimizationLevel;
    direction_ = other.direction_;
    cyclic_ = other.cyclic_;
    group_ = other.group_;
    bracketMapping_ = other.bracketMapping_;
    axiomDecomposition_ = other.axiomDecomposition_;
    frameDisplayed_ = other.frameDisplayed_;
    animationEnabled_ = other.animationEnabled_;
    set_animation_timestep(other.get_animation_timestep());
    enableEarlyReturn(false);
    selection_.alwaysRequired = other.isSelectionAlwaysRequired();
    selection_.requested = false;
    copyMatchingOptions(other);
    return *this;
}

LsysContext::~LsysContext() { detachContext(); }

void LsysContext::addStandardOptions()
{
    addModuleDeclarationOption();
    addExecutionOption(ExecutionOption::Optimization);
    addExecutionOption(ExecutionOption::NoMatch);
    addExecutionOption(ExecutionOption::AxiomDecomposition);
    addExecutionOption(ExecutionOption::BracketMapping);
    addExecutionOption(ExecutionOption::Selection);
    addMatchingOptions();
}

void LsysContext::addModuleDeclarationOption()
{
    auto* option = options.add("Module declaration", "Specify whether modules must be declared before use.", "Compilation");
    option->addValue("On the fly", &ModuleClassTable::setMandatoryDeclaration, false, "Declare modules on first use.");
    option->addValue("Mandatory", &ModuleClassTable::setMandatoryDeclaration, true, "Require a declaration before use.");
    option->setGlobal(true);
}

void LsysContext::addExecutionOption(ExecutionOption entry)
{
    switch (entry) {
    case ExecutionOption::Optimization: {
        auto* option = options.add("Optimization", "Specify the level of optimization to use", "Compilation");
        option->addValue("Level 0", this, &LsysContext::setOptimizationLevel, 0, "Use Level 0.");
        option->addValue("Level 1", this, &LsysContext::setOptimizationLevel, 1, "Use Level 1.");
        option->addValue("Level 2", this, &LsysContext::setOptimizationLevel, 2, "Use Level 2.");
        option->setDefault(DEFAULT_OPTIMIZATION_LEVEL);
        break;
    }
    case ExecutionOption::NoMatch: {
        auto* option = options.add("Early return when no matching",
                                   "Stop derivation when the last iteration had no match.", "Processing");
        option->addValue("Disabled", this, &LsysContext::setReturnIfNoMatching, false, "Disable early return.");
        option->addValue("Enabled", this, &LsysContext::setReturnIfNoMatching, true, "Enable early return.");
        break;
    }
    case ExecutionOption::AxiomDecomposition: {
        auto* option = options.add("Axiom decomposition", "Specify whether to decompose the axiom immediately.", "Processing");
        option->addValue("Disabled", this, &LsysContext::enableAxiomDecomposition, false, "Keep the axiom as defined.");
        option->addValue("Enabled", this, &LsysContext::enableAxiomDecomposition, true, "Decompose the axiom.");
        break;
    }
    case ExecutionOption::BracketMapping: {
        auto* option = options.add("Bracket mapping optimization", "Set when to map brackets during traversal.", "Processing");
        option->addValue("Disabled", this, &LsysContext::setBracketMappingOptimLevel, 0, "Disable brackets mapping optimization.");
        option->addValue("On the fly", this, &LsysContext::setBracketMappingOptimLevel, 1, "Map brackets during traversal.");
        option->addValue("As preprocessing", this, &LsysContext::setBracketMappingOptimLevel, 2, "Map brackets before each step.");
        break;
    }
    case ExecutionOption::Selection: {
        auto* option = options.add("Selection Always Required", "Read the selection before each derivation step.", "Interaction");
        option->addValue("Disabled", this, &LsysContext::setSelectionAlwaysRequired, false, "Disable Selection Check.");
        option->addValue("Enabled", this, &LsysContext::setSelectionAlwaysRequired, true, "Enable Selection Check.");
        break;
    }
    }
}

void LsysContext::addMatchingOptions()
{
    using Setting = MatchingOverrides::Setting;
    const auto add = [&](Setting setting, const char* name, const char* description,
                         std::initializer_list<std::pair<const char*, const char*>> values, std::size_t fallback) {
        auto* option = options.add(name, description, "Matching");
        for (const auto& [label, help] : values)
            option->addValue(label, this, &LsysContext::updateMatchingOption, setting, help);
        option->setDefault(fallback);
        matchingOptions_[setting] = option;
    };
    add(Setting::Module, "Module matching", "Select how a module matches a rule pattern.", {
        {"Simple", "Match module names and argument counts."},
        {"Extension : *args", "Allow variadic module arguments."},
        {"Extensions : *args and arg value constraints", "Allow variadic arguments and value constraints."}
    }, MatchingModes::eDefaultModuleMatching);
    add(Setting::Inheritance, "Module inheritance", "Allow matching through module inheritance.", {
        {"Disabled", "Match independently of module inheritance."},
        {"Enabled", "Match derived modules when their parameters are compatible."}
    }, 0);
    add(Setting::String, "String matching", "Select how context queries traverse the input.", {
        {"As String", "Traverse a flat sequence."},
        {"As AxialTree", "Traverse according to the tree connectivity."},
        {"As Multi-level AxialTree", "Traverse using module levels."},
        {"As Multiscale AxialTree", "Traverse using module scales."}
    }, MatchingModes::eDefaultStringMatching);
}

void LsysContext::updateMatchingOption(MatchingOverrides::Setting setting)
{
    const auto selected = matchingOptions_[setting]->selection();
    matching_[setting] = selected.explicitChoice ? static_cast<int>(selected.value) : -1;
    if (isCurrent()) publishMatchingOptions();
}

void LsysContext::publishMatchingOptions() const
{
    MatchingOverrides::publish(matching_);
}

void LsysContext::activateMatchingOptions()
{
    for (std::size_t i = 0; i < matchingOptions_.size(); ++i) {
        if (const auto* option = matchingOptions_[i]) {
            const auto selected = option->selection();
            matching_[i] = selected.explicitChoice ? static_cast<int>(selected.value) : -1;
        }
    }
    if (isCurrent()) publishMatchingOptions();
}

void LsysContext::activateNonMatchingOptions()
{
    for (auto* option : options)
        if (!option->empty() && std::find(matchingOptions_.begin(), matchingOptions_.end(), option) == matchingOptions_.end())
            option->activateSelection();
}

void LsysContext::activateOptions()
{
    activateNonMatchingOptions();
    activateMatchingOptions();
}

void LsysContext::copyMatchingOptions(const LsysContext& other)
{
    for (std::size_t i = 0; i < matchingOptions_.size(); ++i)
        if (matchingOptions_[i] && other.matchingOptions_[i])
            matchingOptions_[i]->restoreSelection(other.matchingOptions_[i]->selection());
    matching_ = other.matching_;
    if (isCurrent()) publishMatchingOptions();
}

void LsysContext::syncOptionSelection(const char* name, std::size_t selection)
{
    auto* option = options.find(name);
    if (option && option->getCurrentValueId() != selection) option->setSelection(selection);
}

void LsysContext::setReturnIfNoMatching(bool enabled)
{
    return_if_no_matching = enabled;
    syncOptionSelection("Early return when no matching", enabled);
}

void LsysContext::enableAxiomDecomposition(bool enabled)
{
    if (axiomDecompositionEnabled() == enabled) return;
    setAxiomDecomposition(enabled);
    syncOptionSelection("Axiom decomposition", enabled);
}

void LsysContext::setSelectionAlwaysRequired(bool enabled)
{
    if (selection_.alwaysRequired == enabled) return;
    selection_.alwaysRequired = enabled;
    syncOptionSelection("Selection Always Required", enabled);
}

void LsysContext::requestSelection(const std::string& message)
{
    selection_.message = message;
    selection_.requested = true;
    frameDisplay(true);
}

HookResult LsysContext::invokeHook(const HookEvent& event)
{
    if (event.editable) onDerivationHook(event.hook, *event.editable);
    else if (event.hook == DerivationHook::PostDraw) {
        auto working = event.input;
        onDerivationHook(event.hook, working);
    }
    return {};
}

void LsysContext::clear()
{
    resetDerivationState();
    selection_.alwaysRequired = false;
    selection_.requested = false;
    resetBackendState();
    clearDeclarations();
    if (auto* production = productionContext()) production->reset_nproduction();
    clearBackendResources();
}

LsysContext::ExecutionState LsysContext::executionState() const
{
    return {getDirection(), isCyclic(), getGroup(), getIterationNb(), brackectMappingOptimLevel(),
            optimizationLevel, axiomDecompositionEnabled(), isEarlyReturnEnabled(),
            return_if_no_matching, isFrameDisplayed(), isAnimationEnabled(), get_animation_timestep(), selection_};
}

void LsysContext::restoreExecutionState(const ExecutionState& saved)
{
    setDirection(saved.direction);
    setCyclic(saved.cyclic);
    useGroup(saved.group);
    setIterationNb(saved.iteration);
    setBracketMappingOptimLevel(saved.bracketMapping);
    setOptimizationLevel(saved.optimizationLevel);
    setAxiomDecomposition(saved.axiomDecomposition);
    enableEarlyReturn(saved.earlyReturn);
    return_if_no_matching = saved.returnIfNoMatching;
    frameDisplay(saved.frameDisplayed);
    setAnimationEnabled(saved.animationEnabled);
    set_animation_timestep(saved.animationTimestep);
    selection_ = saved.selection;
}

LsysContext::LoadCheckpoint::LoadCheckpoint(LsysContext& context)
    : context_(context), execution_(context.executionState()), productionContext_(context.productionContext()),
      production_(productionContext_ ? productionContext_->get_nproduction() : AxialTree{}), matching_(context.matching_)
{
    for (const auto& type : ModuleClassTable::get().getClasses(true))
        parameterNames_.emplace_back(type, type->declaredParameterNames());
    for (auto* option : context.options)
        selections_.emplace_back(option, option->selection());
}

void LsysContext::LoadCheckpoint::detachDeclarations()
{
    context_.swapDeclarations(declarations_);
}

void LsysContext::LoadCheckpoint::restoreBindings()
{
    context_.swapDeclarations(declarations_);
    for (auto& [type, names] : parameterNames_) type->swapParameterNames(names);
}

void LsysContext::LoadCheckpoint::restoreExecution()
{
    for (const auto& [option, selection] : selections_)
        if (!(option->selection() == selection)) option->restoreSelection(selection);
    context_.matching_ = matching_;
    if (context_.isCurrent()) {
        context_.publishMatchingOptions();
        context_.activateNonMatchingOptions();
    }
    context_.restoreExecutionState(execution_);
    if (productionContext_) productionContext_->set_nproduction(production_);
}

void LsysContext::resetDerivationState()
{
    forward();
    setCyclic(false);
    useGroup(0);
    setIterationNb(0);
    enableEarlyReturn(false);
}

LsysContext* LsysContext::activeContext()
{
    auto& state = stack();
    const std::lock_guard lock(state.mutex);
    return state.current;
}

LsysContext* LsysContext::installDefaultContext(LsysContext& context)
{
    auto& state = stack();
    const std::lock_guard lock(state.mutex);
    if (!state.current) {
        state.current = &context;
        context.activateMatchingOptions();
    }
    return state.current;
}

void LsysContext::enterContext()
{
    auto& state = stack();
    const std::lock_guard lock(state.mutex);
    auto* previous = state.current;
    state.suspended.push_back(previous);
    state.current = this;
    try {
        if (previous) previous->suspend(this);
        activateMatchingOptions();
        activate();
    } catch (...) {
        auto failure = std::current_exception();
        state.current = previous;
        state.suspended.pop_back();
        MatchingOverrides::publish(previous ? previous->matching_ : MatchingOverrides::defaults);
        try {
            deactivate();
            if (previous) previous->resume(this);
        } catch (...) {
            // Report the original activation error after restoring the stack.
        }
        std::rethrow_exception(failure);
    }
}

bool LsysContext::leaveContext()
{
    auto& state = stack();
    const std::lock_guard lock(state.mutex);
    if (state.current != this || state.suspended.empty()) return false;
    auto* previous = state.suspended.back();
    state.suspended.pop_back();
    state.current = previous;
    MatchingOverrides::publish(previous ? previous->matching_ : MatchingOverrides::defaults);
    deactivate();
    if (previous) previous->resume(this);
    return true;
}

void LsysContext::detachContext() noexcept
{
    auto& state = stack();
    const std::lock_guard lock(state.mutex);
    while (state.current == this && !state.suspended.empty()) {
        try { leaveContext(); }
        catch (...) { /* The stack has already been updated by leaveContext. */ }
    }
    if (state.current == this) {
        state.current = nullptr;
        MatchingOverrides::publish(MatchingOverrides::defaults);
    }
    const bool nested = !state.suspended.empty();
    state.suspended.erase(std::remove(state.suspended.begin(), state.suspended.end(), this), state.suspended.end());
    if (nested && state.suspended.empty()) state.suspended.push_back(nullptr);
}

void LsysContext::unwindTo(LsysContext& context)
{
    auto& state = stack();
    const std::lock_guard lock(state.mutex);
    while (state.current && state.current != &context && state.current->leaveContext()) {}
}

bool LsysContext::isDeclared(const ModuleClassPtr& type) const
{ return std::find(modules_.begin(), modules_.end(), type) != modules_.end(); }

ModuleClassPtr LsysContext::findScopedModule(const std::string& name) const
{
    const auto alias = aliases_.find(name);
    if (alias != aliases_.end()) return alias->second.type;
    const auto type = ModuleClassTable::get().findRegistered(name);
    return type && type->name == name && isDeclared(type) ? type : ModuleClassPtr{};
}

bool LsysContext::isDeclared(const std::string& name) const
{ return bool(findScopedModule(name)); }

void LsysContext::addModule(const ModuleClassPtr& type)
{
    if (!type) throw std::invalid_argument("Invalid module class");
    if (!isDeclared(type)) modules_.push_back(type);
}

ModuleClassPtr LsysContext::declareModule(const std::string& name)
{
    auto& table = ModuleClassTable::get();
    const bool wasActive = bool(table.find(name));
    auto type = table.declare(name);
    addModule(type);
    if (!wasActive && !isCurrent()) type->desactivate();
    return type;
}

ModuleClassPtr LsysContext::declareModule(const std::string& name, const std::vector<std::string>& parameters)
{
    auto type = declareModule(name);
    type->setParameterNames(parameters);
    return type;
}

void LsysContext::declareModules(const ModuleClassList& types)
{
    const bool active = isCurrent();
    for (const auto& type : types) {
        addModule(type);
        if (active) ModuleClassTable::get().activate(type);
    }
}

void LsysContext::undeclareModule(const ModuleClassPtr& type)
{
    const auto entry = std::find(modules_.begin(), modules_.end(), type);
    if (entry == modules_.end())
        throw std::invalid_argument("Cannot undeclare module '" + (type ? type->name : std::string{}) +
                                    "'. Not declared in this scope.");
    for (auto alias = aliases_.begin(); alias != aliases_.end();) {
        if (alias->second.type != type) {
            ++alias;
            continue;
        }
        removeAlias(alias->first, alias->second);
        alias = aliases_.erase(alias);
    }
    const auto attributes = attributes_.find(type);
    if (attributes != attributes_.end()) {
        if (type->contextAttributes() == attributes->second) type->setContextAttributes(nullptr);
        attributes_.erase(attributes);
    }
    if (isCurrent()) type->desactivate();
    modules_.erase(entry);
}

void LsysContext::undeclareModule(const std::string& name)
{
    const auto alias = aliases_.find(name);
    if (alias != aliases_.end()) {
        removeAlias(name, alias->second);
        aliases_.erase(alias);
        return;
    }
    if (auto type = findScopedModule(name)) undeclareModule(type);
    else throw std::invalid_argument("Cannot undeclare module '" + name + "'. Not declared in this scope.");
}

void LsysContext::declareAlias(const std::string& name, const ModuleClassPtr& type)
{
    if (!type) throw std::invalid_argument("Invalid module class for alias");
    if (name == type->name) return;
    const bool active = isCurrent();
    if (active) ModuleClassTable::get().alias(name, type);
    aliases_.insert_or_assign(name, Alias{type, active});
}

ModuleClassPtr LsysContext::declareAlias(const std::string& name, const std::string& target)
{
    auto type = findScopedModule(target);
    if (!type) type = ModuleClassTable::get().findRegistered(target);
    if (!type) throw std::invalid_argument("Undefined module '" + target + "' for alias.");
    declareAlias(name, type);
    return type;
}

void LsysContext::removeAlias(const std::string& name, const Alias& alias)
{
    if (alias.installed && ModuleClassTable::get().find(name) == alias.type)
        ModuleClassTable::get().remove(name);
}

void LsysContext::validateScopedAliasName(const std::string& name)
{
    const auto existing = ModuleClassTable::get().findRegistered(name);
    if (!existing) return;
    // Installed scope aliases are removed when switching or replacing that context.
    if (const auto* active = activeContext()) {
        const auto alias = active->aliases_.find(name);
        if (alias != active->aliases_.end() && alias->second.installed && alias->second.type == existing)
            return;
    }
    throw std::invalid_argument("Redeclaration of alias '" + name + "' (previously '" + existing->name + "')");
}

void LsysContext::activateModules()
{ for (const auto& type : modules_) ModuleClassTable::get().activate(type); }

void LsysContext::activateAliases()
{
    for (auto& [name, alias] : aliases_) {
        if (alias.installed) continue;
        ModuleClassTable::get().alias(name, alias.type);
        alias.installed = true;
    }
}

void LsysContext::deactivateAliases()
{
    for (auto& [name, alias] : aliases_) {
        removeAlias(name, alias);
        alias.installed = false;
    }
}

void LsysContext::deactivateModules()
{ for (const auto& type : modules_) type->desactivate(); }

void LsysContext::activate()
{
    activateModules();
    attachModuleAttributes();
    activateAliases();
}

void LsysContext::deactivate()
{
    deactivateAliases();
    detachModuleAttributes();
    deactivateModules();
}

void LsysContext::setModuleAttributes(const ModuleClassPtr& type, std::shared_ptr<ModuleClassAttributes> attributes)
{
    attributes_.insert_or_assign(type, attributes);
    if (isCurrent()) type->setContextAttributes(std::move(attributes));
}

void LsysContext::importModuleDeclarations(const LsysContext& other)
{
    declareModules(other.modules_);
    for (const auto& [type, attributes] : other.attributes_) attributes_.insert_or_assign(type, attributes);
}

void LsysContext::applyModuleDeclarations(const std::vector<syntax::ModuleDeclaration>& declarations)
{
    for (const auto& entry : declarations) {
        if (entry.alias) declareAlias(entry.name, *entry.alias);
        else if (entry.hasParameterText) declareModule(entry.name, entry.parameters);
        else declareModule(entry.name);
    }
}

void LsysContext::undeclareModules(const std::vector<std::string>& names)
{
    for (const auto& name : names) undeclareModule(name);
}

void LsysContext::setModuleScales(const std::vector<std::string>& names, int scale)
{
    if (names.empty()) return;
    ContextMaintainer scope(this);
    for (const auto& name : names) {
        if (auto type = ModuleClassTable::get().getClass(name)) {
            prepareModuleMetadata(*type);
            type->setScale(scale);
        }
    }
}

void LsysContext::replaceLoadedDeclarations(const ModuleClassList& modules, const LoadedAliases& aliases,
                                            LoadedAttributes attributes)
{
    struct StagedContext : LsysContext {
        StagedContext() : LsysContext(OptionRegistration::Deferred) {}
    } loaded;
    loaded.declareModules(modules);
    for (auto& [type, metadata] : attributes) loaded.setModuleAttributes(type, std::move(metadata));
    for (const auto& [name, type] : aliases) loaded.declareAlias(name, type);
    // Clearing a nonempty AxialTree allocates. Prepare its replacement before
    // publishing the declarations so the final buffer swap cannot fail.
    auto* production = productionContext();
    auto* buffer = production ? production->activeProductionBuffer(false) : nullptr;
    std::optional<AxialTree> emptyProduction;
    if (buffer && !buffer->get().empty()) emptyProduction.emplace();

    Declarations declarations;
    loaded.swapDeclarations(declarations);
    try {
        swapDeclarations(declarations);
    } catch (...) {
        swapDeclarations(declarations);
        throw;
    }
    resetDerivationState();
    if (emptyProduction) buffer->swap(*emptyProduction);
}

void LsysContext::attachModuleAttributes()
{
    for (const auto& [type, attributes] : attributes_) type->setContextAttributes(attributes);
}

void LsysContext::detachModuleAttributes()
{
    for (const auto& [type, attributes] : attributes_) {
        if (type->contextAttributes() == attributes) type->setContextAttributes(nullptr);
    }
}

void LsysContext::clearDeclarations()
{
    if (isCurrent()) {
        deactivateAliases();
        detachModuleAttributes();
        deactivateModules();
    }
    modules_.clear();
    aliases_.clear();
    attributes_.clear();
}

void LsysContext::swapDeclarations(Declarations& other)
{
    const bool active = isCurrent();
    if (active) LsysContext::deactivate();
    modules_.swap(other.modules);
    aliases_.swap(other.aliases);
    attributes_.swap(other.attributes);
    if (active) LsysContext::activate();
}

} // namespace core
