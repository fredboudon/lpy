// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "core/axialtree.h"
#include "cpp/module.h"
#include <boost/python.hpp>
#include <optional>

namespace lpy::python::wrapper {

std::string formatModule(const core::ParamModule& module, bool repr);

// Keep homogeneous trees on the native path. Convert only foreign modules at
// a backend boundary, preserving the original tree and any borrowed fields.
template<class BackendModule, class Tree, class Operation>
decltype(auto) withTreeArguments(Tree& source, Operation run) {
    constexpr bool native = std::is_same_v<BackendModule, cpp::ParamModule>;
    std::optional<core::AxialTree> converted;
    const auto& modules = std::as_const(source);
    for (auto it = modules.begin(); it != modules.end(); ++it) {
        if (it->template hasArgumentLayout<cpp::NativeArguments>() != native) {
            if (!converted) converted.emplace(modules.begin(), it);
            converted->append(boost::python::extract<BackendModule>(boost::python::object(*it))());
        } else if (converted) converted->append(*it);
    }
    return run(converted ? *converted : source);
}

} // namespace lpy::python::wrapper
