// SPDX-License-Identifier: GPL-2.0-or-later
#include "lsyscontext.h"
#include <exception>
#include <mutex>

LPY_BEGIN_NAMESPACE
namespace core {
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

LsysContext::LsysContext()
{
    // Keep both shared registries alive through destruction of static contexts.
    (void)stack();
    (void)ModuleClassTable::get();
}

LsysContext::LsysContext(const LsysContext& other)
    : return_if_no_matching(other.return_if_no_matching), optimizationLevel(other.optimizationLevel),
      direction_(other.direction_), group_(other.group_), axiomDecomposition_(other.axiomDecomposition_)
{
    (void)stack();
}

LsysContext& LsysContext::operator=(const LsysContext& other)
{
    return_if_no_matching = other.return_if_no_matching;
    optimizationLevel = other.optimizationLevel;
    direction_ = other.direction_;
    group_ = other.group_;
    bracketMapping_ = other.bracketMapping_;
    axiomDecomposition_ = other.axiomDecomposition_;
    enableEarlyReturn(false);
    return *this;
}

LsysContext::~LsysContext() { detachContext(); }

void LsysContext::resetDerivationState()
{
    forward();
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
    if (!state.current) state.current = &context;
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
        activate();
    } catch (...) {
        auto failure = std::current_exception();
        state.current = previous;
        state.suspended.pop_back();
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
    if (state.current == this) state.current = nullptr;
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

void LsysContext::addModule(const ModuleClassPtr& type) { modules_.push_back(type); }

void LsysContext::addModules(const ModuleClassList& types)
{
    modules_.insert(modules_.end(), types.begin(), types.end());
    const bool active = isCurrent();
    for (const auto& type : types) ModuleClassTable::get().activate(type, active);
}

bool LsysContext::removeModule(const ModuleClassPtr& type)
{
    const auto entry = std::find(modules_.begin(), modules_.end(), type);
    if (entry == modules_.end()) return false;
    modules_.erase(entry);
    return true;
}

void LsysContext::rememberAlias(const std::string& alias, const ModuleClassPtr& type, bool installed)
{
    if (alias != type->name) aliases_.insert_or_assign(alias, Alias{type, installed});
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
    auto& table = ModuleClassTable::get();
    for (auto& [name, alias] : aliases_) {
        if (alias.installed && table.find(name) == alias.type) table.remove(name);
        alias.installed = false;
    }
}

void LsysContext::deactivateModules()
{ for (const auto& type : modules_) type->desactivate(); }

void LsysContext::activate()
{
    activateModules();
    activateAliases();
}

void LsysContext::deactivate()
{
    deactivateAliases();
    deactivateModules();
}

void LsysContext::clearDeclarations()
{
    if (isCurrent()) {
        deactivateAliases();
        deactivateModules();
    }
    modules_.clear();
    aliases_.clear();
}

} // namespace core
LPY_END_NAMESPACE
