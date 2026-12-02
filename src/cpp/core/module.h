// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../lpy_config.h"
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

LPY_BEGIN_NAMESPACE
namespace core {

enum class ModuleKind {
    Symbol, LeftBracket, RightBracket, ExactRightBracket, Request,
    Cut, None, Star, Repetition, Alternative, IteratorCapture, ModuleCapture
};

// Each runtime supplies the identity used by its module registry, or a name
// for standalone use. The interpretation of module kinds is shared.
template<class Traits>
class Module {
public:
    using Identity = typename Traits::Identity;

    explicit Module(Identity identity) : identity_(std::move(identity)) {}

    const std::string& name() const { return Traits::name(identity_); }
    bool sameName(const Module& other) const { return Traits::same(identity_, other.identity_); }
    bool operator==(const Module& other) const { return sameName(other); }
    bool operator!=(const Module& other) const { return !sameName(other); }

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

protected:
    const Identity& identity() const { return identity_; }
    void setIdentity(Identity identity) { identity_ = std::move(identity); }

private:
    bool is(ModuleKind kind) const { return Traits::is(identity_, kind); }
    Identity identity_;
};

template<class Parameter, class Module>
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

    bool operator==(const AbstractParamModule& other) const {
        return this->sameName(other) && (arguments_ == other.arguments_ || *arguments_ == *other.arguments_);
    }
    bool operator!=(const AbstractParamModule& other) const { return !(*this == other); }

protected:
    ParameterList& __args() {
        if (arguments_.use_count() != 1) arguments_ = std::make_shared<ParameterList>(*arguments_);
        return *arguments_;
    }
    const ParameterList& __args() const { return *arguments_; }
    const ParameterList& __constargs() const { return *arguments_; }

private:
    std::shared_ptr<ParameterList> arguments_ = std::make_shared<ParameterList>();
};

} // namespace core
LPY_END_NAMESPACE
