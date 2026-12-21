// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../graphic_kind.h"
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

namespace lpy::model::detail {

#define LPY_MODEL_OBJECT(...) __VA_ARGS__
#include "object_value.h"
#undef LPY_MODEL_OBJECT
#define LPY_MODEL_ABI(...) __VA_ARGS__
#include "model_abi.inc"
#undef LPY_MODEL_ABI
#define LPY_DYNAMIC_SCALAR(...) __VA_ARGS__
#include "dynamic_scalar.inc"
#undef LPY_DYNAMIC_SCALAR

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


// Graphical values only own a reference to a host snapshot. No PlantGL
// headers, linked symbols or C++ library types cross the model boundary.
template<GraphicKind Kind>
class Graphic {
public:
    static constexpr GraphicKind kind = Kind;
    Graphic() = default;
    explicit Graphic(ScalarView source) {
        if (source.kind != ScalarKind::Object ||
            (source.object && (!source.object->graphic || source.object->graphic->kind != Kind)))
            throw std::invalid_argument("Incompatible graphical parameter");
        if (source.object) owner_.emplace(ObjectValue::share(*source.object));
    }
    const ObjectView* view() const noexcept { return owner_ ? owner_->view() : nullptr; }
    explicit operator bool() const noexcept { return view() != nullptr; }

    double operator()(double x) const {
        static_assert(Kind == GraphicKind::Function, "Only a Function can be evaluated");
        return sample(x)[0];
    }
    std::array<double, 2> getPointAt(double t) const {
        static_assert(Kind == GraphicKind::Curve2D, "getPointAt requires a Curve2D");
        return sample(t);
    }

private:
    std::array<double, 2> sample(double x) const {
        std::array<double, 2> result{};
        const auto* object = view();
        if (!object || !object->graphic->sample(object->value, x, result.data()))
            throw std::out_of_range("Cannot sample graphical parameter");
        return result;
    }
    std::optional<ObjectValue> owner_;
};

template<class T> inline constexpr GraphicKind graphicKind = GraphicKind::None;
template<GraphicKind Kind> inline constexpr GraphicKind graphicKind<Graphic<Kind>> = Kind;

class LpyCapture;

template<class T> inline constexpr char lpy_object_type = 0;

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
        !std::is_same_v<Value, ScalarView> && !std::is_same_v<Value, ObjectValue> &&
        graphicKind<Value> == GraphicKind::None, int> = 0>
    LpyScalar(T&& value) : value_(ownObject<Value>(std::forward<T>(value))) {}
    template<GraphicKind Kind>
    LpyScalar(const Graphic<Kind>& value) : LpyScalar(scalarViewOf(value)) {}

    template<class T> decltype(auto) as() const {
        if constexpr (graphicKind<T> != GraphicKind::None) {
            return T(value_.view());
        } else if constexpr (std::is_same_v<T, bool> || std::is_same_v<T, std::int64_t> ||
                      std::is_same_v<T, std::uint64_t> || std::is_same_v<T, double> ||
                      std::is_same_v<T, std::string>) {
            return value_.get<T>();
        } else {
            const auto view = value_.view();
            if (view.kind != ScalarKind::Object || !view.object)
                throw std::invalid_argument("Unexpected type for a captured C++ object");
            if constexpr (std::is_same_v<T, TurtleVector>) {
                if (view.object->isTurtleVector()) return *static_cast<const T*>(view.object->value);
            }
            if (view.object->type != &lpy_object_type<T>)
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

inline std::shared_ptr<const void> ownCapture(CaptureView view) {
    std::shared_ptr<const void> snapshot(view.copyPayload(view.payload), view.deletePayload);
    if (!snapshot) throw std::bad_alloc();
    return snapshot;
}

inline LpyModule capturedModule(CaptureView view) {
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
    template<class T> decltype(auto) as() const { return scalar().as<T>(); }
    const std::string& text() const { return scalar().text(); }
    const LpyModule& module() const { return std::get<LpyModule>(value_); }
    std::size_t position() const { return std::get<LpyIterator>(value_).position(); }
    bool at_end() const { return std::get<LpyIterator>(value_).at_end(); }
    LpyModule current() const { return std::get<LpyIterator>(value_).current(); }
    LpyModule next() { return std::get<LpyIterator>(value_).next(); }

private:
    std::variant<std::monostate, LpyScalar, List, Keywords, LpyModule, LpyIterator> value_;
};

inline LpyScalar::LpyScalar(const LpyCapture& value) : LpyScalar(value.scalar()) {}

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
    if constexpr (std::is_arithmetic_v<T> || std::is_same_v<T, std::string> || graphicKind<T> != GraphicKind::None) {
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

inline const LpyModule& lpy_reinsert(const LpyModule& module) { return module; }
inline const LpyModule& lpy_reinsert(const LpyCapture& capture) { return capture.module(); }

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

inline bool lpy_query(bool left, std::size_t index, void* captures = nullptr, Capture capture = nullptr) {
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

inline LpyPositional lpy_unpack(const LpyCapture& capture) { return lpy_unpack(capture.items()); }

template<class Map>
LpyKeywords lpy_unpack_keywords(const Map& map) {
    LpyKeywords result;
    for (const auto& [key, value] : map)
        result.values.emplace_back(std::string(key), LpyScalar(value));
    return result;
}

inline LpyKeywords lpy_unpack_keywords(const LpyCapture& capture) { return lpy_unpack_keywords(capture.keywords()); }

struct LpyArgument {
    std::variant<LpyScalar, LpyPositional, LpyKeywords> value;
    template<class Value>
    LpyArgument(const Value& scalar) : value(std::in_place_type<LpyScalar>, scalar) {}
    LpyArgument(LpyPositional packed) : value(std::move(packed)) {}
    LpyArgument(LpyKeywords packed) : value(std::move(packed)) {}
};

inline LpyModule lpy_make_module(std::string name, std::initializer_list<LpyArgument> arguments) {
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

} // namespace lpy::model::detail
