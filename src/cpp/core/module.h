// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "moduleclass.h"
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

LPY_BEGIN_NAMESPACE
namespace core {

inline constexpr bool is_lower_scale(int scale1, int scale2) { return scale1 < scale2; }
inline constexpr bool is_eq_scale(int scale1, int scale2)    { return scale1 == scale2; }
inline constexpr bool is_neq_scale(int scale1, int scale2)    { return scale1 != scale2; }
inline constexpr bool is_upper_scale(int scale1, int scale2) { return scale1 > scale2; }
inline constexpr int up_scale(int scale1) { return scale1 + 1; }
inline constexpr int down_scale(int scale1) { return scale1 - 1; }

class Module {
public:
    Module() : Module(ModuleClassTable::get().getClass("")) {}
    explicit Module(const std::string& name) : Module(ModuleClassTable::get().getClass(name)) {}
    Module(const std::string& name, ModuleKind kind)
        : Module(ModuleClassTable::get().getClass(name, kind)) {}
    explicit Module(std::size_t id) : Module(ModuleClassTable::get().getClass(id)) {}
    explicit Module(ModuleClassPtr type) : type_(std::move(type)) {
        if (!type_) throw std::invalid_argument("Invalid module class");
        IncTracker(Module)
    }
    Module(const Module& other) : Module(other.type_) {}
    Module& operator=(const Module&) = default;
    virtual ~Module() { DecTracker(Module) }

    const std::string& name() const { return type_->name; }
    void setName(const std::string& name) { type_ = ModuleClassTable::get().getClass(name); }
    ModuleClassPtr getClass() const { return type_; }
    std::size_t getClassId() const { return type_->getId(); }
    int scale() const { return type_->getScale(); }
    bool isinstance(const ModuleClassPtr& type) const { return type_->issubclass(type); }
    bool sameName(const Module& other) const { return type_ == other.type_; }
    bool operator==(const Module& other) const { return sameName(other); }
    bool operator!=(const Module& other) const { return !sameName(other); }
    virtual std::string str() const { return name(); }
    virtual std::string repr() const { return name(); }
    const char* c_str() const { return name().c_str(); }

    bool isLeftBracket() const { return is(ModuleKind::LeftBracket); }
    bool isRightBracket() const { return is(ModuleKind::RightBracket); }
    bool isExactRightBracket() const { return is(ModuleKind::ExactRightBracket); }
    bool isBracket() const { return isLeftBracket() || isRightBracket() || isExactRightBracket(); }
    bool isRequest() const {
        return is(ModuleKind::Request) || (!name().empty() && name().front() == '?');
    }
    bool isCut() const { return is(ModuleKind::Cut); }
    bool isNone() const { return is(ModuleKind::None); }
    bool isNull() const { return isNone() || isStar(); }
    bool isStar() const { return is(ModuleKind::Star); }
    bool isRepExp() const { return is(ModuleKind::Repetition); }
    bool isOr() const { return is(ModuleKind::Alternative); }
    bool isRE() const { return isRepExp() || isOr(); }
    bool isGetIterator() const { return is(ModuleKind::IteratorCapture); }
    bool isGetModule() const { return is(ModuleKind::ModuleCapture); }
    template<class Filter>
    bool isIgnored(const Filter& filter) const { return filter && filter->isIgnored(*this); }
    template<class Filter>
    bool isConsidered(const Filter& filter) const { return !isIgnored(filter); }

protected:
    void setClass(std::size_t id) { type_ = ModuleClassTable::get().getClass(id); }

private:
    bool is(ModuleKind kind) const { return type_->kind() == kind; }
    ModuleClassPtr type_;
};

template<class Parameter>
class AbstractParamModule : public Module {
public:
    using Module::Module;
    using ParameterType = Parameter;
    using ParameterList = std::vector<Parameter>;

    std::size_t size() const { return arguments_->size(); }
    bool empty() const { return arguments_->empty(); }
    std::size_t argSize() const { return size(); }
    bool hasArg() const { return !empty(); }

    const ParameterList& getParameterList() const { return *arguments_; }
    const Parameter& getAt(std::size_t index) const { return arguments_->at(index); }
    Parameter& getAt(std::size_t index) { return __args().at(index); }
    void setAt(std::size_t index, const Parameter& value) { getAt(index) = value; }
    void delAt(std::size_t index) {
        if (index >= size()) throw std::out_of_range("module argument index");
        delSlice(index, index + 1);
    }
    void delSlice(std::size_t first, std::size_t last) {
        if (first > last || last > size()) throw std::out_of_range("module argument slice");
        auto& args = __args();
        args.erase(args.begin() + first, args.begin() + last);
    }
    void append(const Parameter& value) { __args().push_back(value); }
    void prepend(const Parameter& value) {
        auto& args = __args();
        args.insert(args.begin(), value);
    }

    std::vector<std::string> getParameterNames() const { return getClass()->getParameterNames(); }
    std::size_t getNamedParameterNb() const { return getClass()->getNamedParameterNb(); }
    bool hasParameter(const std::string& name) const { return getClass()->hasParameter(name); }
    std::size_t getParameterPosition(const std::string& name) const {
        const auto position = getClass()->getParameterPosition(name);
        return position == ModuleClass::NOPOS ? position : firstNamedParameter() + position;
    }
    Parameter getParameter(const std::string& name) const {
        return getAt(getValidParameterPosition(name));
    }
    void setParameter(const std::string& name, const Parameter& value) {
        setAt(getValidParameterPosition(name), value);
    }

    // fromIndex is relative to the declared names, after any unnamed arguments.
    template<class Visitor>
    void forEachNamedParameter(Visitor&& visit, std::size_t fromIndex = 0) const {
        const auto first = firstNamedParameter();
        for (const auto& [name, position] : getClass()->getParameterNameDict()) {
            if (position >= fromIndex) visit(name, getAt(first + position));
        }
    }

    bool operator==(const AbstractParamModule& other) const {
        return this->sameName(other) && (arguments_ == other.arguments_ || *arguments_ == *other.arguments_);
    }
    bool operator!=(const AbstractParamModule& other) const { return !(*this == other); }

protected:
    std::size_t getValidParameterPosition(const std::string& parameterName) const {
        const auto position = getParameterPosition(parameterName);
        if (position == ModuleClass::NOPOS)
            throw std::invalid_argument("Invalid parameter name '" + parameterName + "' for module '" + name() + "'.");
        if (position >= size())
            throw std::out_of_range("Inexisting value for parameter '" + parameterName + " '(" +
                                    std::to_string(position) + ") for module '" + name() + "'.");
        return position;
    }

    ParameterList& __args() {
        if (arguments_.use_count() != 1) arguments_ = std::make_shared<ParameterList>(*arguments_);
        return *arguments_;
    }
    const ParameterList& __args() const { return *arguments_; }
    const ParameterList& __constargs() const { return *arguments_; }

private:
    std::size_t firstNamedParameter() const {
        const auto count = getNamedParameterNb();
        return size() > count ? size() - count : 0;
    }

    std::shared_ptr<ParameterList> arguments_ = std::make_shared<ParameterList>();
};

} // namespace core

using core::is_lower_scale;
using core::is_eq_scale;
using core::is_neq_scale;
using core::is_upper_scale;
using core::up_scale;
using core::down_scale;

LPY_END_NAMESPACE
