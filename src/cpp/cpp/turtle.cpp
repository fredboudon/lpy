// SPDX-License-Identifier: GPL-2.0-or-later
#include "lsystem.h"
#include "../core/render/axialtree.h"
#include "../core/render/text.h"
#include "../core/render/plot.h"
#include <cmath>
#include <iostream>
#include <limits>
#include <optional>

namespace lpy::cpp {
namespace {

class NativeTurtleArguments : public core::render::TurtleArguments {
public:
    explicit NativeTurtleArguments(core::ParamModule& module) : TurtleArguments(*module.getClass()), module_(module) {}

    std::size_t size() const override { return module_.size(); }

    bool isNone(std::size_t) const override { return false; }

    void setVector(const TOOLS(Vector3)& vector) override {
        core::render::writeTurtleVector(size(), vector,
            [&](const TOOLS(Vector3)& value) { appendVector(value); },
            [&](const TOOLS(Vector3)& value) {
                const auto target = field(0);
                if (target.coordinates) {
                    writeVector(0, value, true);
                    return true;
                }
                if (target.scalar.kind == detail::ScalarKind::Text || target.scalar.kind == detail::ScalarKind::Object)
                    invalidArgument(0, "a number or a writable vector");
                return false;
            },
            [&](std::size_t index, real_t value) { args().set(index, static_cast<double>(value)); });
    }

    void setFrame(const TOOLS(Vector3)& position, const TOOLS(Vector3)& heading,
                  const TOOLS(Vector3)& up, const TOOLS(Vector3)& left) override {
        core::render::writeTurtleFrame(size(), position, heading, up, left,
            [&](std::size_t index, const TOOLS(Vector3)& value) {
                const auto target = field(index);
                if (index < module_.readArguments<NativeArguments>().typedFieldCount() ||
                    (target.scalar.kind == detail::ScalarKind::Object && target.scalar.object &&
                     !target.scalar.object->isTurtleVector())) {
                    writeVector(index, value);
                } else {
                    args().set(index, turtleVector(value));
                }
            },
            [&](const TOOLS(Vector3)& value) { appendVector(value); });
    }

    void warning(const std::string& message) const override { std::clog << message << '\n'; }
    void error(const std::string& message) const override { throw std::invalid_argument(message); }

protected:
    bool readObject(std::size_t index, Object& value, bool checkOnly) const override {
        const auto source = field(index);
        return std::visit([&](auto& result) {
            using T = std::decay_t<decltype(result)>;
            if constexpr (std::is_arithmetic_v<T>) {
                return readNumber(source.scalar, result, checkOnly);
            } else if constexpr (std::is_same_v<T, std::string>) {
                if (source.scalar.kind != detail::ScalarKind::Text) return false;
                if (!checkOnly) result.assign(source.scalar.text, source.scalar.textSize);
                return true;
            } else if constexpr (std::is_same_v<T, TOOLS(Vector3)>) {
                return readVector<3>(source, result, checkOnly);
            } else if constexpr (std::is_same_v<T, TOOLS(Vector2)>) {
                return readVector<2>(source, result, checkOnly);
            } else {
                return false;
            }
        }, value);
    }

private:
    NativeArguments& args() { return module_.editArguments<NativeArguments>(); }

    static detail::ObjectValue turtleVector(const TOOLS(Vector3)& value) {
        return detail::makeTurtleVector({value.x(), value.y(), value.z()});
    }

    void appendVector(const TOOLS(Vector3)& value) { args().appendUntyped(turtleVector(value)); }

    detail::FieldView field(std::size_t index) const {
        return module_.readArguments<NativeArguments>().field(index);
    }
    static std::optional<real_t> number(detail::ScalarView source) {
        switch (source.kind) {
        case detail::ScalarKind::Boolean: return source.boolean;
        case detail::ScalarKind::Signed: return static_cast<real_t>(source.signedInteger);
        case detail::ScalarKind::Unsigned: return static_cast<real_t>(source.unsignedInteger);
        case detail::ScalarKind::Real: return source.real;
        default: return std::nullopt;
        }
    }

    template<class T>
    static bool readNumber(detail::ScalarView source, T& result, bool checkOnly) {
        const auto value = number(source);
        if (!value) return false;
        if constexpr (std::is_same_v<T, bool>) {
            if (*value != 0 && *value != 1) return false;
        } else if constexpr (std::is_integral_v<T>) {
            const long double integral = *value;
            if (!std::isfinite(integral) || integral != std::trunc(integral) ||
                integral < std::numeric_limits<T>::lowest() || integral > std::numeric_limits<T>::max())
                return false;
        }
        if (!checkOnly) result = static_cast<T>(*value);
        return true;
    }

    template<std::size_t N, class Vector>
    static bool readVector(const detail::FieldView& value, Vector& vector, bool checkOnly) {
        if (!value.coordinates || value.coordinates->dimension != N) return false;
        if (!checkOnly) {
            double coordinates[N];
            value.coordinates->read(value.address, coordinates);
            for (std::size_t i = 0; i < N; ++i) vector[i] = coordinates[i];
        }
        return true;
    }
    void writeVector(std::size_t index, const TOOLS(Vector3)& vector, bool allowVector2 = false) {
        const auto info = field(index);
        if (!info.coordinates || !info.coordinates->write ||
            (info.coordinates->dimension != 3 && !(allowVector2 && info.coordinates->dimension == 2)))
            invalidArgument(index, allowVector2 ? "a writable vector" : "a writable three-dimensional vector");
        const double coordinates[] = {vector[0], vector[1], vector[2]};
        args().setCoordinates(index, coordinates);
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
    case detail::ScalarKind::Object:
        if (value.object && value.object->isTurtleVector()) {
            const auto& vector = *static_cast<const detail::TurtleVector*>(value.object->value);
            return "Vector3(" + format.real(vector[0], repr) + ',' + format.real(vector[1], repr) + ',' +
                   format.real(vector[2], repr) + ')';
        }
        return "<C++ object>";
    }
    throw std::logic_error("Unknown native field type");
}

const core::render::TurtleAdapter nativeTurtleAdapter =
    core::render::TurtleAdapter::fromArguments<NativeTurtleArguments>();

Lsystem::Lsystem()
{
    core::render::initializeModuleClasses();
}

namespace {
void nativeTurtleError(const std::string& message) { throw std::invalid_argument(message); }
}

core::render::TreeInterpreter Lsystem::commandInterpreter(PGL::Turtle& turtle) const
{
    return {turtle, nativeTurtleAdapter, nativeTurtleError};
}

} // namespace lpy::cpp
