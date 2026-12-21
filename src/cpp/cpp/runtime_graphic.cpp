// SPDX-License-Identifier: GPL-2.0-or-later
#include "runtime_graphic.h"
#include <plantgl/scenegraph/appearance/appearance.h>
#include <plantgl/scenegraph/geometry/beziercurve.h>
#include <plantgl/scenegraph/geometry/polyline.h>
#include <cmath>

namespace lpy::cpp::detail {
namespace {

bool sample(const void* data, double x, double* result) noexcept
{
    const auto& graphic = *static_cast<const RuntimeGraphicData*>(data);
    if (!std::isfinite(x)) return false;
    try {
        if (graphic.function) {
            if (x < graphic.function->getFirstX() || x > graphic.function->getLastX()) return false;
            result[0] = graphic.function->getValue(x);
            return std::isfinite(result[0]);
        }
        const auto* curve = dynamic_cast<const PGL::Curve2D*>(graphic.object.get());
        if (!curve || x < curve->getFirstKnot() || x > curve->getLastKnot()) return false;
        const auto point = curve->getPointAt(x);
        result[0] = point.x();
        result[1] = point.y();
        return std::isfinite(result[0]) && std::isfinite(result[1]);
    } catch (...) {
        return false;
    }
}

PGL::QuantisedFunctionPtr quantise(const PGL::Curve2D& curve)
{
    // PlantGL's curve constructor uses an unbounded inverse search. Bound
    // the work here even for discontinuities or large coordinates, and
    // include the final segment in the monotonicity check.
    const auto first = curve.getFirstKnot(), last = curve.getLastKnot();
    const auto point = [&](real_t t) {
        const auto p = curve.getPointAt(t);
        if (!std::isfinite(p.x()) || !std::isfinite(p.y()))
            throw std::invalid_argument("Non-finite function sample");
        return p;
    };
    const auto start = point(first), end = point(last);
    const auto span = end.x() - start.x();
    constexpr std::size_t count = 100;
    if (!(span > 0) || !std::isfinite(span * count))
        throw std::invalid_argument("Invalid function domain");
    // Stride is an editable tessellation preference (up to UINT_MAX).
    // Check every segment of a polyline and use a fixed grid otherwise.
    const std::size_t steps = dynamic_cast<const PGL::Polyline2D*>(&curve) ? curve.getStride() : count;
    auto previous = start.x();
    for (std::size_t i = 1; i <= steps; ++i) {
        const auto x = point(i == steps ? last : first + (last - first) * (real_t(i) / steps)).x();
        if (x <= previous) throw std::invalid_argument("Function must be increasing in x");
        previous = x;
    }
    std::vector<real_t> values(count);
    values.front() = start.y();
    values.back() = end.y();
    for (std::size_t i = 1; i + 1 < count; ++i) {
        const auto x = start.x() + span * (real_t(i) / (count - 1));
        auto low = first, high = last;
        for (int step = 0; step < 64; ++step) {
            const auto t = low + (high - low) / 2;
            const auto p = point(t);
            values[i] = p.y();
            if (p.x() == x || t == low || t == high) break;
            if (p.x() < x) low = t;
            else high = t;
        }
    }
    return PGL::QuantisedFunctionPtr(new PGL::QuantisedFunction(values, start.x(), end.x(), false));
}

} // namespace

ObjectValue RuntimeGraphicData::create(GraphicKind expected, const core::RuntimeGraphic& source)
{
    const auto* object = source.object.get();
    const auto* curve = dynamic_cast<const PGL::Curve2D*>(object);
    if (!object || !object->isValid() ||
        (expected == GraphicKind::Appearance && !dynamic_cast<const PGL::Appearance*>(object)) ||
        (expected == GraphicKind::Geometry && !dynamic_cast<const PGL::Geometry*>(object)) ||
        ((expected == GraphicKind::Curve2D || expected == GraphicKind::Function) &&
         (!curve || !(curve->getLastKnot() > curve->getFirstKnot()) ||
          !std::isfinite(curve->getLastKnot() - curve->getFirstKnot()) ||
          (!dynamic_cast<const PGL::Polyline2D*>(curve) && !dynamic_cast<const PGL::BezierCurve2D*>(curve)))))
        throw std::invalid_argument("Invalid PlantGL object");

    auto owner = std::make_shared<RuntimeGraphicData>();
    owner->access = {expected, sample};
    owner->object = object->deepcopy();
    if (expected == GraphicKind::Function)
        owner->function = quantise(dynamic_cast<const PGL::Curve2D&>(*owner->object));
    return ObjectValue::make(owner.get(), nullptr, owner, true, nullptr, &owner->access);
}

} // namespace lpy::cpp::detail
