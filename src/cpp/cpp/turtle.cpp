// SPDX-License-Identifier: GPL-2.0-or-later
#include "lsystem.h"
#include "../core/render/axialtree.h"
#include "../core/render/text.h"
#include "../core/render/plot.h"
#include <cmath>
#include <iostream>

namespace lpy::cpp {
namespace {

class NativeTurtleArguments : public core::render::TurtleArguments {
public:
    explicit NativeTurtleArguments(core::ParamModule& module) : TurtleArguments(*module.getClass()), module_(module) {}

    std::size_t size() const override { return module_.size(); }

    real_t real(std::size_t index) const override {
        if (index < size()) {
            const auto value = field(index).scalar;
            switch (value.kind) {
            case detail::ScalarKind::Boolean: return value.boolean;
            case detail::ScalarKind::Signed: return static_cast<real_t>(value.signedInteger);
            case detail::ScalarKind::Unsigned: return static_cast<real_t>(value.unsignedInteger);
            case detail::ScalarKind::Real: return value.real;
            default: break;
            }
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
        if (index < size()) {
            const auto value = field(index).scalar;
            if (value.kind == detail::ScalarKind::Text) return std::string(value.text, value.textSize);
        }
        invalidArgument(index, "a string");
    }

    bool isNone(std::size_t) const override { return false; }

    void setVector(const TOOLS(Vector3)& vector) override {
        const auto count = size();
        if (count == 1 && field(0).coordinates) {
            writeVector(0, vector);
            return;
        }
        for (std::size_t i = 0; i < (count == 0 ? 3 : std::min<std::size_t>(count, 3)); ++i) {
            const auto value = static_cast<double>(vector[i]);
            if (count == 0) module_.editArguments<ParamModule::ParameterList>().push_back(value);
            else module_.editArguments<ParamModule::ParameterList>().set(i, value);
        }
    }

    void setFrame(const TOOLS(Vector3)& position, const TOOLS(Vector3)& heading,
                  const TOOLS(Vector3)& up, const TOOLS(Vector3)& left) override {
        if (size() != 4) error("The turtle frame requires four vector fields in module '" + name() + "'.");
        writeVector(0, position);
        writeVector(1, heading);
        writeVector(2, up);
        writeVector(3, left);
    }

    void warning(const std::string& message) const override { std::clog << message << '\n'; }
    void error(const std::string& message) const override { throw std::invalid_argument(message); }

protected:
    bool readObject(std::size_t index, Object& value, bool checkOnly) const override {
        if (auto* vector = std::get_if<TOOLS(Vector3)>(&value))
            return readVector<3>(index, *vector, checkOnly);
        if (auto* vector = std::get_if<TOOLS(Vector2)>(&value))
            return readVector<2>(index, *vector, checkOnly);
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
    detail::FieldView field(std::size_t index) const {
        return module_.readArguments<NativeArguments>().field(index);
    }
    template<std::size_t N, class Vector>
    bool readVector(std::size_t index, Vector& vector, bool checkOnly) const {
        if (index < size()) {
            const auto value = field(index);
            if (value.coordinates && value.coordinates->dimension == N) {
                if (!checkOnly) {
                    double coordinates[N];
                    value.coordinates->read(value.address, coordinates);
                    for (std::size_t i = 0; i < N; ++i) vector[i] = coordinates[i];
                }
                return true;
            }
        }
        if (!checkOnly) invalidArgument(index, "a vector");
        return false;
    }
    void writeVector(std::size_t index, const TOOLS(Vector3)& vector) {
        const auto info = field(index);
        if (!info.coordinates || info.coordinates->dimension != 3 || !info.coordinates->write)
            invalidArgument(index, "a writable three-dimensional vector");
        const double coordinates[] = {vector[0], vector[1], vector[2]};
        module_.editArguments<NativeArguments>().setCoordinates(index, coordinates);
    }
    [[noreturn]] void invalidArgument(std::size_t index, const char* expected) const {
        throw std::invalid_argument("Invalid parameter " + std::to_string(index + 1) +
                                    " in turtle module '" + name() + "': expected " + expected);
    }

    core::ParamModule& module_;
};

} // namespace

std::string formatField(const core::ParamModule& module, std::size_t index, const core::render::TextFormat& format, bool repr) {
    const auto value = module.readArguments<NativeArguments>().field(index).scalar;
    switch (value.kind) {
    case detail::ScalarKind::Boolean: return format.boolean(value.boolean, repr);
    case detail::ScalarKind::Signed: return format.integer(value.signedInteger, repr);
    case detail::ScalarKind::Unsigned: return format.unsignedInteger(value.unsignedInteger, repr);
    case detail::ScalarKind::Real: return format.real(value.real, repr);
    case detail::ScalarKind::Text: return format.text({value.text, value.textSize}, repr);
    case detail::ScalarKind::Object: return "<C++ object>";
    }
    throw std::logic_error("Unknown native field type");
}

const core::render::TurtleAdapter nativeTurtleAdapter{
    [](core::ParamModule& module, PGL::Turtle& turtle) {
        NativeTurtleArguments arguments(module);
        core::render::interpretModule(arguments, turtle);
    }
};

Lsystem::Lsystem()
{
    core::render::initializeModuleClasses();
}

namespace {
void nativeTurtleError(const std::string& message) { throw std::invalid_argument(message); }

struct ModelInterpreter : core::render::TreeInterpreter {
    ModelInterpreter(PGL::PglTurtle& turtle, LsysContext& context)
        : TreeInterpreter(turtle, nativeTurtleAdapter, nativeTurtleError), context(context) {}

    core::AxialTree lifecycle(DerivationHook hook, core::AxialTree& source) {
        if (hook == DerivationHook::StartInterpretation) begin();
        else turtle.setNoId();
        context.runHook(hook, source);
        return {};
    }

    LsysContext& context;
};
}

void Lsystem::applyTurtleQueries(core::AxialTree& commands) const
{
    core::ContextMaintainer<LsysContext> scope(&context_);
    PGL::PglTurtle turtle;
    core::render::TreeInterpreter(turtle, nativeTurtleAdapter, nativeTurtleError).run(commands);
}

PGL::ScenePtr Lsystem::renderScene(const core::AxialTree& commands) const
{
    core::ContextMaintainer<LsysContext> scope(&context_);
    PGL::PglTurtle turtle;
    return core::render::sceneFromCommands(commands, turtle, nativeTurtleAdapter, nativeTurtleError);
}

core::AxialTree Lsystem::interpret(core::AxialTree& source) const
{
    core::ContextMaintainer<LsysContext> scope(&context_);
    PGL::PglTurtle turtle;
    ModelInterpreter interpreter(turtle, context_);
    const auto rules = selectInterpretationRules(getGroup());
    return interpretTree(source, rules.empty() ? nullptr : &rules, interpreter, interpretationMaxDepth(), true);
}

PGL::ScenePtr Lsystem::sceneInterpretation(const core::AxialTree& source) const
{
    auto working = source;
    return sceneForWorkingTree(working);
}

PGL::ScenePtr Lsystem::sceneForWorkingTree(core::AxialTree& working) const
{
    core::ContextMaintainer<LsysContext> scope(&context_);
    PGL::PglTurtle turtle;
    const auto rules = selectInterpretationRules(getGroup());
    return core::render::makeScene(turtle, [&](PGL::PglTurtle& target) {
        ModelInterpreter interpreter(target, context_);
        if (working.empty()) interpreter.run(working);
        else interpretTree(working, rules.empty() ? nullptr : &rules, interpreter, interpretationMaxDepth(), false);
    });
}

void Lsystem::plotWorkingTree(core::AxialTree& source, bool reuseScene) const
{
    core::render::plotWorkingTree(source, lastComputedScene_, reuseScene,
        [this](core::AxialTree& tree) { return sceneForWorkingTree(tree); },
        [&](DerivationHook hook) { context_.runHook(hook, std::as_const(source)); });
}

void Lsystem::plot(const core::AxialTree& source, bool checkLastComputedScene) const {
    core::render::plotScene([&] {
        return lastComputedScene_.reuseOrCompute(checkLastComputedScene, [&] { return sceneInterpretation(source); });
    }, [&](DerivationHook hook) {
        core::ContextMaintainer<LsysContext> scope(&context_);
        context_.runHook(hook, source);
    });
}

} // namespace lpy::cpp
