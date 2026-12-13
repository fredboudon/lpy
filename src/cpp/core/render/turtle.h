// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../moduleclass.h"
#include <plantgl/algo/modelling/pglturtle.h>
#include <algorithm>
#include <type_traits>
#include <utility>
#include <variant>

namespace lpy::core::render {

// Backends translate their values at this boundary. Turtle commands only
// work with PlantGL and C++ types, including for overload selection.
class TurtleArguments {
public:
    using Object = std::variant<TOOLS(Vector2), TOOLS(Vector3), PGL::GeometryPtr, PGL::AppearancePtr,
                                PGL::MaterialPtr, PGL::ShapePtr, PGL::ScenePtr, PGL::Curve2DPtr,
                                PGL::LineicModelPtr, PGL::QuantisedFunctionPtr, bool, uchar_t,
                                real_t, int, std::string>;

    explicit TurtleArguments(const core::ModuleClass& type) : type_(type) {}
    virtual ~TurtleArguments() = default;
    const core::ModuleClass& type() const { return type_; }
    const std::string& name() const { return type_.name; }
    virtual std::size_t size() const = 0;
    bool empty() const { return size() == 0; }

    virtual real_t real(std::size_t index) const { return get<real_t>(index); }
    virtual int integer(std::size_t index) const { return get<int>(index); }
    virtual bool boolean(std::size_t index) const { return get<bool>(index); }
    virtual std::string string(std::size_t index) const { return get<std::string>(index); }
    virtual bool isNone(std::size_t) const { return false; }
    virtual LPY_API void setVector(const TOOLS(Vector3)& vector);
    virtual LPY_API void setFrame(const TOOLS(Vector3)& position, const TOOLS(Vector3)& heading,
                                 const TOOLS(Vector3)& up, const TOOLS(Vector3)& left);
    virtual LPY_API void warning(const std::string& message) const;
    virtual LPY_API void error(const std::string& message) const;

    template<class T>
    class Extract {
    public:
        Extract(const TurtleArguments& args, std::size_t index) : args_(args), index_(index) {}
        bool check() const {
            if (index_ >= args_.size()) return false;
            Object value(std::in_place_type<T>);
            return args_.readObject(index_, value, true);
        }
        T operator()() const {
            if (index_ >= args_.size()) args_.invalidArgument(index_, expected<T>(), true);
            Object value(std::in_place_type<T>);
            if (!args_.readObject(index_, value, false)) args_.invalidArgument(index_, expected<T>());
            return std::get<T>(std::move(value));
        }
    private:
        const TurtleArguments& args_;
        std::size_t index_;
    };

    template<class T> Extract<T> extract(std::size_t index) const { return {*this, index}; }
    template<class T> T get(std::size_t index) const { return extract<T>(index)(); }

protected:
    // The core checks the index first. A probe checks convertibility without
    // extracting a value. A required read may propagate a conversion error.
    virtual bool readObject(std::size_t index, Object& value, bool checkOnly) const = 0;
    virtual LPY_API void appendQueryVector(const TOOLS(Vector3)& vector);
    // Called for a single existing field. Returning false selects scalar x.
    virtual bool tryWriteQueryVector(std::size_t, const TOOLS(Vector3)&) { return false; }
    virtual LPY_API void writeQueryScalar(std::size_t index, real_t value);
    // Update an existing frame field. A typed backend can retain its field type.
    virtual LPY_API void replaceQueryVector(std::size_t index, const TOOLS(Vector3)& vector);
    [[noreturn]] LPY_API void invalidArgument(std::size_t index, const char* expected, bool missing = false) const;
    [[noreturn]] LPY_API void unsupportedQueryWrite() const;

private:
    template<class T>
    static constexpr const char* expected() {
        if constexpr (std::is_same_v<T, real_t>) return "a number";
        else if constexpr (std::is_same_v<T, int>) return "an integer";
        else if constexpr (std::is_same_v<T, bool>) return "a boolean";
        else if constexpr (std::is_same_v<T, std::string>) return "a string";
        else if constexpr (std::is_same_v<T, uchar_t>) return "a color channel";
        else if constexpr (std::is_same_v<T, TOOLS(Vector2)>) return "a two-dimensional vector";
        else if constexpr (std::is_same_v<T, TOOLS(Vector3)>) return "a three-dimensional vector";
        else return "a PlantGL object";
    }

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
