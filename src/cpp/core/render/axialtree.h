// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../axialtree.h"
#include "../lsyscontext.h"
#include "../stringmatching.h"
#include "turtle.h"
#include <functional>
#include <type_traits>
#include <utility>

namespace lpy::core::render {

// A storage layout supplies this adapter once, independently of the L-system
// that owns the turtle. Modules without a block use the caller's default.
struct TurtleAdapter {
    void (*apply)(ParamModule&, PGL::Turtle&);

    // The view converts only the requested fields and writes query results
    // back to the supplied module. The core dispatches the turtle command.
    // Backends with a typed module wrapper publish it after successful dispatch.
    template<class Arguments, class ModuleView = ParamModule>
    static constexpr TurtleAdapter fromArguments() {
        return {[](ParamModule& module, PGL::Turtle& turtle) {
            const auto apply = [&turtle](ModuleView& view) {
                Arguments arguments(view);
                lpy::core::render::interpretModule(arguments, turtle);
            };
            if constexpr (std::is_same_v<ModuleView, ParamModule>) {
                apply(module);
            } else {
                ModuleView view(module);
                apply(view);
                module = view;
            }
        }};
    }
};

class TreeInterpreter {
public:
    using Error = void (*)(const std::string&);
    TreeInterpreter(PGL::Turtle& turtle, const TurtleAdapter& fallback, Error error)
        : turtle(turtle), fallback_(fallback), error_(error) {}

    void interpret(ParamModule& module) const {
        const auto* adapter = module.turtleAdapter();
        (adapter ? *adapter : fallback_).apply(module, turtle);
    }
    void begin() { turtle.start(); turtle.setNoId(); }
    void start() { turtle.setId(0); }
    void stop() {
        turtle.stop();
        if (!turtle.emptyStack()) error_("Ill-formed string in interpretation: unmatched brackets");
    }
    void incId(std::size_t count) { turtle.incId(count); }
    bool earlyReturn() const { return false; }
    template<class Args> void parameters(Args&) const {}
    void setHookContext(LsysContext& context) { hookContext_ = &context; }

    AxialTree lifecycle(DerivationHook hook, AxialTree& source) {
        const auto& input = source;
        if (hookContext_) return lifecycle(hook, input, *hookContext_, &source);
        return lifecycle(hook, input);
    }

    AxialTree lifecycle(DerivationHook hook, const AxialTree&) {
        if (hook == DerivationHook::StartInterpretation) begin();
        else turtle.setNoId();
        return {};
    }

    AxialTree lifecycle(DerivationHook hook, const AxialTree& source, LsysContext& context,
                        AxialTree* editable = nullptr) {
        lifecycle(hook, source);
        return context.invokeHook({hook, source, editable, &turtle}).commands;
    }

    void commands(AxialTree& tree) {
        // Preserve borrowed module views for turtle queries.
        auto modules = tree.borrowModules();
        interpretCommands(*modules, turtle, [&](ParamModule& module) { interpret(module); });
    }
    void run(AxialTree& tree) { begin(); start(); commands(tree); stop(); }

    void run(AxialTree& tree, const StringMatching& matching) {
        begin();
        auto id = matching.begin();
        turtle.setId(*id);
        auto modules = tree.borrowModules();
        visitCommands(*modules, [&](ParamModule& module) { interpret(module); }, [&] {
            if (turtle.getId() != PGL::Shape::NOID) turtle.setId(*id);
            ++id;
        });
        stop();
    }

protected:
    PGL::Turtle& turtle;
private:
    TurtleAdapter fallback_;
    Error error_;
    LsysContext* hookContext_ = nullptr;
};

template<class Arguments>
class RuleInterpreter : public TreeInterpreter {
public:
    using PrepareArguments = std::function<void(Arguments&)>;

    RuleInterpreter(TreeInterpreter interpreter, PrepareArguments prepare)
        : TreeInterpreter(std::move(interpreter)), prepare_(std::move(prepare)) {}

    void parameters(Arguments& arguments) const {
        if (prepare_) prepare_(arguments);
    }

private:
    PrepareArguments prepare_;
};

} // namespace lpy::core::render
