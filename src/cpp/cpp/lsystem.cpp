// SPDX-License-Identifier: GPL-2.0-or-later
#include "lsystem.h"
#include "compiled_model.h"
#include "../core/render/axialtree.h"
#include <algorithm>

namespace lpy::cpp {

Lsystem::Lsystem()
{
    core::render::initializeModuleClasses();
}

std::vector<core::RuntimeParameterInfo> Lsystem::runtimeParameters() const
{
    const auto lock = acquireExecutionLock();
    return runtimeParameterModel_ ? runtimeParameterModel_->runtimeParameters()
                                  : std::vector<core::RuntimeParameterInfo>{};
}

core::RuntimeParameterValues Lsystem::runtimeParameterValues() const
{
    core::RuntimeParameterValues values;
    for (auto& parameter : runtimeParameters())
        values.emplace(std::move(parameter.name), std::move(parameter.value));
    return values;
}

core::RuntimeParameterValue Lsystem::runtimeParameter(const std::string& name) const
{
    const auto parameters = runtimeParameters();
    for (const auto& parameter : parameters)
        if (parameter.name == name) return parameter.value;
    throw std::invalid_argument("Unknown runtime parameter '" + name + "'");
}

void Lsystem::setRuntimeParameter(const std::string& name, const core::RuntimeParameterValue& value)
{
    setRuntimeParameters({{name, value}});
}

void Lsystem::setRuntimeParameters(const core::RuntimeParameterValues& values)
{
    const auto lock = acquireExecutionLock();
    if (values.empty()) return;
    if (!runtimeParameterModel_)
        throw std::invalid_argument("Unknown runtime parameter '" + values.begin()->first + "'");
    auto& lease = *runtimeParameterLease_.state();
    const std::lock_guard copyLock(lease.mutex);
    if (lease.copies)
        throw std::runtime_error("Cannot update runtime parameters while copies of the model's rules or context exist");
    runtimeParameterModel_->setRuntimeParameters(values);
    this->lastComputedScene_.clear();
}

bool Lsystem::supportsParallelSource(const core::AxialTree& source) const
{
    return std::all_of(source.cbegin(), source.cend(), hasNativeOrAbsentArguments);
}

} // namespace lpy::cpp
