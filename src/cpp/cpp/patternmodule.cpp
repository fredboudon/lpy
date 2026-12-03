// SPDX-License-Identifier: GPL-2.0-or-later
#include "patternmodule.h"

LPY_BEGIN_NAMESPACE
namespace cpp {

PatternArgument PatternArgument::capture(std::string name)
{
    return PatternArgument(PatternVariable(std::move(name)));
}

PatternArgument PatternArgument::constrainedCapture(std::string name, Constraint condition)
{
    auto argument = capture(std::move(name));
    argument.condition_ = std::make_shared<const Constraint>(std::move(condition));
    return argument;
}

PatternArgument PatternArgument::literal(PatternValue value)
{
    return PatternArgument(std::move(value));
}

PatternArgument PatternArgument::subpattern(Subpattern pattern)
{
    return PatternArgument(std::make_shared<Subpattern>(std::move(pattern)));
}

PatternArgument PatternArgument::moduleClass(core::ModuleClassPtr type)
{
    if (!type) throw std::invalid_argument("Invalid captured module class");
    return PatternArgument(std::move(type));
}

const PatternVariable* PatternArgument::getCapture() const
{
    return std::get_if<PatternVariable>(&content_);
}

const PatternValue* PatternArgument::getValue() const
{
    return std::get_if<PatternValue>(&content_);
}

const PatternArgument::Subpattern* PatternArgument::getSubpattern() const
{
    const auto* pattern = std::get_if<SubpatternPtr>(&content_);
    return pattern ? pattern->get() : nullptr;
}

core::ModuleClassPtr PatternArgument::getModuleClass() const
{
    const auto* type = std::get_if<core::ModuleClassPtr>(&content_);
    return type ? *type : nullptr;
}

bool PatternArgument::isNamed() const
{
    const auto* variable = getCapture();
    return variable && variable->isNamed();
}

std::string PatternArgument::varname() const
{
    const auto* variable = getCapture();
    return variable ? variable->varname() : std::string{};
}

void PatternArgument::setUnnamed()
{
    if (auto* variable = std::get_if<PatternVariable>(&content_)) variable->setUnnamed();
}

bool PatternArgument::operator==(const PatternArgument& other) const
{
    const auto* pattern = getSubpattern();
    const auto* otherPattern = other.getSubpattern();
    if (pattern && otherPattern) return pattern == otherPattern || *pattern == *otherPattern;
    return content_ == other.content_ && condition_ == other.condition_;
}

PatternArgument::Subpattern* PatternArgument::editSubpattern()
{
    auto* pattern = std::get_if<SubpatternPtr>(&content_);
    if (!pattern || !*pattern) return nullptr;
    if (pattern->use_count() > 1) *pattern = std::make_shared<Subpattern>(**pattern);
    return pattern->get();
}

const PatternArgument::Subpattern* detail::PatternAccess::subpattern(const PatternArgument& argument)
{
    return argument.getSubpattern();
}

PatternArgument::Subpattern* detail::PatternAccess::subpattern(PatternArgument& argument)
{
    return argument.editSubpattern();
}

std::optional<std::size_t> detail::PatternAccess::capturedClassId(const PatternArgument& argument)
{
    if (const auto type = argument.getModuleClass()) return type->getId();
    return std::nullopt;
}

} // namespace cpp
LPY_END_NAMESPACE
