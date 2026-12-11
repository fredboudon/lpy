// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../moduleclass.h"
#include <plantgl/algo/modelling/pglturtle.h>
#include <algorithm>
#include <variant>

namespace lpy::core::render {

// Backends translate their values at this boundary. Turtle commands only
// work with PlantGL and C++ types, including for overload selection.
class TurtleArguments {
public:
    using Object = std::variant<TOOLS(Vector2), TOOLS(Vector3), PGL::GeometryPtr, PGL::AppearancePtr,
                                PGL::MaterialPtr, PGL::ShapePtr, PGL::ScenePtr, PGL::Curve2DPtr,
                                PGL::LineicModelPtr, PGL::QuantisedFunctionPtr, bool, uchar_t>;

    explicit TurtleArguments(const core::ModuleClass& type) : type_(type) {}
    virtual ~TurtleArguments() = default;
    const core::ModuleClass& type() const { return type_; }
    const std::string& name() const { return type_.name; }
    virtual std::size_t size() const = 0;
    bool empty() const { return size() == 0; }

    virtual real_t real(std::size_t index) const = 0;
    virtual int integer(std::size_t index) const = 0;
    virtual bool boolean(std::size_t index) const = 0;
    virtual std::string string(std::size_t index) const = 0;
    virtual bool isNone(std::size_t index) const = 0;
    virtual void setVector(const TOOLS(Vector3)& vector) = 0;
    virtual void setFrame(const TOOLS(Vector3)& position, const TOOLS(Vector3)& heading,
                          const TOOLS(Vector3)& up, const TOOLS(Vector3)& left) = 0;
    virtual void warning(const std::string& message) const = 0;
    virtual void error(const std::string& message) const = 0;

    template<class T>
    class Extract {
    public:
        Extract(const TurtleArguments& args, std::size_t index) : args_(args), index_(index) {}
        bool check() const {
            Object value(std::in_place_type<T>);
            return args_.readObject(index_, value, true);
        }
        T operator()() const {
            Object value(std::in_place_type<T>);
            args_.readObject(index_, value, false);
            return std::get<T>(value);
        }
    private:
        const TurtleArguments& args_;
        std::size_t index_;
    };

    template<class T> Extract<T> extract(std::size_t index) const { return {*this, index}; }
    template<class T> T get(std::size_t index) const { return extract<T>(index)(); }

protected:
    virtual bool readObject(std::size_t index, Object& value, bool checkOnly) const = 0;

private:
    const core::ModuleClass& type_;
};

LPY_API std::string helpTurtle();
LPY_API std::string helpTurtle(const std::string& command);
LPY_API void initializeModuleClasses();
void clearModuleClasses();
LPY_API void interpretModule(TurtleArguments& arguments, PGL::Turtle& turtle);

// Query result layout. A single existing argument may accept the full vector;
// otherwise it receives x, just like the first of several scalar arguments.
template<class AppendVector, class WriteVector, class WriteScalar>
void writeTurtleVector(std::size_t count, const TOOLS(Vector3)& vector,
                       AppendVector appendVector, WriteVector writeVector, WriteScalar writeScalar) {
    if (count == 0) {
        appendVector(vector);
        return;
    }
    if (count == 1 && writeVector(vector)) return;
    for (auto remaining = std::min<std::size_t>(count, 3); remaining != 0; --remaining) {
        const auto index = remaining - 1;
        writeScalar(index, vector[index]);
    }
}

// Fill the frame in position, heading, up, left order and keep trailing fields.
template<class Replace, class Append>
void writeTurtleFrame(std::size_t count, const TOOLS(Vector3)& position, const TOOLS(Vector3)& heading,
                      const TOOLS(Vector3)& up, const TOOLS(Vector3)& left, Replace replace, Append append) {
    const TOOLS(Vector3)* frame[] = {&position, &heading, &up, &left};
    for (std::size_t index = 0; index < 4; ++index) {
        if (index < count) replace(index, *frame[index]);
        else append(*frame[index]);
    }
}

template<class String, class Interpret, class Advance>
void visitCommands(String& source, Interpret interpret, Advance advance) {
    for (auto& module : source) {
        interpret(module);
        advance();
    }
}

template<class String, class Interpret>
void interpretCommands(String& source, PGL::Turtle& turtle, Interpret interpret) {
    visitCommands(source, interpret, [&] { if (turtle.getId() != PGL::Shape::NOID) turtle.incId(); });
}

} // namespace lpy::core::render
