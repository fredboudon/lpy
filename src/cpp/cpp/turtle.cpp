// SPDX-License-Identifier: GPL-2.0-or-later
#include "lsystem.h"
#include "../render/turtle.h"
#include <cmath>
#include <iostream>

LPY_BEGIN_NAMESPACE
namespace cpp {
namespace {

class NativeTurtleArguments : public render::TurtleArguments {
public:
    explicit NativeTurtleArguments(ParamModule& module) : TurtleArguments(*module.getClass()), module_(module) {}

    std::size_t size() const override { return module_.size(); }

    real_t real(std::size_t index) const override {
        if (index < size()) {
            return std::visit([&](const auto& value) -> real_t {
                if constexpr (std::is_arithmetic_v<std::decay_t<decltype(value)>>) return value;
                else invalidArgument(index, "a number");
            }, std::as_const(module_).getAt(index));
        }
        invalidArgument(index, "a number");
    }

    int integer(std::size_t index) const override {
        const auto value = real(index);
        if (!std::isfinite(value) || value != std::trunc(value) ||
            value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max())
            invalidArgument(index, "an integer");
        return static_cast<int>(value);
    }

    bool boolean(std::size_t index) const override {
        const auto value = real(index);
        if (value != 0 && value != 1) invalidArgument(index, "a boolean");
        return value != 0;
    }

    std::string string(std::size_t index) const override {
        if (index < size())
            if (const auto* value = std::get_if<std::string>(&std::as_const(module_).getAt(index))) return *value;
        invalidArgument(index, "a string");
    }

    bool isNone(std::size_t) const override { return false; }

    void setVector(const TOOLS(Vector3)& vector) override {
        const auto count = size();
        for (std::size_t i = 0; i < (count == 0 ? 3 : std::min<std::size_t>(count, 3)); ++i) {
            const auto value = static_cast<double>(vector[i]);
            if (count == 0) module_.append(value);
            else module_.setAt(i, value);
        }
    }

    void setFrame(const TOOLS(Vector3)&, const TOOLS(Vector3)&,
                  const TOOLS(Vector3)&, const TOOLS(Vector3)&) override {
        error("The turtle frame requires vector arguments in module '" + name() + "'.");
    }

    void warning(const std::string& message) const override { std::clog << message << '\n'; }
    void error(const std::string& message) const override { throw std::invalid_argument(message); }

protected:
    bool readObject(std::size_t index, Object& value, bool checkOnly) const override {
        if (auto* result = std::get_if<bool>(&value)) {
            if (!checkOnly) *result = boolean(index);
            return true;
        }
        if (auto* result = std::get_if<uchar_t>(&value)) {
            if (!checkOnly) {
                const auto channel = integer(index);
                if (channel < 0 || channel > std::numeric_limits<uchar_t>::max()) invalidArgument(index, "a color channel");
                *result = static_cast<uchar_t>(channel);
            }
            return true;
        }
        if (checkOnly) return false;
        invalidArgument(index, "a PlantGL object");
    }

private:
    [[noreturn]] void invalidArgument(std::size_t index, const char* expected) const {
        throw std::invalid_argument("Invalid parameter " + std::to_string(index + 1) +
                                    " in turtle module '" + name() + "': expected " + expected);
    }

    ParamModule& module_;
};

struct NativeTurtleInterpreter {
    PGL::Turtle& turtle;

    void interpret(ParamModule& module) const {
        NativeTurtleArguments arguments(module);
        render::interpretModule(arguments, turtle);
    }
    void parameters(MatchArguments&) const {}
    void incId(std::size_t count) const { turtle.incId(count); }
    bool earlyReturn() const { return false; }
};

} // namespace

Lsystem::Lsystem()
{
    render::initializeModuleClasses();
}

PGL::ScenePtr Lsystem::sceneInterpretation(const AxialTree& source) const
{
    core::ContextMaintainer<LsysContext> scope(&context_);
    auto working = source;
    PGL::PglTurtle turtle;
    turtle.start();
    turtle.setId(0);
    NativeTurtleInterpreter interpreter{turtle};

    const auto rules = selectRules(eInterpretation, getGroup(), eForward);
    if (rules.empty()) {
        render::interpretCommands(working, turtle, [&](ParamModule& module) { interpreter.interpret(module); });
    } else traverseInterpretation(working, rules, interpretationMaxDepth(), interpreter, nullptr);

    turtle.stop();
    if (!turtle.emptyStack()) throw std::invalid_argument("Ill-formed string in interpretation: unmatched brackets");
    return turtle.getScene();
}

} // namespace cpp
LPY_END_NAMESPACE
