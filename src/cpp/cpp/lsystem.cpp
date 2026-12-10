// SPDX-License-Identifier: GPL-2.0-or-later
#include "lsystem.h"
#include "lpy_parser.h"
#include "model_source.h"
#include "../core/keywordarguments.h"
#include "../core/lsystembuilder.h"
#include "../core/parsing/lexical.h"
#include "../core/render/plot.h"
#include <plantgl/scenegraph/scene/shape.h>

#include <QFileInfo>
#include <QLibrary>
#include <QProcess>
#include <QTemporaryDir>

#include <boost/container/small_vector.hpp>

#include <exception>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <type_traits>
#include <unordered_map>

namespace lpy::cpp {
namespace {

using detail::SourceBlock;
using detail::SourceModel;
using detail::ObjectValue;
using detail::ObjectView;

std::string ruleSymbol(std::size_t index) { return "lpy_rule_" + std::to_string(index); }
std::string scaleSymbol(std::size_t index) { return "lpy_scale_" + std::to_string(index); }
std::string groupSymbol(std::size_t index) { return "lpy_group_" + std::to_string(index); }
std::string numericSymbol(std::size_t index) { return "lpy_numeric_" + std::to_string(index); }
std::string constraintSymbol(std::size_t index) { return "lpy_constraint_" + std::to_string(index); }
std::string fixedValueSymbol(std::size_t index) { return "lpy_fixed_" + std::to_string(index); }

void writeBlock(std::ostream& output, const SourceBlock& block)
{
    output << "#line " << block.firstLine << " \"model.lcpp\"\n" << block.code;
    if (block.code.empty() || block.code.back() != '\n') output << '\n';
    output << "#line 1 \"lpy-generated.cpp\"\n";
}

void writeIntegerDirective(std::ostream& output, const std::string& symbol, const SourceBlock& expression,
                           const char* type = "int")
{
    output << "LPY_EXPORT int " << symbol << '(' << type << "* lpy_result) noexcept {\n"
           << "    try { *lpy_result = lpy_directive_integer<" << type << ">(\n";
    writeBlock(output, expression);
    output << "); return 0; } catch (...) { return -1; }\n}\n";
}

using namespace detail;

#define LPY_MODEL_ABI(...) #__VA_ARGS__
constexpr const char* modelAbi =
#include "model_abi.inc"
;
#undef LPY_MODEL_ABI

#define LPY_MODEL_OBJECT(...) #__VA_ARGS__
constexpr const char* modelObject =
#include "object_value.h"
;
#undef LPY_MODEL_OBJECT

#define LPY_DYNAMIC_SCALAR(...) #__VA_ARGS__
constexpr const char* modelDynamicScalar =
#include "dynamic_scalar.inc"
;
#undef LPY_DYNAMIC_SCALAR

void writeTypedModules(std::ostream& output, const SourceModel& model)
{
    for (std::size_t index = 0; index < model.typedModules.size(); ++index) {
        const auto& signature = model.typedModules[index];
        const auto& module = *signature.declaration;
        const auto factory = detail::typedModuleSymbol(index);
        const auto params = "signature_" + std::to_string(index) + "::" +
                            (core::syntax::isIdentifier(module.name) ? module.name + "Params" : "Params");
        const auto structName = params.substr(params.find("::") + 2);
        std::ostringstream declaration;
        declaration << "namespace signature_" << index << " {\nstruct " << structName << " {\n";
        for (std::size_t field = 0; field < module.parameters.size(); ++field)
            declaration << "    " << module.parameterTypes[field] << ' ' << module.parameters[field] << ";\n";
        declaration << "};\nconstexpr std::array<const char*, " << module.parameters.size() << "> names{";
        for (const auto& field : module.parameters) declaration << '"' << field << "\",";
        declaration << "};\n}\n";
        writeBlock(output, {signature.line, declaration.str()});

        output << "using " << factory << "_fields = TypedFields<" << params << ", signature_" << index << "::names";
        for (const auto& field : module.parameters) output << ", &" << params << "::" << field;
        output << ">;\n"
               << "template<class... Args> LpyModule " << factory << "(std::string name, Args&&... args) {\n"
               << "    return {std::move(name), LpyFields(" << factory << "_fields::make(std::forward<Args>(args)...))};\n}\n"
               << "template<class... Args> void " << factory
               << "_emit(Producer& producer, std::string_view name, Args&&... args) {\n"
               << "    " << factory << "_fields::emit(producer, name, std::forward<Args>(args)...);\n}\n"
               << "template<class Module> LpyModule " << factory << "_packed(Module module) {\n"
               << "    if (module.args.size() != " << module.parameters.size()
               << ") throw std::invalid_argument(\"Wrong number of typed module arguments\");\n"
               << "    return " << factory << "(std::move(module.name)";
        for (std::size_t field = 0; field < module.parameters.size(); ++field)
            output << ", module.args[" << field << ']';
        output << ");\n}\n"
               << "LPY_EXPORT int " << factory << "_external(void* out, Emit emit, const char* name, "
                  "std::size_t length, const ScalarView* args, std::size_t count) noexcept {\n"
               << "    Producer producer{out, emit};\n"
               << "    return " << factory << "_fields::external(producer, {name, length}, args, count, "
               << "std::make_index_sequence<" << module.parameters.size() << ">{});\n}\n";
    }
}

constexpr const char* hookNames[] = {
    "Start", "End", "StartEach", "EndEach", "PostDraw", "StartInterpretation", "EndInterpretation"
};

void writeSource(std::ostream& output, const SourceModel& model)
{
    // Only scalar views and opaque handles cross the shared-library boundary.
    output << R"cpp(
#include <algorithm>
#include <any>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <map>
#include <new>
#include <optional>
#include <stdexcept>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#ifdef _WIN32
#define LPY_EXPORT extern "C" __declspec(dllexport)
#else
#define LPY_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace lpy::cpp {
namespace {
template<class Result, class Value>
Result lpy_directive_integer(Value value) {
    static_assert(std::is_integral_v<Value>, "LPy directive requires an integral C++ expression");
    if constexpr (std::is_signed_v<Value> && !std::is_signed_v<Result>) {
        if (value < 0) throw std::out_of_range("LPy directive requires a nonnegative integer");
    }
    if constexpr (std::numeric_limits<Value>::digits > std::numeric_limits<Result>::digits) {
        if (value > static_cast<Value>(std::numeric_limits<Result>::max()))
            throw std::out_of_range("LPy directive exceeds the integer range");
        if constexpr (std::is_signed_v<Value> && std::is_signed_v<Result>) {
            if (value < static_cast<Value>(std::numeric_limits<Result>::min()))
                throw std::out_of_range("LPy directive exceeds the integer range");
        }
    }
    return static_cast<Result>(value);
}

)cpp" << modelObject << '\n' << modelAbi << '\n' << modelDynamicScalar << R"cpp(

class LpyCapture;

template<class T> constexpr char lpy_object_type = 0;

template<class Result, class Value>
Result lpy_numeric_parameter(Value value) {
    if constexpr (std::is_integral_v<Result> && !std::is_same_v<Result, bool>) {
        if constexpr (std::is_floating_point_v<Value>) {
            const auto upper = std::ldexp(static_cast<long double>(1), std::numeric_limits<Result>::digits);
            const auto lower = std::is_signed_v<Result> ? -upper : 0;
            const auto truncated = std::trunc(static_cast<long double>(value));
            if (!(truncated >= lower && truncated < upper))
                throw std::out_of_range("C++ module argument exceeds its integer range");
        } else {
            return lpy_directive_integer<Result>(value);
        }
    }
    return static_cast<Result>(value);
}

template<class T> const CoordinateAccess* lpy_coordinates_for();

class LpyScalar {
public:
    LpyScalar() : value_(0.0) {}
    LpyScalar(const LpyCapture& value);
    explicit LpyScalar(ScalarView view) : value_(DynamicScalar::fromView(view)) {}
    explicit LpyScalar(ObjectValue value) : value_(std::move(value)) {}
    LpyScalar(bool value) : value_(value) {}
    template<class Integer, std::enable_if_t<std::is_integral_v<Integer> && !std::is_same_v<Integer, bool>, int> = 0>
    LpyScalar(Integer value) : value_(static_cast<std::conditional_t<std::is_signed_v<Integer>,
                                                                    std::int64_t, std::uint64_t>>(value)) {
        static_assert(sizeof(Integer) <= sizeof(std::uint64_t), "LPy integers must fit in 64 bits");
    }
    template<class Real, std::enable_if_t<std::is_floating_point_v<Real>, int> = 0>
    LpyScalar(Real value) : value_(static_cast<double>(value)) {}
    LpyScalar(std::string value) : value_(std::move(value)) {}
    LpyScalar(std::string_view value) : value_(std::string(value)) {}
    template<std::size_t N>
    LpyScalar(const char (&value)[N]) : value_(std::string(value, N - 1)) {}
    template<class Pointer, std::enable_if_t<std::is_pointer_v<std::remove_reference_t<Pointer>> &&
              std::is_convertible_v<Pointer, const char*>, int> = 0>
    LpyScalar(Pointer&& value) : value_(std::string(value)) {}

    template<class T, class Value = std::decay_t<T>, std::enable_if_t<
        (std::is_class_v<Value> || std::is_enum_v<Value>) && !std::is_convertible_v<T, std::string_view> &&
        !std::is_same_v<Value, LpyCapture> && !std::is_same_v<Value, LpyScalar> &&
        !std::is_same_v<Value, ScalarView> && !std::is_same_v<Value, ObjectValue>, int> = 0>
    LpyScalar(T&& value) : value_(ownObject<Value>(std::forward<T>(value))) {}

    template<class T> const T& as() const {
        if constexpr (std::is_same_v<T, bool> || std::is_same_v<T, std::int64_t> ||
                      std::is_same_v<T, std::uint64_t> || std::is_same_v<T, double> ||
                      std::is_same_v<T, std::string>) {
            return value_.get<T>();
        } else {
            const auto view = value_.view();
            if (view.kind != ScalarKind::Object || !view.object || view.object->type != &lpy_object_type<T>)
                throw std::invalid_argument("Unexpected type for a captured C++ object");
            return *static_cast<const T*>(view.object->value);
        }
    }

    template<class T> T cast() const {
        if constexpr (std::is_arithmetic_v<T>) {
            const auto view = value_.view();
            switch (view.kind) {
            case ScalarKind::Boolean: return lpy_numeric_parameter<T>(view.boolean);
            case ScalarKind::Signed: return lpy_numeric_parameter<T>(view.signedInteger);
            case ScalarKind::Unsigned: return lpy_numeric_parameter<T>(view.unsignedInteger);
            case ScalarKind::Real: return lpy_numeric_parameter<T>(view.real);
            default: throw std::invalid_argument("Expected a numeric C++ module argument");
            }
        } else {
            return as<std::remove_cv_t<T>>();
        }
    }
    const std::string& text() const { return as<std::string>(); }
    operator double() const { return cast<double>(); }
    ScalarView view() const noexcept { return value_.view(); }

private:
    template<class Value, class Arg>
    static ObjectValue ownObject(Arg&& value) {
        auto owner = std::make_shared<Value>(std::forward<Arg>(value));
        return ObjectValue::make(owner.get(), &lpy_object_type<Value>, owner, false, lpy_coordinates_for<Value>());
    }
    DynamicScalar value_;
};

struct LpyRecord {
    ObjectValue owner;
    const RecordOps* ops;
    LpyScalar at(std::size_t i) const {
        if (i >= ops->count) throw std::out_of_range("module argument index");
        const auto field = ops->field(owner.view()->value, i);
        if (field.type) return LpyScalar(ObjectValue::make(field.address, field.type, owner, false, field.coordinates));
        return LpyScalar(field.scalar);
    }
};

// Model code can inspect or edit makestring results. Keep their record until
// mutable vector access is requested; unmodified emissions share the record.
class LpyFields {
public:
    using Values = std::vector<LpyScalar>;
    using value_type = Values::value_type;
    using iterator = Values::iterator;
    using const_iterator = Values::const_iterator;
    using size_type = Values::size_type;
    operator const Values&() const { return contiguous(); }
    operator Values&() { return edit(); }
    LpyFields() = default;
    LpyFields(std::initializer_list<LpyScalar> init) : values_(init) {}
    explicit LpyFields(LpyRecord record) : record_(std::move(record)) {}
    LpyFields(CaptureView capture, std::shared_ptr<const void> snapshot)
        : capture_(capture), snapshot_(std::move(snapshot)) { capture_.payload = snapshot_.get(); }

    std::size_t size() const {
        if (record_) return record_->ops->count;
        return snapshot_ ? capture_.count : values_.size();
    }
    bool empty() const { return size() == 0; }
    LpyScalar operator[](std::size_t i) const {
        if (record_) return record_->at(i);
        if (!snapshot_) return values_[i];
        LpyScalar field;
        capture_.argumentAt(capture_.payload, i, &field, [](void* out, ScalarView scalar) {
            *static_cast<LpyScalar*>(out) = LpyScalar(scalar);
        });
        return field;
    }
    LpyScalar& operator[](std::size_t i) { return edit()[i]; }
    LpyScalar at(std::size_t i) const {
        if (i >= size()) throw std::out_of_range("module argument index");
        return (*this)[i];
    }
    LpyScalar& at(std::size_t i) { return edit().at(i); }
    auto begin() { return edit().begin(); }
    auto end() { return edit().end(); }
    auto begin() const { return contiguous().begin(); }
    auto end() const { return contiguous().end(); }
    auto cbegin() const { return contiguous().cbegin(); }
    auto cend() const { return contiguous().cend(); }
    auto rbegin() const { return contiguous().rbegin(); }
    auto rend() const { return contiguous().rend(); }
    auto rbegin() { return edit().rbegin(); }
    auto rend() { return edit().rend(); }
    std::size_t capacity() const { return contiguous().capacity(); }
    void shrink_to_fit() { edit().shrink_to_fit(); }
    void swap(LpyFields& other) { std::swap(*this, other); }
    template<class... Args> void assign(Args&&... args) { edit().assign(std::forward<Args>(args)...); }
    void assign(std::initializer_list<LpyScalar> values) { edit().assign(values); }
    template<class... Args> auto emplace(Args&&... args) { return edit().emplace(std::forward<Args>(args)...); }
    const LpyScalar* data() const { return contiguous().data(); }
    LpyScalar* data() { return edit().data(); }
    void push_back(const LpyScalar& value) { edit().push_back(value); }
    template<class... Args> auto& emplace_back(Args&&... args) { return edit().emplace_back(std::forward<Args>(args)...); }
    void clear() { edit().clear(); }
    void pop_back() { edit().pop_back(); }
    void resize(std::size_t n) { edit().resize(n); }
    void reserve(std::size_t n) { edit().reserve(n); }
    decltype(auto) front() const { return at(0); }
    decltype(auto) back() const { return at(size() - 1); }
    auto& front() { return edit().front(); }
    auto& back() { return edit().back(); }
    template<class... Args> auto insert(Args&&... args) { return edit().insert(std::forward<Args>(args)...); }
    template<class... Args> auto erase(Args&&... args) { return edit().erase(std::forward<Args>(args)...); }
    const auto& record() const { return record_; }
    const RecordOps* editedLayout() const {
        return edited_ && edited_->ops->count == size() ? edited_->ops : nullptr;
    }
    void* editedCopy() const {
        auto ops = edited_->ops;
        std::unique_ptr<void, void (*)(void*)> copy(ops->copy(edited_->owner.view()->value), ops->destroy);
        for (std::size_t i = 0; i < size(); ++i) ops->write(copy.get(), i, values_[i].view());
        return copy.release();
    }
    const void* original() const { return snapshot_.get(); }
private:
    const Values& contiguous() const {
        if ((record_ || snapshot_) && values_.empty()) {
            Values result;
            result.reserve(size());
            for (std::size_t i = 0; i < size(); ++i) result.push_back((*this)[i]);
            values_ = std::move(result);
        }
        return values_;
    }
    Values& edit() {
        contiguous();
        snapshot_.reset();
        if (record_) {
            edited_ = std::move(record_);
            record_.reset();
        }
        return values_;
    }
    mutable Values values_;
    std::optional<LpyRecord> record_, edited_;
    CaptureView capture_{};
    std::shared_ptr<const void> snapshot_;
};

struct LpyModule {
    std::string name;
    LpyFields args;
    std::shared_ptr<const void> captured{};
};
using LpyString = std::vector<LpyModule>;

std::shared_ptr<const void> ownCapture(CaptureView view) {
    std::shared_ptr<const void> snapshot(view.copyPayload(view.payload), view.deletePayload);
    if (!snapshot) throw std::bad_alloc();
    return snapshot;
}

LpyModule capturedModule(CaptureView view) {
    auto snapshot = ownCapture(view);
    return {std::string(view.text, view.textSize), LpyFields(view, snapshot), snapshot};
}

class LpyIterator {
public:
    explicit LpyIterator(CaptureView view)
        : snapshot_(ownCapture(view)), read_(view.readIterator), start_(view.position), count_(view.count) {}

    std::size_t position() const { return start_ + offset_; }
    std::size_t size() const { return count_ - offset_; }
    bool at_end() const { return offset_ == count_; }

    LpyModule current() const {
        CaptureView view;
        if (at_end())
            throw std::out_of_range("End of captured LPy iterator");
        if (!read_(snapshot_.get(), offset_, &view))
            throw std::invalid_argument("Captured module has incompatible native parameters");
        return capturedModule(view);
    }

    LpyModule next() {
        if (started_ && !at_end()) ++offset_;
        started_ = true;
        return current();
    }

private:
    std::shared_ptr<const void> snapshot_;
    bool (*read_)(const void*, std::size_t, CaptureView*) noexcept;
    std::size_t start_;
    std::size_t count_;
    std::size_t offset_ = 0;
    bool started_ = false;
};

class LpyCapture {
public:
    using List = std::vector<LpyCapture>;
    using Keywords = std::map<std::string, LpyCapture, std::less<>>;

    explicit LpyCapture(CaptureView view) {
        switch (view.kind) {
        case CaptureKind::Scalar: value_.emplace<LpyScalar>(view.scalar); break;
        case CaptureKind::List: {
            auto& items = value_.emplace<List>();
            items.reserve(view.count);
            for (std::size_t i = 0; i < view.count; ++i) items.emplace_back(view.items[i]);
            break;
        }
        case CaptureKind::Keywords: {
            auto& items = value_.emplace<Keywords>();
            for (std::size_t i = 0; i < view.count; ++i) {
                const auto& item = view.items[i];
                items.try_emplace(std::string(item.key, item.keySize), item);
            }
            break;
        }
        case CaptureKind::Module: value_ = capturedModule(view); break;
        case CaptureKind::Iterator: value_.emplace<LpyIterator>(view); break;
        case CaptureKind::Missing: break;
        }
    }
    bool has_value() const { return !std::holds_alternative<std::monostate>(value_); }
    double value() const {
        return scalar();
    }
    double value_or(double fallback) const { return has_value() ? value() : fallback; }
    operator double() const { return value(); }
    std::size_t size() const {
        if (const auto* map = std::get_if<Keywords>(&value_)) return map->size();
        if (const auto* iterator = std::get_if<LpyIterator>(&value_)) return iterator->size();
        return items().size();
    }
    bool empty() const { return size() == 0; }
    const LpyCapture& operator[](std::size_t index) const { return items().at(index); }
    const LpyCapture& at(const std::string& name) const { return keywords().at(name); }
    bool contains(std::string_view name) const { return keywords().find(name) != keywords().end(); }
    const List& items() const { return std::get<List>(value_); }
    const Keywords& keywords() const { return std::get<Keywords>(value_); }
    const LpyScalar& scalar() const { return std::get<LpyScalar>(value_); }
    template<class T> const T& as() const { return scalar().as<T>(); }
    const std::string& text() const { return scalar().text(); }
    const LpyModule& module() const { return std::get<LpyModule>(value_); }
    std::size_t position() const { return std::get<LpyIterator>(value_).position(); }
    bool at_end() const { return std::get<LpyIterator>(value_).at_end(); }
    LpyModule current() const { return std::get<LpyIterator>(value_).current(); }
    LpyModule next() { return std::get<LpyIterator>(value_).next(); }

private:
    std::variant<std::monostate, LpyScalar, List, Keywords, LpyModule, LpyIterator> value_;
};

LpyScalar::LpyScalar(const LpyCapture& value) : LpyScalar(value.scalar()) {}

template<class T, class Arg>
T lpy_typed_argument(Arg&& value) {
    using Source = std::decay_t<Arg>;
    if constexpr (std::is_same_v<Source, LpyScalar>) return value.template cast<T>();
    else if constexpr (std::is_same_v<Source, LpyCapture>) return value.scalar().template cast<T>();
    else if constexpr (std::is_arithmetic_v<T> && std::is_arithmetic_v<Source>)
        return lpy_numeric_parameter<T>(value);
    else return T(std::forward<Arg>(value));
}

// A model may opt a field type into turtle vector conversion by defining these
// functions alongside the type. The write operation is optional.
template<std::size_t N, std::enable_if_t<N == 2 || N == 3, int> = 0>
const std::array<double, N>& lpy_turtle_coordinates(const std::array<double, N>& value) { return value; }

template<std::size_t N>
void lpy_set_turtle_coordinates(std::array<double, N>& value, const std::array<double, N>& coordinates) {
    value = coordinates;
}

template<class T, class Coordinates, class = void>
struct CoordinatesWriter {
    static constexpr void (*write)(void*, const double*) = nullptr;
};
template<class T, class Coordinates>
struct CoordinatesWriter<T, Coordinates, std::void_t<decltype(lpy_set_turtle_coordinates(
                               std::declval<T&>(), std::declval<const Coordinates&>()))>> {
    static void write(void* address, const double* source) {
        Coordinates coordinates{};
        std::copy_n(source, coordinates.size(), coordinates.begin());
        lpy_set_turtle_coordinates(*static_cast<T*>(address), coordinates);
    }
};

template<class T, class = void>
struct CoordinatesReader { static const CoordinateAccess* access() { return nullptr; } };
template<class T>
struct CoordinatesReader<T, std::void_t<decltype(lpy_turtle_coordinates(std::declval<const T&>()))>> {
    using Coordinates = std::decay_t<decltype(lpy_turtle_coordinates(std::declval<const T&>()))>;
    static const CoordinateAccess* access() {
        static constexpr auto dimension = std::tuple_size<Coordinates>::value;
        static_assert(dimension == 2 || dimension == 3, "Turtle vectors need two or three coordinates");
        static const CoordinateAccess ops{dimension, [](const void* address, double* output) {
            const auto& coordinates = lpy_turtle_coordinates(*static_cast<const T*>(address));
            std::copy_n(coordinates.begin(), dimension, output);
        }, CoordinatesWriter<T, Coordinates>::write, [](const void* address) -> void* {
            if constexpr (std::is_copy_constructible_v<T>) return new T(*static_cast<const T*>(address));
            else throw std::invalid_argument("Turtle coordinates cannot be copied for mutation");
        }, [](void* address) noexcept { delete static_cast<T*>(address); }};
        return &ops;
    }
};

template<class T> const CoordinateAccess* lpy_coordinates_for() { return CoordinatesReader<T>::access(); }

template<class Params, auto Field>
FieldView lpy_read_field(const void* address) {
    const auto& value = std::launder(static_cast<const Params*>(address))->*Field;
    using T = std::decay_t<decltype(value)>;
    FieldView field{};
    if constexpr (std::is_arithmetic_v<T> || std::is_same_v<T, std::string>) {
        field.scalar = scalarViewOf(value);
    } else {
        field.address = &value;
        field.type = &lpy_object_type<T>;
        field.coordinates = CoordinatesReader<T>::access();
        field.scalar.kind = ScalarKind::Object;
    }
    return field;
}

template<class Params, auto Field>
void lpy_write_field(void* address, ScalarView scalar) {
    auto& value = std::launder(static_cast<Params*>(address))->*Field;
    using T = std::decay_t<decltype(value)>;
    if constexpr (std::is_assignable_v<decltype(value), T> && std::is_copy_constructible_v<T>)
        value = LpyScalar(scalar).template cast<T>();
    else throw std::invalid_argument("C++ module field is not assignable");
}

template<class Params, const auto& Names, auto... Fields>
struct TypedFields {
    static constexpr bool inlineScalars = (std::is_arithmetic_v<std::decay_t<decltype(std::declval<Params>().*Fields)>> && ...)
        && sizeof(Params) <= inlineRecordBytes && alignof(Params) <= alignof(std::max_align_t);
    static auto inlineCopier() {
        using Copy = void (*)(void*, const void*) noexcept;
        if constexpr (inlineScalars) return Copy([](void* dest, const void* source) noexcept {
            new (dest) Params(*std::launder(static_cast<const Params*>(source)));
        });
        else return Copy(nullptr);
    }
    static const RecordOps& ops() {
        static const RecordOps table{
            sizeof...(Fields), Names.data(), inlineCopier(),
            [](const void* payload, std::size_t index) {
                static constexpr std::array<FieldView (*)(const void*), sizeof...(Fields)> readers{
                    &lpy_read_field<Params, Fields>...};
                return readers.at(index)(payload);
            },
            [](const void* payload) -> void* {
                if constexpr (std::is_copy_constructible_v<Params>) return new Params(*static_cast<const Params*>(payload));
                else throw std::invalid_argument("C++ module fields cannot be copied for mutation");
            },
            [](void* payload) noexcept { delete static_cast<Params*>(payload); },
            [](void* payload, std::size_t index, ScalarView scalar) {
                static constexpr std::array<void (*)(void*, ScalarView), sizeof...(Fields)> writers{
                    &lpy_write_field<Params, Fields>...};
                writers.at(index)(payload, scalar);
            }
        };
        return table;
    }

    template<class... Args>
    static Params construct(Args&&... args) {
        return Params{lpy_typed_argument<std::decay_t<decltype(std::declval<Params>().*Fields)>>(
            std::forward<Args>(args))...};
    }
    template<class ProducerType, class... Values>
    static void emit(ProducerType& producer, std::string_view name, Values&&... args) {
        if constexpr (inlineScalars) {
            const auto payload = construct(std::forward<Values>(args)...);
            producer.appendInline(name, &ops(), &payload);
        } else producer.appendOwned(name, &ops(), new Params(construct(std::forward<Values>(args)...)));
    }
    template<class ProducerType, std::size_t... I>
    static int external(ProducerType& producer, std::string_view name, const ScalarView* args,
                        std::size_t count, std::index_sequence<I...>) noexcept {
        if (count != sizeof...(Fields)) return 1;
        if constexpr (((std::is_arithmetic_v<std::decay_t<decltype(std::declval<Params>().*Fields)>> ||
                        std::is_same_v<std::decay_t<decltype(std::declval<Params>().*Fields)>, std::string>) && ...)) {
            try { emit(producer, name, LpyScalar(args[I])...); return 0; }
            catch (...) { return 2; }
        } else return 2;
    }
    template<class... Args>
    static LpyRecord make(Args&&... args) {
        auto record = std::make_shared<Params>(construct(std::forward<Args>(args)...));
        return {ObjectValue::make(record.get(), &lpy_object_type<Params>, record), &ops()};
    }
};

const LpyModule& lpy_reinsert(const LpyModule& module) { return module; }
const LpyModule& lpy_reinsert(const LpyCapture& capture) { return capture.module(); }

using LpyCaptures = std::map<std::string, LpyCapture>;
using LpyPatternCaptures = LpyCaptures;
struct QueryScope {
    void* state;
    Query query;
    BindKeywords bindKeywords;
    const QueryScope* previous;
    inline static thread_local const QueryScope* current = nullptr;

    QueryScope(void* state, Query query, BindKeywords bindKeywords)
        : state(state), query(query), bindKeywords(bindKeywords), previous(current) { current = this; }
    ~QueryScope() { current = previous; }
};

bool lpy_query(bool left, std::size_t index, void* captures = nullptr, Capture capture = nullptr) {
    const auto* scope = QueryScope::current;
    if (!scope || !scope->query) throw std::logic_error("Context query requires an active rule match");
    const int result = scope->query(scope->state, left, index, captures, capture);
    if (result < 0) throw std::runtime_error("Context query failed");
    return result != 0;
}

template<class Value>
bool lpy_query(bool left, std::size_t index, std::map<std::string, Value>* captures) {
    const auto capture = [](void* target, const char* name, std::size_t length, const CaptureView* view) noexcept {
        try {
            static_cast<std::map<std::string, Value>*>(target)->insert_or_assign(
                std::string(name, length), Value(LpyCapture(*view)));
            return true;
        } catch (...) {
            return false;
        }
    };
    return lpy_query(left, index, captures, capture);
}

struct LpyPositional {
    std::vector<LpyScalar> values;
};

struct LpyKeywords {
    std::vector<std::pair<std::string, LpyScalar>> values;
};

template<class Range>
LpyPositional lpy_unpack(const Range& range) {
    LpyPositional result;
    for (const auto& value : range) result.values.emplace_back(value);
    return result;
}

LpyPositional lpy_unpack(const LpyCapture& capture) { return lpy_unpack(capture.items()); }

template<class Map>
LpyKeywords lpy_unpack_keywords(const Map& map) {
    LpyKeywords result;
    for (const auto& [key, value] : map)
        result.values.emplace_back(std::string(key), LpyScalar(value));
    return result;
}

LpyKeywords lpy_unpack_keywords(const LpyCapture& capture) { return lpy_unpack_keywords(capture.keywords()); }

struct LpyArgument {
    std::variant<LpyScalar, LpyPositional, LpyKeywords> value;
    template<class Value>
    LpyArgument(const Value& scalar) : value(std::in_place_type<LpyScalar>, scalar) {}
    LpyArgument(LpyPositional packed) : value(std::move(packed)) {}
    LpyArgument(LpyKeywords packed) : value(std::move(packed)) {}
};

LpyModule lpy_make_module(std::string name, std::initializer_list<LpyArgument> arguments) {
    LpyModule module{std::move(name), {}};
    std::vector<KeywordName> names;
    std::vector<LpyScalar> values;
    bool hasKeywords = false;
    for (const auto& argument : arguments) {
        if (const auto* scalar = std::get_if<LpyScalar>(&argument.value)) module.args.push_back(*scalar);
        else if (const auto* positional = std::get_if<LpyPositional>(&argument.value))
            module.args.insert(module.args.end(), positional->values.begin(), positional->values.end());
        else {
            hasKeywords = true;
            for (const auto& [key, value] : std::get<LpyKeywords>(argument.value).values) {
                names.push_back({key.data(), key.size()});
                values.push_back(value);
            }
        }
    }
    if (hasKeywords) {
        const auto* scope = QueryScope::current;
        if (!scope) throw std::logic_error("Keyword unpacking requires an active C++ rule");
        std::vector<std::size_t> positions(names.size());
        if (!scope->bindKeywords(scope->state, module.name.data(), module.name.size(), module.args.size(),
                                 names.data(), names.size(), positions.data()))
            throw std::runtime_error("Cannot bind C++ keyword arguments");
        module.args.resize(module.args.size() + values.size());
        for (std::size_t i = 0; i < values.size(); ++i) module.args.at(positions[i]) = values[i];
    }
    return module;
}

struct Producer {
    void* output;
    Emit emit;
    bool applied = false;

    void operator()() {
        // A terminal empty production by itself consumes the predecessor.
        // After nproduce it appends the same empty module as Python.
        if (applied) (*this)("");
        else applied = true;
    }
    void operator()(std::string_view name, std::initializer_list<LpyScalar> arguments = {}) {
        append(name, arguments.begin(), arguments.size());
    }
    void operator()(const LpyModule& module) {
        if (module.args.record()) {
            appendRecord(module.name, *module.args.record());
            return;
        }
        if (auto* ops = module.args.editedLayout()) {
            appendOwned(module.name, ops, module.args.editedCopy());
            return;
        }
        if (module.args.original()) {
            applied = true;
            emit(output, module.name.data(), module.name.size(), nullptr, 0, module.args.original(), nullptr);
            return;
        }
        append(module.name, module.args.data(), module.args.size(), module.captured.get());
    }

    void appendInline(std::string_view name, const RecordOps* ops, const void* source) {
        applied = true;
        RecordView view{ops, nullptr, nullptr, source};
        emit(output, name.data(), name.size(), nullptr, 0, nullptr, &view);
    }

    void appendOwned(std::string_view name, const RecordOps* ops, void* payload) {
        applied = true;
        RecordView view{ops, nullptr, payload};
        emit(output, name.data(), name.size(), nullptr, 0, nullptr, &view);
    }

    void appendRecord(std::string_view name, const LpyRecord& record) {
        applied = true;
        RecordView view{record.ops, record.owner.view()};
        emit(output, name.data(), name.size(), nullptr, 0, nullptr, &view);
    }

    void append(std::string_view name, const LpyScalar* arguments, std::size_t count, const void* captured = nullptr) {
        applied = true;
        if (count <= 1) {
            const auto view = count ? arguments->view() : ScalarView{};
            emit(output, name.data(), name.size(), &view, count, captured, nullptr);
            return;
        }
        std::array<ScalarView, 4> inlineViews;
        std::vector<ScalarView> overflow;
        auto* views = inlineViews.data();
        if (count > inlineViews.size()) {
            overflow.resize(count);
            views = overflow.data();
        }
        for (std::size_t i = 0; i < count; ++i) views[i] = arguments[i].view();
        emit(output, name.data(), name.size(), views, count, captured, nullptr);
    }
};
}
}
using namespace lpy::cpp;
)cpp";
    output << "namespace lpy::cpp { namespace {\n";
    for (std::size_t index = 0; index < model.typedModules.size(); ++index) {
        const auto factory = detail::typedModuleSymbol(index);
        output << "template<class... Args> LpyModule " << factory << "(std::string, Args&&...);\n"
               << "template<class... Args> void " << factory << "_emit(Producer&, std::string_view, Args&&...);\n"
               << "template<class Module> LpyModule " << factory << "_packed(Module module);\n";
    }
    output << "} }\n";
    output << R"cpp(
namespace lpy::cpp {
class HookTree {
public:
    HookTree(void* event, const HookTreeAccess& access) : event_(event), access_(access) {}
    std::size_t size() const { return access_.size(event_); }
    bool empty() const { return size() == 0; }

    LpyModule at(std::size_t index) const {
        CaptureView view;
        if (!access_.read(event_, index, &view)) throw std::out_of_range("Cannot read module in callback");
        return capturedModule(view);
    }
    LpyModule operator[](std::size_t index) const { return at(index); }
    void erase(std::size_t index) {
        if (!access_.erase(event_, index)) throw std::out_of_range("Cannot erase module in callback");
    }
    void replace(std::size_t index, const LpyModule& module) { write(index, true, module); }
    void insert(std::size_t index, const LpyModule& module) { write(index, false, module); }
    void append(const LpyModule& module) { insert(size(), module); }
    void append(std::string name, std::initializer_list<LpyArgument> args = {}) {
        append(lpy_make_module(std::move(name), args));
    }

private:
    struct Write {
        HookTree& tree;
        std::size_t index;
        bool replace;
        bool applied = false;
    };

    void write(std::size_t index, bool replace, const LpyModule& module) {
        Write operation{*this, index, replace};
        Producer producer{&operation, [](void* output, const char* name, std::size_t length,
                const ScalarView* args, std::size_t count, const void* original, const RecordView* record) noexcept {
            auto& op = *static_cast<Write*>(output);
            op.applied = op.tree.access_.write(op.tree.event_, op.index, op.replace, name, length,
                                               args, count, original, record);
        }};
        producer(module);
        if (!operation.applied) throw std::invalid_argument("Cannot write module in callback");
    }

    void* event_;
    const HookTreeAccess& access_;
};

class HookScene {
public:
    HookScene(void* scene, const HookSceneAccess& access) : scene_(scene), access_(access) {}
    explicit operator bool() const { return scene_ != nullptr; }
    std::size_t size() const { return scene_ ? access_.size(scene_) : 0; }
    bool empty() const { return size() == 0; }
    std::uint32_t shapeId(std::size_t index) const {
        std::uint32_t id;
        if (!scene_ || !access_.shapeId(scene_, index, &id)) throw std::out_of_range("No shape at index");
        return id;
    }
    void clear() const {
        if (!scene_) throw std::logic_error("Cannot edit a missing scene");
        access_.clear(scene_);
    }
    void erase(std::size_t index) const {
        if (!scene_ || !access_.erase(scene_, index)) throw std::out_of_range("No shape at index");
    }
    void append(const HookScene& source, std::size_t index) const {
        if (!scene_ || !source.scene_ || !access_.append(scene_, source.scene_, index))
            throw std::out_of_range("Cannot append shape from callback scene");
    }
    const void* nativeHandle() const { return scene_; }

private:
    void* scene_;
    const HookSceneAccess& access_;
};

struct DerivationEvent {
    std::size_t iteration;
    std::size_t size;
    HookTree tree;
    void* context;
    const HookAccess& access;

    HookScene scene() const { return {access.scene.get(context), access.scene}; }
    HookScene makeScene() const { return createScene(false); }
    HookScene renderScene() const { return createScene(true); }
    void replaceScene(const HookScene& scene) const {
        if (!scene || !access.scene.replace(context, scene.nativeHandle()))
            throw std::logic_error("Cannot replace the callback scene");
    }
    void useGroup(std::size_t group) const { access.setGroup(context, group); }
    void forward() const { access.setForward(context, true); }
    void backward() const { access.setForward(context, false); }
    void stop() const { access.stop(context); }

private:
    HookScene createScene(bool render) const {
        auto* scene = access.scene.create(context, render);
        if (!scene) throw std::logic_error("Scene creation requires EndEach or End");
        return {scene, access.scene};
    }
};
}
)cpp";
    for (const auto& block : model.declarations) writeBlock(output, block);
    output << R"cpp(
namespace {
struct NoHook {};
template<class Invoke>
void invokeCallback(DerivationEvent& event, Invoke invoke) {
    if constexpr (std::is_same_v<std::decay_t<decltype(invoke())>, HookScene>) event.replaceScene(invoke());
    else invoke();
}
template<class WithScene, class WithEvent, class WithoutEvent>
int invokeHook(DerivationEvent* event, WithScene withScene, WithEvent withEvent, WithoutEvent withoutEvent) {
    if constexpr (!std::is_same_v<decltype(withScene(*event, event->scene())), NoHook>) {
        if (event) invokeCallback(*event, [&] { return withScene(*event, event->scene()); });
        return 1;
    } else if constexpr (!std::is_same_v<decltype(withEvent(*event)), NoHook>) {
        if (event) invokeCallback(*event, [&] { return withEvent(*event); });
        return 1;
    } else if constexpr (!std::is_same_v<decltype(withoutEvent()), NoHook>) {
        if (event) invokeCallback(*event, withoutEvent);
        return 1;
    }
    return 0;
}
}
)cpp";
    for (const char* name : hookNames) {
        output << "namespace { template<class... Args> NoHook " << name << "(const Args&...) { return {}; } }\n"
               << "LPY_EXPORT int lpy_hook_" << name
               << "(void* context, std::size_t iteration, const HookAccess* access) noexcept {\n"
               << "    auto withEvent = [](auto& value) { return " << name << "(value); };\n"
               << "    auto withScene = [](auto& value, auto scene) { return ";
        if (std::string_view(name) == "EndEach" || std::string_view(name) == "End")
            output << name << "(value, scene)";
        else
            output << "NoHook{}";
        output << "; };\n"
               << "    auto withoutEvent = [] { return " << name << "(); };\n"
               << "    try {\n"
               << "        if (!context) return invokeHook(nullptr, withScene, withEvent, withoutEvent);\n"
               << "        DerivationEvent event{iteration, access->tree.size(context), {context, access->tree}, context, *access};\n"
               << "        return invokeHook(&event, withScene, withEvent, withoutEvent);\n"
               << "    } catch (...) { return -1; }\n}\n";
    }
    output << "namespace lpy::cpp { namespace {\n";
    writeTypedModules(output, model);
    output << "} }\n";
    output << "namespace lpy::cpp {\n"
           << "LPY_EXPORT int lpy_axiom(void* output, Emit emit, BindKeywords bindKeywords) noexcept {\n"
           << "    QueryScope activeQuery(output, nullptr, bindKeywords);\n"
           << "    Producer produce{output, emit};\n"
           << "    try {\n        const auto axiom =\n";
    writeBlock(output, *model.axiom);
    output << "        ;\n        for (const auto& module : axiom) produce(module);\n"
           << "        return 0;\n    } catch (...) { return -1; }\n}\n";
    for (std::size_t index = 0; index < model.fixedValues.size(); ++index) {
        output << "LPY_EXPORT int " << fixedValueSymbol(index) << "(void* output, EmitScalar emit) noexcept {\n"
               << "    try {\n        const LpyScalar value(\n";
        writeBlock(output, model.fixedValues[index]);
        output << "        );\n        emit(output, value.view());\n"
               << "        return 0;\n    } catch (...) { return -1; }\n}\n";
    }
    for (std::size_t index = 0; index < model.moduleLines.size(); ++index) {
        const auto& line = *model.moduleLines[index];
        if (!line.metadata.scale) continue;
        writeIntegerDirective(output, scaleSymbol(index), {line.source.line, *line.metadata.scale});
    }
    for (std::size_t index = 0; index < model.groups.size(); ++index)
        writeIntegerDirective(output, groupSymbol(index), model.groups[index]);
    for (std::size_t index = 0; index < model.numericDirectives.size(); ++index)
        writeIntegerDirective(output, numericSymbol(index), model.numericDirectives[index], "std::size_t");
    for (std::size_t index = 0; index < model.constraints.size(); ++index) {
        const auto& constraint = model.constraints[index];
        output << "LPY_EXPORT int " << constraintSymbol(index) << "(const CaptureView* argument) noexcept {\n"
               << "    try {\n        return [](" << (constraint.structured ? "LpyCapture " : "LpyScalar ")
               << PatternVariable(constraint.variable).varname() << ") { return static_cast<bool>((\n";
        writeBlock(output, constraint.expression);
        output << ")); }(LpyCapture(*argument)" << (constraint.structured ? "" : ".scalar()")
               << "); } catch (...) { return -1; }\n}\n";
    }
    for (std::size_t index = 0; index < model.rules.size(); ++index) {
        const auto& rule = model.rules[index];
        output << "LPY_EXPORT int " << ruleSymbol(index)
               << "(const CaptureView* args, void* output, Emit emit, Query query, BindKeywords bindKeywords) noexcept {\n"
               << "    QueryScope activeQuery(output, query, bindKeywords);\n"
               << "    Producer lpy_produce{output, emit};\n"
               << "    [[maybe_unused]] const auto nsproduce = [&](const LpyString& modules) {\n"
               << "        for (const auto& module : modules)\n"
               << "            lpy_produce(module);\n"
               << "    };\n"
               << "    try {\n"
               << "        auto body = [&](";
        for (std::size_t slot = 0; slot < rule.captures.size(); ++slot) {
            if (slot) output << ", ";
            const auto& capture = rule.captures[slot];
            output << (capture.structured ? "LpyCapture " : "LpyScalar ") << capture.name;
        }
        output << ") {\n";
        writeBlock(output, rule.body);
        output << "        };\n        body(";
        for (std::size_t slot = 0; slot < rule.captures.size(); ++slot) {
            if (slot) output << ", ";
            output << "LpyCapture(args[" << slot << "])";
            if (!rule.captures[slot].structured) output << ".scalar()";
        }
        output << ");\n        return lpy_produce.applied;\n    } catch (...) { return -1; }\n}\n";
    }
    output << "}\n";
}

using CompiledBody = int (*)(const CaptureView*, void*, Emit, Query, BindKeywords) noexcept;
using CompiledAxiom = int (*)(void*, Emit, BindKeywords) noexcept;
using CompiledConstraint = int (*)(const CaptureView*) noexcept;

class CompiledModel {
public:
    explicit CompiledModel(const SourceModel& model)
    {
        if (!directory_.isValid()) throw std::runtime_error("cannot create temporary build directory");
        const auto source = directory_.filePath("model.cpp");
#if defined(Q_OS_WIN)
        const auto target = directory_.filePath("model.dll");
#elif defined(Q_OS_MACOS)
        const auto target = directory_.filePath("model.dylib");
#else
        const auto target = directory_.filePath("model.so");
#endif
        {
            std::ofstream output(std::filesystem::u8path(source.toUtf8().constData()));
            writeSource(output, model);
            output.close();
            if (!output) throw std::runtime_error("cannot write generated C++");
        }

        auto compiler = qEnvironmentVariable("CXX");
        if (compiler.isEmpty()) {
#ifdef _MSC_VER
            compiler = "cl";
#else
            compiler = "c++";
#endif
        }
        const auto name = QFileInfo(compiler).completeBaseName().toLower();
        const bool msvc = name == "cl" || name == "clang-cl";
        const QStringList arguments = msvc
            ? QStringList{"/nologo", "/std:c++17", "/EHsc", "/LD", source, "/Fe:" + target}
            : QStringList{"-std=c++17", "-shared", "-fPIC", "-fvisibility=hidden", source, "-o", target};
        QProcess process;
        process.setWorkingDirectory(directory_.path());
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.start(compiler, arguments);
        if (!process.waitForStarted())
            throw std::runtime_error("cannot start C++ compiler '" + compiler.toStdString() +
                                     "': " + process.errorString().toStdString());
        if (!process.waitForFinished(-1) || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
            throw std::runtime_error("C++ compilation failed:\n" + process.readAll().toStdString());

        library_.setFileName(target);
        if (!library_.load()) throw std::runtime_error(library_.errorString().toStdString());
    }

    ~CompiledModel() { library_.unload(); }

    CompiledBody body(std::size_t index)
    {
        return resolve<CompiledBody>(ruleSymbol(index));
    }

    using ExternalFactory = int (*)(void*, Emit, const char*, std::size_t, const ScalarView*, std::size_t) noexcept;
    ExternalFactory moduleFactory(std::size_t index) {
        return resolve<ExternalFactory>(detail::typedModuleSymbol(index) + "_external");
    }

    CompiledHook hook(const char* name) {
        const auto function = resolve<CompiledHook>(std::string("lpy_hook_") + name);
        return function(nullptr, 0, nullptr) ? function : nullptr;
    }

    CompiledAxiom axiom() { return resolve<CompiledAxiom>("lpy_axiom"); }

    ParameterValue fixedValue(std::size_t index, std::size_t line)
    {
        struct Result {
            std::optional<ParameterValue> value;
            std::exception_ptr error;
        } result;
        const auto receive = [](void* output, ScalarView scalar) noexcept {
            auto& target = *static_cast<Result*>(output);
            try {
                if (scalar.kind == ScalarKind::Object)
                    throw std::invalid_argument("Fixed .lcpp pattern values must be scalar");
                target.value = readScalar(scalar);
            }
            catch (...) { target.error = std::current_exception(); }
        };
        using ReadValue = int (*)(void*, EmitScalar) noexcept;
        const auto status = resolve<ReadValue>(fixedValueSymbol(index))(&result, receive);
        if (result.error) std::rethrow_exception(result.error);
        if (status != 0 || !result.value)
            throw std::runtime_error("line " + std::to_string(line) + ": invalid C++ fixed pattern value");
        return std::move(*result.value);
    }

    CompiledConstraint constraint(std::size_t index)
    {
        return resolve<CompiledConstraint>(constraintSymbol(index));
    }

    bool matches(CompiledConstraint predicate, const CaptureView& value, const std::string& location) const
    {
        const auto result = predicate(&value);
        if (result < 0) throw std::runtime_error(location + ": exception in C++ pattern constraint");
        return result != 0;
    }

    template<class Integer = int>
    Integer directiveInteger(const std::string& symbol, std::size_t line, std::string_view directive)
    {
        using ReadInteger = int (*)(Integer*) noexcept;
        Integer value;
        if (resolve<ReadInteger>(symbol)(&value) != 0)
            throw std::runtime_error("line " + std::to_string(line) + ": invalid C++ " + std::string(directive) + " value");
        return value;
    }

private:
    template<class Function>
    Function resolve(const std::string& symbol)
    {
        auto address = library_.resolve(symbol.c_str());
        if (!address) throw std::runtime_error(library_.errorString().toStdString());
        return reinterpret_cast<Function>(address);
    }

    QTemporaryDir directory_;
    QLibrary library_;
};

struct ModuleBindings {
    std::unordered_map<std::string, core::ModuleClassPtr> declarations;
    std::vector<MatchingEngine::PatternString> queries;

    core::ModuleClassPtr findClass(const std::string& name) const {
        const auto declared = declarations.find(name);
        if (declared != declarations.end()) return declared->second;
        return core::ModuleClassTable::get().find(name);
    }

    core::ModuleClassPtr getClass(const std::string& name) const {
        if (auto type = findClass(name)) return type;
        return core::ModuleClassTable::get().getClass(name);
    }
};

ParamModule dynamicModule(const core::ModuleClassPtr& type, const std::vector<ParameterValue>& values) {
    ParamModule module(type);
    module.editArguments<NativeArguments>();
    for (const auto& value : values) module.append(value);
    return module;
}

struct StagedMetadata {
    core::ModuleClassPtr type;
    std::optional<std::vector<std::string>> parameters;
    std::shared_ptr<core::ModuleClassAttributes> attributes;
};

struct Production {
    LsysRule::Production modules;
    std::exception_ptr error;
    const ModuleBindings& modulesByName;
    LsysRule::Query* context;
    const std::shared_ptr<CompiledModel>& model;
};

void emitModule(void* output, const char* name, std::size_t length,
                const ScalarView* values, std::size_t count, const void* captured, const RecordView* record) noexcept
{
    auto& production = *static_cast<Production*>(output);
    std::unique_ptr<void, void (*)(void*)> transferred(record ? record->transfer : nullptr,
        record ? record->ops->destroy : nullptr);
    if (production.error) return;
    try {
        const auto* original = static_cast<const core::ParamModule*>(captured);
        const std::string spelling = length ? std::string(name, length) : std::string{};
        ParamModule module(original && spelling == original->name() ? original->getClass()
                                                                    : production.modulesByName.getClass(spelling));
        const bool updateRecord = original && values && count == original->size() &&
                                  original->hasArgumentLayout<NativeArguments>() && original->readArguments<NativeArguments>().typed();
        if (original && ((!values && !record) || updateRecord)) {
            module = ParamModule(*original);
            if (spelling != original->name())
                static_cast<core::Module&>(module) = core::Module(production.modulesByName.getClass(spelling));
        }
        if (record && record->ops->copyInline) {
            const void* source = record->inlineSource ? record->inlineSource
                : transferred ? transferred.get() : record->owner->value;
            module.editArguments<NativeArguments>().setInline(record->ops, source, production.model);
        } else if (transferred) {
            auto owned = NativeArguments::Record::adopt(*record->ops, transferred.release(), production.model);
            module.editArguments<NativeArguments>() = NativeArguments(std::move(owned));
        } else if (record) {
            auto retain = std::make_shared<ObjectValue>(ObjectValue::share(*record->owner));
            auto payload = std::shared_ptr<void>(retain, const_cast<void*>(record->owner->value));
            module.editArguments<NativeArguments>() = NativeArguments(NativeArguments::Record(
                *record->ops, std::move(payload), production.model));
        }
        for (std::size_t index = 0; index < count; ++index) {
            const auto view = values[index];
            if (updateRecord) {
                const auto field = readScalar(view);
                if (field != module.getParameterList().at(index)) module.setAt(index, field);
            } else if (view.kind == ScalarKind::Object && view.object && !view.object->modelBound) {
                // Release the model's object before releasing its library.
                auto owner = std::make_pair(production.model, ObjectValue::share(*view.object));
                module.append(ObjectValue::make(view.object->value, view.object->type, std::move(owner), true, view.object->coordinates));
            } else {
                module.append(readScalar(view));
            }
        }
        if (!original || values || record) module.ensureArgumentLayout<NativeArguments>();
        production.modules.push_back(std::move(module));
    } catch (...) {
        production.error = std::current_exception();
    }
}

bool bindKeywords(void* output, const char* name, std::size_t length, std::size_t positional,
                  const KeywordName* keywords, std::size_t count, std::size_t* positions) noexcept
{
    auto& production = *static_cast<Production*>(output);
    if (production.error) return false;
    try {
        const auto type = production.modulesByName.getClass(std::string(name, length));
        std::vector<std::string_view> names;
        names.reserve(count);
        for (std::size_t i = 0; i < count; ++i) names.emplace_back(keywords[i].text, keywords[i].size);
        const auto resolved = core::keywordArgumentPositions(*type, positional, names);
        if (!resolved.empty()) std::copy(resolved.begin(), resolved.end(), positions);
        return true;
    } catch (...) {
        production.error = std::current_exception();
        return false;
    }
}

using CaptureStorage = std::deque<std::vector<CaptureView>>;

template<class Payload>
const void* copyCapturePayload(const void* payload) noexcept
{
    try { return new Payload(*static_cast<const Payload*>(payload)); }
    catch (...) { return nullptr; }
}

template<class Payload>
void deleteCapturePayload(const void* payload) noexcept
{
    delete static_cast<const Payload*>(payload);
}

CaptureView moduleCaptureView(const core::ParamModule& module)
{
    CaptureView view;
    view.kind = CaptureKind::Module;
    view.count = module.size();
    view.text = module.name().data();
    view.textSize = module.name().size();
    view.payload = &module;
    view.copyPayload = copyCapturePayload<core::ParamModule>;
    view.deletePayload = deleteCapturePayload<core::ParamModule>;
    view.argumentAt = [](const void* payload, std::size_t index, void* output, void (*receive)(void*, ScalarView)) {
        const auto field = detail::NativeMatching::argument_at(*static_cast<const core::ParamModule*>(payload), index);
        receive(output, viewScalar(field));
    };
    return view;
}

struct HookState {
    LsysContext& context;
    const core::AxialTree& input;
    core::AxialTree* editable;
    const LsysContext::SceneProvider& renderScene;
    Production production;
    std::optional<PGL::ScenePtr> snapshot;
    std::vector<PGL::ScenePtr> createdScenes;
    PGL::ScenePtr replacement;
};

const HookAccess hookAccess{
    {
        [](void* event) noexcept { return static_cast<HookState*>(event)->input.size(); },
        [](void* event, std::size_t index, CaptureView* view) noexcept {
            auto& state = *static_cast<HookState*>(event);
            if (index >= state.input.size()) return false;
            *view = moduleCaptureView(state.input[index]);
            return true;
        },
        [](void* event, std::size_t index) noexcept {
            auto& state = *static_cast<HookState*>(event);
            if (!state.editable || index >= state.input.size()) return false;
            try {
                state.editable->erase(state.input.begin() + index);
                return true;
            } catch (...) {
                state.production.error = std::current_exception();
                return false;
            }
        },
        [](void* event, std::size_t index, bool replace, const char* name, std::size_t length,
           const ScalarView* args, std::size_t count, const void* original, const RecordView* record) noexcept {
            auto& state = *static_cast<HookState*>(event);
            // Use the rule producer so native records and library ownership survive edits.
            emitModule(&state.production, name, length, args, count, original, record);
            if (state.production.error) return false;
            const auto production = std::exchange(state.production.modules, {});
            const auto* module = production.single();
            if (!state.editable || !module || index > state.input.size() || (replace && index == state.input.size()))
                return false;
            try {
                if (replace) (*state.editable)[index] = *module;
                else state.editable->insertAt(index, *module);
                return true;
            } catch (...) {
                state.production.error = std::current_exception();
                return false;
            }
        }
    },
    {
        [](void* event) noexcept -> void* {
            auto& state = *static_cast<HookState*>(event);
            if (!state.renderScene) return nullptr;
            try {
                if (!state.snapshot) state.snapshot.emplace(state.renderScene(false));
                return state.snapshot->get();
            } catch (...) {
                state.production.error = std::current_exception();
                return nullptr;
            }
        },
        [](void* event, bool render) noexcept -> void* {
            auto& state = *static_cast<HookState*>(event);
            if (!state.renderScene) return nullptr;
            try {
                auto scene = render ? state.renderScene(true) : PGL::ScenePtr(new PGL::Scene);
                state.createdScenes.push_back(scene);
                return scene.get();
            } catch (...) {
                state.production.error = std::current_exception();
                return nullptr;
            }
        },
        [](void* event, const void* scene) noexcept {
            auto& state = *static_cast<HookState*>(event);
            if (state.snapshot && state.snapshot->get() == scene) {
                state.replacement = *state.snapshot;
                return true;
            }
            for (const auto& candidate : state.createdScenes) {
                if (candidate.get() == scene) {
                    state.replacement = candidate;
                    return true;
                }
            }
            return false;
        },
        [](void* scene) noexcept { static_cast<PGL::Scene*>(scene)->clear(); },
        [](void* scene, std::size_t index) noexcept {
            auto& target = *static_cast<PGL::Scene*>(scene);
            if (index >= target.size()) return false;
            target.erase(target.begin() + index);
            return true;
        },
        [](void* scene, const void* source, std::size_t index) noexcept {
            auto& target = *static_cast<PGL::Scene*>(scene);
            const auto& shapes = *static_cast<const PGL::Scene*>(source);
            if (index >= shapes.size()) return false;
            try {
                target.add(shapes.getAt(index));
                return true;
            } catch (...) {
                return false;
            }
        },
        [](const void* scene) noexcept -> std::size_t { return static_cast<const PGL::Scene*>(scene)->size(); },
        [](const void* scene, std::size_t index, std::uint32_t* id) noexcept {
            const auto& shapes = *static_cast<const PGL::Scene*>(scene);
            if (index >= shapes.size()) return false;
            const auto shape = shapes.getAt(index);
            const auto* concrete = dynamic_cast<const PGL::Shape*>(shape.get());
            if (!concrete) return false;
            *id = concrete->getId();
            return true;
        }
    },
    [](void* event, std::size_t group) noexcept { static_cast<HookState*>(event)->context.useGroup(group); },
    [](void* event, bool forward) noexcept {
        static_cast<HookState*>(event)->context.setDirection(forward ? core::eForward : core::eBackward);
    },
    [](void* event) noexcept { static_cast<HookState*>(event)->context.stop(); }
};

CaptureView captureView(const MatchValue& argument, CaptureStorage& storage)
{
    if (std::holds_alternative<std::monostate>(argument.value)) return {};
    if (const auto* list = std::get_if<MatchValue::List>(&argument.value)) {
        auto& items = storage.emplace_back();
        items.reserve(list->size());
        for (const auto& item : *list) items.push_back(captureView(item, storage));
        return {CaptureKind::List, {}, items.data(), items.size()};
    }
    if (const auto* keywords = std::get_if<MatchValue::Keywords>(&argument.value)) {
        auto& items = storage.emplace_back();
        items.reserve(keywords->size());
        for (const auto& [key, value] : *keywords) {
            auto item = captureView(value, storage);
            item.key = key.data();
            item.keySize = key.size();
            items.push_back(item);
        }
        return {CaptureKind::Keywords, {}, items.data(), items.size()};
    }
    if (const auto* scalar = std::get_if<PatternValue>(&argument.value))
        return {CaptureKind::Scalar, viewScalar(*scalar)};
    if (const auto* module = std::get_if<ParamModule>(&argument.value)) return moduleCaptureView(*module);
    if (const auto* iterator = std::get_if<IteratorCapture>(&argument.value)) {
        CaptureView view;
        view.kind = CaptureKind::Iterator;
        view.count = iterator->remaining->size();
        view.payload = iterator;
        view.copyPayload = copyCapturePayload<IteratorCapture>;
        view.deletePayload = deleteCapturePayload<IteratorCapture>;
        view.position = iterator->position;
        view.readIterator = [](const void* payload, std::size_t index, CaptureView* item) noexcept {
            const auto& remaining = *static_cast<const IteratorCapture*>(payload)->remaining;
            if (index >= remaining.size()) return false;
            try {
                *item = moduleCaptureView(remaining[index]);
                return true;
            } catch (const std::bad_cast&) {
                return false;
            }
        };
        return view;
    }
    throw std::invalid_argument("Unsupported capture value in a .lcpp rule");
}

int queryContext(void* output, bool left, std::size_t index, void* target, Capture capture) noexcept
{
    auto& production = *static_cast<Production*>(output);
    if (production.error) return -1;
    try {
        if (!production.context) throw std::logic_error("Context query requires an active rule match");
        const auto& pattern = production.modulesByName.queries.at(index);
        const auto values = left ? production.context->left(pattern) : production.context->right(pattern);
        if (!values) return 0;
        if (target) {
            LsysRule::Query::forEachCapture(pattern, *values, [&](const std::string& name, const MatchValue& value) {
                CaptureStorage storage;
                const auto view = captureView(value, storage);
                if (!capture(target, name.data(), name.size(), &view))
                    throw std::runtime_error("Cannot store C++ context capture '" + name + "'");
            });
        }
        return 1;
    } catch (...) {
        production.error = std::current_exception();
        return -1;
    }
}

} // namespace

class Lsystem::SourceBuilder {
public:
    using Builder = core::LsystemBuilder<LsysRule, std::shared_ptr<const ModuleFilter>>;
    static constexpr bool bindModulesFirst = true;

    SourceBuilder(const core::syntax::SourceDocument& document, LsysContext& context, const std::string& filename)
        : document(document), context(context), filename(filename) {}

    void prepare(const core::syntax::SyntaxTree& tree)
    {
        source = detail::lowerModel(document.source, document.layout, tree);
        compiled = std::make_shared<CompiledModel>(source);
    }

    // Host code, section markers and directives such as Axiom have already
    // been lowered to compiler inputs or to the native axiom tokens.
    void lower(const core::syntax::HostCodeNode&) {}
    void lower(const core::syntax::SectionNode&) {}
    void lower(const core::syntax::DirectiveNode&) {}
    void lower(const core::syntax::EndGroupNode&) {}
    void lower(const core::syntax::InitialisationNode&) {}

    int evaluateScale(const core::syntax::ModuleNode& line)
    {
        const auto index = nextModule++;
        return line.metadata.scale
            ? compiled->directiveInteger(scaleSymbol(index), line.source.line, "scale")
            : core::ModuleClass::DEFAULT_SCALE;
    }

    core::ModuleClassPtr findBase(const std::string& name) { return bindings->findClass(name); }

    [[noreturn]] void missingBase(const std::string& name, std::size_t)
    {
        throw std::invalid_argument("Undefined base class '" + name + "'");
    }

    core::ModuleClassPtr declareModule(const core::syntax::ModuleDeclaration& module)
    {
        const auto type = bindClass(module);
        metadata.try_emplace(type.get(), StagedMetadata{type, {}, {}}).first->second.parameters = module.parameters;
        return type;
    }

    core::ModuleClassPtr declareAlias(const core::syntax::ModuleDeclaration& module)
    {
        const auto type = bindings->findClass(*module.alias);
        if (!type) throw std::invalid_argument("Undefined module '" + *module.alias + "' for alias '" +
                                               module.name + "'");
        if (module.name == *module.alias) return type;
        context.validateScopedAliasName(module.name);
        if (!bindings->declarations.emplace(module.name, type).second)
            throw std::invalid_argument("Redeclaration of alias '" + module.name + "'");
        aliases.emplace_back(module.name, type);
        // Keep a target owned by the active context available after it is suspended.
        const auto* active = core::LsysContext::activeContext();
        if (active && active->isDeclared(type)) rememberClass(type);
        return type;
    }

    core::ModuleClassAttributes& attributesFor(const core::ModuleClassPtr& type)
    {
        auto& staged = metadata.try_emplace(type.get(), StagedMetadata{type, {}, {}}).first->second;
        if (!staged.attributes) staged.attributes = std::make_shared<core::ModuleClassAttributes>();
        return *staged.attributes;
    }

    void setModuleBases(const core::ModuleClassPtr& type, core::ModuleClassAttributes& attributes,
                        const core::ModuleClassList& bases)
    {
        auto& staged = metadata.at(type.get());
        const auto attributesOf = [&](const core::ModuleClass& type) -> const core::ModuleClassAttributes* {
            const auto entry = metadata.find(&type);
            return entry == metadata.end() ? nullptr : entry->second.attributes.get();
        };
        const auto parametersOf = [&](const core::ModuleClass& type) {
            const auto entry = metadata.find(&type);
            return entry != metadata.end() && entry->second.parameters ? *entry->second.parameters
                                                                     : type.getParameterNames();
        };
        if (!staged.parameters) staged.parameters = type->getParameterNames();
        attributes.setBases(*type, bases, *staged.parameters, attributesOf, parametersOf);
    }

    void modulesAdded(const core::syntax::ModuleNode&) {}

    core::ModuleClassList resolveFilter(const core::syntax::FilterNode&)
    {
        const auto& names = source.filters.at(nextFilter++);
        core::ModuleClassList modules;
        modules.reserve(names.size());
        for (const auto& name : names) modules.push_back(bindings->getClass(name));
        return modules;
    }

    ModuleFactory moduleFactory() const {
        std::unordered_map<const core::ModuleClass*, CompiledModel::ExternalFactory> factories;
        for (const auto& [name, index] : source.typedModuleIndices)
            factories.emplace(bindings->getClass(name).get(), compiled->moduleFactory(index));
        return [compiled = compiled, bindings = bindings, factories = std::move(factories)]
               (const std::string& name, const std::vector<ParameterValue>& values) {
            const auto type = bindings->getClass(name);
            const auto found = factories.find(type.get());
            if (found == factories.end()) return dynamicModule(type, values);
            std::vector<ScalarView> views;
            for (const auto& value : values) views.push_back(viewScalar(value));
            Production output{{}, {}, *bindings, nullptr, compiled};
            int status = found->second(&output, emitModule, name.data(), name.size(), views.data(), views.size());
            if (output.error) std::rethrow_exception(output.error);
            if (status == 1) throw std::invalid_argument("Wrong number of arguments for module '" + name + "'");
            if (status != 0) throw std::invalid_argument("Cannot convert arguments to the declared fields of '" + name + "'");
            return ParamModule(*output.modules.single());
        };
    }

    void finishBindings()
    {
        for (const auto& tokens : source.queries) bindings->queries.push_back(buildPattern(tokens));
    }

    std::optional<core::AxialTree> readAxiom() const
    {
        Production output{{}, {}, *bindings, nullptr, compiled};
        const auto status = compiled->axiom()(&output, emitModule, bindKeywords);
        if (output.error) std::rethrow_exception(output.error);
        if (status != 0) throw std::runtime_error("line " + std::to_string(source.axiom->firstLine) +
                                                  ": exception in C++ axiom");
        return std::move(output.modules).takeString();
    }

    std::optional<std::size_t> evaluateNumeric(const core::syntax::NumericDirectiveNode& node)
    {
        return compiled->directiveInteger<std::size_t>(numericSymbol(nextNumeric++), node.expression.line,
                                                       core::syntax::numericDirectiveName(node.setting));
    }

    std::size_t evaluateGroup(const core::syntax::GroupNode& node)
    {
        const auto line = node.expression.line;
        const auto group = compiled->directiveInteger(groupSymbol(nextGroup++), line, "group");
        if (group < 0)
            throw std::runtime_error("line " + std::to_string(line) + ": Invalid value for group : " + std::to_string(group));
        return static_cast<std::size_t>(group);
    }

    LsysRule prepareRule(const core::syntax::RuleNode&, std::size_t id, std::size_t group, char prefix)
    {
        const auto index = nextRule++;
        const auto& rule = source.rules.at(index);
        const auto& patterns = rule.patterns;
        LsysRule::Patterns nativePatterns{
            buildPattern(patterns.predecessor), buildPattern(patterns.left), buildPattern(patterns.newLeft),
            buildPattern(patterns.right), buildPattern(patterns.newRight)};
        const auto body = compiled->body(index);
        const auto location = filename + ":" + std::to_string(rule.body.firstLine);
        const auto execute = [compiled = compiled, bindings = bindings, body, location](
                                 const MatchArguments& arguments, LsysRule::Query* query) -> std::optional<LsysRule::Production> {
            CaptureStorage storage;
            boost::container::small_vector<CaptureView, 4> captures;
            captures.reserve(arguments.size());
            for (const auto& argument : arguments) captures.push_back(captureView(argument, storage));
            Production output{{}, {}, *bindings, query, compiled};
            const int applied = body(captures.data(), &output, emitModule, queryContext, bindKeywords);
            if (output.error) std::rethrow_exception(output.error);
            if (applied < 0) throw std::runtime_error(location + ": exception in C++ rule body");
            if (!applied) return std::nullopt;
            return std::move(output.modules);
        };
        LsysRule native(std::move(nativePatterns), execute, id, group, prefix);
        if (rule.staticProduction) native.setStaticProduction(execute({}, nullptr).value().takeString());
        return native;
    }

    void ruleAdded(const core::syntax::RuleNode&, LsysRule&) {}

    void finish(Builder&)
    {
        for (auto& [type, staged] : metadata) {
            if (staged.parameters && type->isPredefined()) {
                if (!staged.attributes) staged.attributes = std::make_shared<core::ModuleClassAttributes>();
                auto& names = staged.attributes->scopedParameterNames.emplace();
                for (std::size_t i = 0; i < staged.parameters->size(); ++i)
                    names.emplace((*staged.parameters)[i], i);
            } else if (staged.parameters) staged.type->setParameterNames(*staged.parameters);
            if (staged.attributes) attributes.emplace_back(staged.type, staged.attributes);
        }
    }

    void publish() {
        decltype(context.hooks_) hooks;
        for (std::size_t index = 0; index < hooks.size(); ++index) {
            const auto hook = compiled->hook(hookNames[index]);
            if (!hook) continue;
            hooks[index] = [compiled = compiled, bindings = bindings, hook, index, filename = filename]
                (LsysContext& active, const core::AxialTree& source, core::AxialTree* editable,
                 const LsysContext::SceneProvider& scene) {
                HookState event{active, source, editable, scene, {{}, {}, *bindings, nullptr, compiled}, {}, {}, {}};
                const auto status = hook(&event, active.getIterationNb(), &hookAccess);
                if (event.production.error) std::rethrow_exception(event.production.error);
                if (status < 0)
                    throw std::runtime_error(filename + ": exception in C++ " + hookNames[index]);
                if (event.replacement) return event.replacement;
                return event.snapshot.value_or(PGL::ScenePtr{});
            };
        }
        context.replaceLoadedDeclarations(declarations, aliases, std::move(attributes));
        context.hooks_ = std::move(hooks);
    }

private:
    void rememberClass(const core::ModuleClassPtr& type)
    {
        if (type->isPredefined()) return;
        if (std::find(declarations.begin(), declarations.end(), type) == declarations.end())
            declarations.push_back(type);
    }

    core::ModuleClassPtr bindClass(const core::syntax::ModuleDeclaration& module)
    {
        if (std::any_of(aliases.begin(), aliases.end(), [&](const auto& alias) {
                return alias.first == module.name;
            }))
            throw std::invalid_argument("Redeclaration of alias '" + module.name + "' as a module");
        auto type = bindings->findClass(module.name);
        if (!type) {
            type = core::ModuleClassTable::get().declare(module.name);
            type->desactivate();
        }
        bindings->declarations.emplace(module.name, type);
        rememberClass(type);
        return type;
    }

    MatchingEngine::PatternString buildPattern(const detail::SourcePattern& tokens) const
    {
        MatchingEngine::PatternString pattern;
        for (const auto& token : tokens) {
            PatternModule module(bindings->getClass(token.name));
            for (const auto& argument : token.arguments) {
                if (const auto* nested = std::get_if<detail::SourcePattern>(&argument))
                    module.append(PatternArgument::subpattern(buildPattern(*nested)));
                else if (const auto* constrained = std::get_if<detail::SourceConstrainedCapture>(&argument)) {
                    const auto& condition = source.constraints.at(constrained->condition);
                    const auto predicate = compiled->constraint(constrained->condition);
                    const auto location = filename + ":" + std::to_string(condition.expression.firstLine);
                    module.append(PatternArgument::constrainedCapture(condition.variable,
                        [compiled = compiled, predicate, location, structured = condition.structured](const MatchValue& value) {
                            CaptureStorage storage;
                            const auto view = captureView(value, storage);
                            return (structured || view.kind == CaptureKind::Scalar) &&
                                   compiled->matches(predicate, view, location);
                        }));
                } else if (const auto* target = std::get_if<detail::SourceModuleClass>(&argument)) {
                    module.append(PatternArgument::moduleClass(bindings->getClass(target->name)));
                } else if (const auto* literal = std::get_if<detail::SourceFixedValue>(&argument)) {
                    module.append(PatternArgument::literal(compiled->fixedValue(
                        literal->expression, source.fixedValues.at(literal->expression).firstLine)));
                } else module.append(std::get<PatternArgument>(argument));
            }
            pattern.push_back(std::move(module));
        }
        return pattern;
    }

    const core::syntax::SourceDocument& document;
    LsysContext& context;
    const std::string& filename;
    SourceModel source;
    std::shared_ptr<CompiledModel> compiled;
    std::shared_ptr<ModuleBindings> bindings = std::make_shared<ModuleBindings>();
    core::ModuleClassList declarations;
    LsysContext::LoadedAliases aliases;
    LsysContext::LoadedAttributes attributes;
    std::unordered_map<const core::ModuleClass*, StagedMetadata> metadata;
    std::size_t nextModule = 0;
    std::size_t nextFilter = 0;
    std::size_t nextNumeric = 0;
    std::size_t nextGroup = 0;
    std::size_t nextRule = 0;
};

core::AxialTree Lsystem::derive(const core::AxialTree& source, std::size_t iterations) {
    core::ContextMaintainer<LsysContext> scope(&context_);
    context_.enableEarlyReturn(false);
    lastComputedScene_ = {};
    PGL::ScenePtr sceneForPlot;
    auto result = deriveWithCallbacks(*this, context_, source, 0, iterations, false,
        [&](DerivationHook hook, core::AxialTree& tree, bool displayFrame) {
            if (hook == DerivationHook::EndEach) sceneForPlot = {};
            if (!context_.hasHook(hook)) return;
            if (hook == DerivationHook::EndEach || hook == DerivationHook::End) {
                const auto input = tree;
                auto scene = context_.runHook(hook, tree, [&](bool currentTree) {
                    if (currentTree) return sceneInterpretation(tree);
                    return core::render::callbackScene(displayFrame, [&] { return sceneInterpretation(input); });
                });
                if (scene) sceneForPlot = std::move(scene);
            } else context_.runHook(hook, tree);
        },
        [](core::AxialTree&, std::size_t) {},
        [](core::AxialTree&, std::size_t) { return true; },
        [this] { return IterationControl{getDirection(), getGroup()}; });
    context_.enableEarlyReturn(false);
    lastComputedScene_ = std::move(sceneForPlot);
    return result;
}

void Lsystem::read(const std::string& filename)
{
    try {
        loadDocument(LpyParsing::readDocument(filename), filename);
    } catch (const core::syntax::ParseError& error) {
        throw std::runtime_error(filename + ": line " + std::to_string(error.line) + ": " + error.what());
    } catch (const std::exception& error) {
        throw std::runtime_error(filename + ": " + error.what());
    }
}

void Lsystem::setCode(const std::string& code)
{
    const auto filename = getFilename();
    const auto label = filename.empty() ? std::string("<string>") : filename;
    try {
        loadDocument(LpyParsing::parseDocument(code), filename);
    } catch (const core::syntax::ParseError& error) {
        throw std::runtime_error(label + ": line " + std::to_string(error.line) + ": " + error.what());
    } catch (const std::exception& error) {
        throw std::runtime_error(label + ": " + error.what());
    }
}

ParamModule Lsystem::makeModule(const std::string& name, const std::vector<ParameterValue>& values) const {
    core::ContextMaintainer<LsysContext> scope(&context_);
    if (moduleFactory_) return moduleFactory_(name, values);
    return dynamicModule(core::ModuleClassTable::get().getClass(name), values);
}

void Lsystem::loadDocument(const core::syntax::SourceDocument& document, const std::string& filename)
{
    const auto label = filename.empty() ? std::string("<string>") : filename;
    SourceBuilder backend(document, context_, label);
    Lsystem loaded;
    loaded.setFilename(filename);
    SourceBuilder::Builder(loaded).build(document.tree, backend);
    loaded.ruleRevision_ = ruleRevision_ + 1;
    auto factory = backend.moduleFactory();
    Base::operator=(loaded);
    backend.publish();
    moduleFactory_ = std::move(factory);
    lastComputedScene_ = {};
}

} // namespace lpy::cpp
