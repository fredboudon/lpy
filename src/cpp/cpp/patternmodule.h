// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/patternmodule.h"
#include "../core/patternstring.h"
#include "module.h"
#include <cstdint>
#include <functional>
#include <variant>

namespace lpy::cpp {

using core::PatternVariable;

template<class Variable, class Access>
using BasicPatternModule = core::PatternModule<core::AbstractParamModule<Variable>, Access>;

class PatternModule;
using PatternString = core::PatternString<PatternModule>;
struct MatchValue;
namespace detail {
struct PatternAccess;
}

using PatternValue = ParameterValue;

// A native pattern argument is a tagged value that can hold a capture,
// a literal, a nested pattern or a module class.
class LPY_CPP_API PatternArgument {
public:
    using Subpattern = cpp::PatternString;
    using Constraint = std::function<bool(const MatchValue&)>;

    static PatternArgument capture(std::string name);
    static PatternArgument constrainedCapture(std::string name, Constraint condition);
    static PatternArgument literal(PatternValue value);
    static PatternArgument subpattern(Subpattern pattern);
    static PatternArgument moduleClass(core::ModuleClassPtr type);

    const PatternVariable* getCapture() const;
    const PatternValue* getValue() const;
    const Constraint* getConstraint() const { return condition_.get(); }
    const Subpattern* getSubpattern() const;
    core::ModuleClassPtr getModuleClass() const;

    bool isNamed() const;
    std::string varname() const;
    void setUnnamed();
    bool operator==(const PatternArgument& other) const;

private:
    friend struct detail::PatternAccess;
    using SubpatternPtr = std::shared_ptr<Subpattern>;
    using Content = std::variant<PatternVariable, PatternValue, SubpatternPtr, core::ModuleClassPtr>;

    explicit PatternArgument(Content content) : content_(std::move(content)) {}

    Subpattern* editSubpattern();

    Content content_;
    std::shared_ptr<const Constraint> condition_;
};

namespace detail {
struct LPY_CPP_API PatternAccess {
    static const PatternArgument::Subpattern* subpattern(const PatternArgument& argument);
    static PatternArgument::Subpattern* subpattern(PatternArgument& argument);
    static std::optional<std::size_t> capturedClassId(const PatternArgument& argument);
};
} // namespace detail

class PatternModule : public BasicPatternModule<PatternArgument, detail::PatternAccess> {
    using Base = BasicPatternModule<PatternArgument, detail::PatternAccess>;

public:
    using Base::Base;
};

} // namespace lpy::cpp
