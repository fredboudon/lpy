// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "moduleclass.h"
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <typeinfo>
#include <utility>
#include <vector>

namespace lpy::core {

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

struct ParameterNamesView {
    const char* const* names = nullptr;
    std::size_t count = 0;
    // By default named arguments are at the end of the argument list.
    std::size_t firstPosition = ModuleClass::NOPOS;
};

template<class List>
struct ArgumentNames {
    static constexpr ParameterNamesView (*get)(const List&) = nullptr;
};

namespace render { struct TurtleAdapter; struct TextFormat; }
class ParamModule;
using FormatField = std::string (*)(const ParamModule&, std::size_t, const render::TextFormat&, bool);
template<class List>
struct ArgumentPresentation {
    static constexpr const render::TurtleAdapter* turtle = nullptr;
    static constexpr FormatField format = nullptr;
};

template<class List>
struct ArgumentConversion {
    static constexpr bool (*convert)(const ParamModule&, std::size_t, const std::type_info&, void*) = nullptr;
};

class ParamModule : public Module {
    struct ArgumentBlock;
    struct ArgumentLayout {
        const std::type_info& type;
        const render::TurtleAdapter* turtle;
        FormatField format;
        bool (*convert)(const ParamModule&, std::size_t, const std::type_info&, void*);
        ParameterNamesView (*names)(const ArgumentBlock&);
        std::size_t (*size)(const ArgumentBlock&) noexcept;
        std::shared_ptr<ArgumentBlock> (*clone)(const ArgumentBlock&);
        void (*erase)(ArgumentBlock&, std::size_t, std::size_t);
        bool (*equal)(const ArgumentBlock&, const ArgumentBlock&);
    };

    struct ArgumentBlock {
        explicit ArgumentBlock(const ArgumentLayout& layout) : layout(layout) {}
        const ArgumentLayout& layout;
    };

    template<class List>
    struct Arguments : ArgumentBlock {
        Arguments() : ArgumentBlock(layout) {}
        List values;

        static inline const ArgumentLayout layout{
            typeid(List), ArgumentPresentation<List>::turtle, ArgumentPresentation<List>::format,
            ArgumentConversion<List>::convert,
            []() -> ParameterNamesView (*)(const ArgumentBlock&) {
                if constexpr (ArgumentNames<List>::get != nullptr)
                    return [](const ArgumentBlock& block) { return ArgumentNames<List>::get(static_cast<const Arguments&>(block).values); };
                else return nullptr;
            }(),
            [](const ArgumentBlock& block) noexcept {
                return static_cast<const Arguments&>(block).values.size();
            },
            [](const ArgumentBlock& block) -> std::shared_ptr<ArgumentBlock> {
                return std::make_shared<Arguments>(static_cast<const Arguments&>(block));
            },
            [](ArgumentBlock& block, std::size_t first, std::size_t last) {
                auto& values = static_cast<Arguments&>(block).values;
                values.erase(values.begin() + first, values.begin() + last);
            },
            [](const ArgumentBlock& left, const ArgumentBlock& right) {
                return static_cast<const Arguments&>(left).values == static_cast<const Arguments&>(right).values;
            },
        };
    };

public:
    using Module::Module;

    const render::TurtleAdapter* turtleAdapter() const {
        return arguments_ ? arguments_->layout.turtle : nullptr;
    }
    std::string formatField(std::size_t index, const render::TextFormat& format, bool repr) const {
        if (!arguments_ || !arguments_->layout.format) throw std::logic_error("No field formatter for " + name());
        return arguments_->layout.format(*this, index, format, repr);
    }
    template<class FormatArgument>
    std::string format(FormatArgument argument) const {
        auto result = name();
        const auto count = size();
        if (count) {
            result += '(';
            for (std::size_t i = 0; i < count; ++i) {
                if (i) result += ',';
                result += argument(i);
            }
            result += ')';
        }
        return result;
    }

    std::size_t size() const { return arguments_ ? arguments_->layout.size(*arguments_) : 0; }
    bool empty() const { return size() == 0; }
    std::size_t argSize() const { return size(); }
    bool hasArg() const { return !empty(); }

    void delAt(std::size_t index) {
        if (index >= size()) throw std::out_of_range("module argument index");
        delSlice(index, index + 1);
    }
    void delSlice(std::size_t first, std::size_t last) {
        if (first > last || last > size()) throw std::out_of_range("module argument slice");
        if (first == last) return;
        auto& block = writableArguments();
        block.layout.erase(block, first, last);
    }

    std::vector<std::string> getParameterNames() const {
        const auto fields = fieldNames();
        return fields.names ? std::vector<std::string>(fields.names, fields.names + fields.count)
                            : getClass()->getParameterNames();
    }
    std::size_t getNamedParameterNb() const {
        const auto fields = fieldNames();
        return fields.names ? fields.count : getClass()->getNamedParameterNb();
    }
    std::size_t getFirstNamedParameter() const { return firstNamedParameter(); }
    bool hasParameter(const std::string& name) const { return getParameterPosition(name) != ModuleClass::NOPOS; }
    std::size_t getParameterPosition(const std::string& name) const {
        const auto fields = fieldNames();
        if (fields.names) {
            const auto* stop = fields.names + fields.count;
            const auto* found = std::find(fields.names, stop, name);
            if (found == stop) return ModuleClass::NOPOS;
            return firstNamedParameter() + (found - fields.names);
        }
        const auto position = getClass()->getParameterPosition(name);
        return position == ModuleClass::NOPOS ? position : firstNamedParameter() + position;
    }

    bool operator==(const ParamModule& other) const {
        if (!sameName(other)) return false;
        if (arguments_ == other.arguments_) return true;
        if (!arguments_ || !other.arguments_) return empty() && other.empty();
        const auto& layout = arguments_->layout;
        if (&layout == &other.arguments_->layout || layout.type == other.arguments_->layout.type)
            return layout.equal(*arguments_, *other.arguments_);
        return empty() && other.empty();
    }
    bool operator!=(const ParamModule& other) const { return !(*this == other); }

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

    std::size_t firstNamedParameter() const {
        const auto fields = fieldNames();
        if (fields.names && fields.firstPosition != ModuleClass::NOPOS) return fields.firstPosition;
        const auto count = fields.names ? fields.count : getClass()->getNamedParameterNb();
        const auto total = size();
        return total > count ? total - count : 0;
    }

public:
    bool hasArgumentStorage() const { return bool(arguments_); }

    template<class List>
    bool hasArgumentLayout() const {
        return arguments_ && (&arguments_->layout == &Arguments<List>::layout || arguments_->layout.type == typeid(List));
    }

    template<class Value>
    bool convertArgument(std::size_t index, Value& result) const {
        return arguments_ && arguments_->layout.convert &&
            arguments_->layout.convert(*this, index, typeid(Value), &result);
    }

    template<class List>
    const List& readArguments() const {
        if (!arguments_) {
            static const List empty;
            return empty;
        }
        requireLayout<List>();
        return static_cast<const Arguments<List>&>(*arguments_).values;
    }

    // fromIndex is relative to the declared names, after any unnamed arguments.
    template<class Visitor>
    void forEachNamedPosition(Visitor&& visit, std::size_t fromIndex = 0) const {
        const auto first = firstNamedParameter();
        const auto fields = fieldNames();
        if (fields.names) {
            for (auto i = fromIndex; i < fields.count; ++i) visit(std::string(fields.names[i]), first + i);
            return;
        }
        for (const auto& [name, position] : getClass()->getParameterNameDict()) {
            if (position >= fromIndex) visit(name, first + position);
        }
    }

    template<class List, class Visitor>
    void forEachNamedParameter(Visitor&& visit, std::size_t fromIndex = 0) const {
        const auto& args = readArguments<List>();
        forEachNamedPosition([&](const std::string& name, std::size_t i) { visit(name, args.at(i)); }, fromIndex);
    }

    template<class List>
    void ensureArgumentLayout() {
        if (arguments_) { requireLayout<List>(); return; }
        static const auto empty = std::make_shared<Arguments<List>>();
        arguments_ = empty;
    }

    template<class List>
    List& editArguments() {
        if (!arguments_) arguments_ = std::make_shared<Arguments<List>>();
        requireLayout<List>();
        return static_cast<Arguments<List>&>(writableArguments()).values;
    }

private:
    ParameterNamesView fieldNames() const {
        return arguments_ && arguments_->layout.names ? arguments_->layout.names(*arguments_) : ParameterNamesView{};
    }

    template<class List>
    void requireLayout() const {
        const auto& layout = arguments_->layout;
        if (&layout != &Arguments<List>::layout && layout.type != typeid(List)) throw std::bad_cast();
    }

    ArgumentBlock& writableArguments() {
        if (!arguments_.unique()) arguments_ = arguments_->layout.clone(*arguments_);
        return *arguments_;
    }

    // make_shared retains the concrete deleter when converted to ArgumentBlock.
    std::shared_ptr<ArgumentBlock> arguments_;
};

// Typed access for backends and patterns. The data and its lifetime belong to ParamModule.
template<class Parameter, class List = std::vector<Parameter>>
class ParamModuleWithArguments : public ParamModule {
public:
    using ParamModule::ParamModule;
    explicit ParamModuleWithArguments(const ParamModule& module) : ParamModule(module) {}
    using ParameterType = Parameter;
    using ParameterList = List;

    const ParameterList& getParameterList() const { return __constargs(); }
    decltype(auto) getAt(std::size_t index) const { return __constargs().at(index); }
    decltype(auto) getAt(std::size_t index) { return __args().at(index); }
    void setAt(std::size_t index, const Parameter& value) { getAt(index) = value; }
    void append(const Parameter& value) { __args().push_back(value); }
    void prepend(const Parameter& value) {
        auto& args = __args();
        args.insert(args.begin(), value);
    }

    Parameter getParameter(const std::string& name) const {
        return getAt(getValidParameterPosition(name));
    }
    void setParameter(const std::string& name, const Parameter& value) {
        setAt(getValidParameterPosition(name), value);
    }

    template<class Visitor>
    void forEachNamedParameter(Visitor&& visit, std::size_t fromIndex = 0) const {
        ParamModule::forEachNamedParameter<ParameterList>(std::forward<Visitor>(visit), fromIndex);
    }

protected:
    ParameterList& __args() { return editArguments<ParameterList>(); }
    const ParameterList& __args() const { return __constargs(); }
    const ParameterList& __constargs() const { return readArguments<ParameterList>(); }
};

template<class Parameter>
using AbstractParamModule = ParamModuleWithArguments<Parameter>;

} // namespace lpy::core
