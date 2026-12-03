// SPDX-License-Identifier: GPL-2.0-or-later
#include "lsystem.h"
#include "lpy_parser.h"
#include "../core/keywordarguments.h"

#include <QFileInfo>
#include <QLibrary>
#include <QProcess>
#include <QTemporaryDir>

#include <cmath>
#include <exception>
#include <filesystem>
#include <fstream>
#include <type_traits>
#include <unordered_map>

LPY_BEGIN_NAMESPACE
namespace cpp {
namespace {

using detail::SourceBlock;
using detail::SourceModel;

std::string ruleSymbol(std::size_t index) { return "lpy_rule_" + std::to_string(index); }
std::string scaleSymbol(std::size_t index) { return "lpy_scale_" + std::to_string(index); }
std::string groupSymbol(std::size_t index) { return "lpy_group_" + std::to_string(index); }
std::string numericSymbol(std::size_t index) { return "lpy_numeric_" + std::to_string(index); }
std::string constraintSymbol(std::size_t index) { return "lpy_constraint_" + std::to_string(index); }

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

void writeSource(std::ostream& output, const SourceModel& model)
{
    // The shared library exchanges only numbers and byte spans with LPy.
    output << R"cpp(
#include <cstddef>
#include <initializer_list>
#include <limits>
#include <map>
#include <stdexcept>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#ifdef _WIN32
#define LPY_EXPORT extern "C" __declspec(dllexport)
#else
#define LPY_EXPORT extern "C" __attribute__((visibility("default")))
#endif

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

using Emit = void (*)(void*, const char*, std::size_t, const double*, std::size_t, const void*) noexcept;

struct LpyModule {
    std::string name;
    std::vector<double> args;
    std::shared_ptr<const void> captured{};
};
using LpyString = std::vector<LpyModule>;
using LpyCaptures = std::map<std::string, double>;

enum class CaptureKind { Missing, Number, List, Keywords, Text, Module, Iterator };

struct CaptureView {
    CaptureKind kind = CaptureKind::Missing;
    double number = 0;
    const CaptureView* items = nullptr;
    std::size_t count = 0;
    const char* text = nullptr;
    std::size_t textSize = 0;
    const char* key = nullptr;
    std::size_t keySize = 0;
    const void* payload = nullptr;
    const void* (*copyPayload)(const void*) noexcept = nullptr;
    void (*deletePayload)(const void*) noexcept = nullptr;
    double (*numberAt)(const void*, std::size_t) noexcept = nullptr;
    std::size_t position = 0;
    bool (*readIterator)(const void*, std::size_t, CaptureView*) noexcept = nullptr;
};

std::shared_ptr<const void> ownCapture(CaptureView view) {
    std::shared_ptr<const void> snapshot(view.copyPayload(view.payload), view.deletePayload);
    if (!snapshot) throw std::bad_alloc();
    return snapshot;
}

LpyModule capturedModule(CaptureView view) {
    LpyModule module{std::string(view.text, view.textSize), {}, ownCapture(view)};
    module.args.reserve(view.count);
    for (std::size_t i = 0; i < view.count; ++i) module.args.push_back(view.numberAt(view.payload, i));
    return module;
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
        if (at_end() || !read_(snapshot_.get(), offset_, &view))
            throw std::out_of_range("End of captured LPy iterator");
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
        case CaptureKind::Number: value_ = view.number; break;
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
        case CaptureKind::Text: value_ = std::string(view.text, view.textSize); break;
        case CaptureKind::Module: value_ = capturedModule(view); break;
        case CaptureKind::Iterator: value_.emplace<LpyIterator>(view); break;
        case CaptureKind::Missing: break;
        }
    }
    bool has_value() const { return !std::holds_alternative<std::monostate>(value_); }
    double value() const {
        if (const auto* number = std::get_if<double>(&value_)) return *number;
        throw std::logic_error("Expected a numeric capture");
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
    const std::string& text() const { return std::get<std::string>(value_); }
    const LpyModule& module() const { return std::get<LpyModule>(value_); }
    std::size_t position() const { return std::get<LpyIterator>(value_).position(); }
    bool at_end() const { return std::get<LpyIterator>(value_).at_end(); }
    LpyModule current() const { return std::get<LpyIterator>(value_).current(); }
    LpyModule next() { return std::get<LpyIterator>(value_).next(); }

private:
    std::variant<std::monostate, double, List, Keywords, std::string, LpyModule, LpyIterator> value_;
};

const LpyModule& lpy_reinsert(const LpyModule& module) { return module; }
const LpyModule& lpy_reinsert(const LpyCapture& capture) { return capture.module(); }

using LpyPatternCaptures = std::map<std::string, LpyCapture>;
using Capture = bool (*)(void*, const char*, std::size_t, const CaptureView*) noexcept;
using Query = int (*)(void*, bool, std::size_t, void*, Capture) noexcept;

struct KeywordName {
    const char* text;
    std::size_t size;
};

using BindKeywords = bool (*)(void*, const char*, std::size_t, std::size_t,
                              const KeywordName*, std::size_t, std::size_t*) noexcept;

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
    if (!scope) throw std::logic_error("Context query requires an active rule match");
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
    std::vector<double> values;
};

struct LpyKeywords {
    std::vector<std::pair<std::string, double>> values;
};

template<class Range>
LpyPositional lpy_unpack(const Range& range) {
    LpyPositional result;
    for (const auto& value : range) result.values.emplace_back(static_cast<double>(value));
    return result;
}

LpyPositional lpy_unpack(const LpyCapture& capture) { return lpy_unpack(capture.items()); }

template<class Map>
LpyKeywords lpy_unpack_keywords(const Map& map) {
    LpyKeywords result;
    for (const auto& [key, value] : map)
        result.values.emplace_back(std::string(key), static_cast<double>(value));
    return result;
}

LpyKeywords lpy_unpack_keywords(const LpyCapture& capture) { return lpy_unpack_keywords(capture.keywords()); }

struct LpyArgument {
    std::variant<double, LpyPositional, LpyKeywords> value;
    LpyArgument(double number) : value(number) {}
    LpyArgument(const LpyCapture& capture) : value(capture.value()) {}
    LpyArgument(LpyPositional packed) : value(std::move(packed)) {}
    LpyArgument(LpyKeywords packed) : value(std::move(packed)) {}
};

LpyModule lpy_make_module(std::string name, std::initializer_list<LpyArgument> arguments) {
    LpyModule module{std::move(name), {}};
    std::vector<KeywordName> names;
    std::vector<double> values;
    bool hasKeywords = false;
    for (const auto& argument : arguments) {
        if (const auto* number = std::get_if<double>(&argument.value)) module.args.push_back(*number);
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
    void operator()(std::string_view name, std::initializer_list<double> arguments = {}) {
        append(name, arguments.begin(), arguments.size());
    }
    void operator()(const LpyModule& module) {
        append(module.name, module.args.data(), module.args.size(), module.captured.get());
    }

    void append(std::string_view name, const double* arguments, std::size_t count, const void* captured = nullptr) {
        applied = true;
        emit(output, name.data(), name.size(), arguments, count, captured);
    }
};
}
)cpp";
    for (const auto& block : model.declarations) writeBlock(output, block);
    for (std::size_t index = 0; index < model.moduleLines.size(); ++index) {
        const auto& line = model.moduleLines[index];
        if (!line.metadata.scale) continue;
        writeIntegerDirective(output, scaleSymbol(index), {line.source.line, *line.metadata.scale});
    }
    for (std::size_t index = 0; index < model.groups.size(); ++index)
        writeIntegerDirective(output, groupSymbol(index), model.groups[index]);
    for (std::size_t index = 0; index < model.numericDirectives.size(); ++index)
        writeIntegerDirective(output, numericSymbol(index), model.numericDirectives[index].expression, "std::size_t");
    for (std::size_t index = 0; index < model.constraints.size(); ++index) {
        const auto& constraint = model.constraints[index];
        output << "LPY_EXPORT int " << constraintSymbol(index) << "(const CaptureView* argument) noexcept {\n"
               << "    try {\n        return [](" << (constraint.structured ? "LpyCapture " : "double ")
               << PatternVariable(constraint.variable).varname() << ") { return static_cast<bool>((\n";
        writeBlock(output, constraint.expression);
        output << ")); }(LpyCapture(*argument)" << (constraint.structured ? "" : ".value()")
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
            output << (capture.structured ? "LpyCapture " : "double ") << capture.name;
        }
        output << ") {\n";
        writeBlock(output, rule.body);
        output << "        };\n        body(";
        for (std::size_t slot = 0; slot < rule.captures.size(); ++slot) {
            if (slot) output << ", ";
            output << "LpyCapture(args[" << slot << "])";
            if (!rule.captures[slot].structured) output << ".value()";
        }
        output << ");\n        return lpy_produce.applied;\n    } catch (...) { return -1; }\n}\n";
    }
}

using Emit = void (*)(void*, const char*, std::size_t, const double*, std::size_t, const void*) noexcept;

// Keep this view in sync with the declaration emitted by writeSource.
enum class CaptureKind { Missing, Number, List, Keywords, Text, Module, Iterator };

struct CaptureView {
    CaptureKind kind = CaptureKind::Missing;
    double number = 0;
    const CaptureView* items = nullptr;
    std::size_t count = 0;
    const char* text = nullptr;
    std::size_t textSize = 0;
    const char* key = nullptr;
    std::size_t keySize = 0;
    const void* payload = nullptr;
    const void* (*copyPayload)(const void*) noexcept = nullptr;
    void (*deletePayload)(const void*) noexcept = nullptr;
    double (*numberAt)(const void*, std::size_t) noexcept = nullptr;
    std::size_t position = 0;
    bool (*readIterator)(const void*, std::size_t, CaptureView*) noexcept = nullptr;
};

using Capture = bool (*)(void*, const char*, std::size_t, const CaptureView*) noexcept;
using Query = int (*)(void*, bool, std::size_t, void*, Capture) noexcept;

struct KeywordName {
    const char* text;
    std::size_t size;
};

using BindKeywords = bool (*)(void*, const char*, std::size_t, std::size_t,
                              const KeywordName*, std::size_t, std::size_t*) noexcept;
using CompiledBody = int (*)(const CaptureView*, void*, Emit, Query, BindKeywords) noexcept;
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

struct StagedMetadata {
    core::ModuleClassPtr type;
    std::optional<std::vector<std::string>> parameters;
    std::shared_ptr<core::ModuleClassAttributes> attributes;
};

struct Production {
    ModuleString modules;
    std::exception_ptr error;
    const ModuleBindings& modulesByName;
    LsysRule::Query* context;
};

double projectedNumber(const PatternValue& value);

void emitModule(void* output, const char* name, std::size_t length,
                const double* values, std::size_t count, const void* captured) noexcept
{
    auto& production = *static_cast<Production*>(output);
    if (production.error) return;
    try {
        const auto* original = static_cast<const MatchModule*>(captured);
        const std::string spelling = length ? std::string(name, length) : std::string{};
        MatchModule module(original && spelling == original->name() ? original->getClass()
                                                                    : production.modulesByName.getClass(spelling));
        for (std::size_t index = 0; index < count; ++index) {
            if (original && index < original->size()) {
                const auto& value = original->getAt(index);
                const auto projection = projectedNumber(value);
                const bool unchanged = projection == values[index] &&
                    (projection != 0 || std::signbit(projection) == std::signbit(values[index]));
                if (unchanged || (std::isnan(projection) && std::isnan(values[index]))) {
                    module.append(value);
                    continue;
                }
            }
            module.append(values[index]);
        }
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

std::optional<double> numericValue(const PatternValue& scalar)
{
    return std::visit([](const auto& value) -> std::optional<double> {
        if constexpr (std::is_arithmetic_v<std::decay_t<decltype(value)>>) return static_cast<double>(value);
        else return std::nullopt;
    }, scalar);
}

double projectedNumber(const PatternValue& value)
{
    return numericValue(value).value_or(std::numeric_limits<double>::quiet_NaN());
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

CaptureView moduleCaptureView(const MatchModule& module) noexcept
{
    CaptureView view;
    view.kind = CaptureKind::Module;
    view.count = module.size();
    view.text = module.name().data();
    view.textSize = module.name().size();
    view.payload = &module;
    view.copyPayload = copyCapturePayload<MatchModule>;
    view.deletePayload = deleteCapturePayload<MatchModule>;
    view.numberAt = [](const void* payload, std::size_t index) noexcept {
        return projectedNumber(static_cast<const MatchModule*>(payload)->getAt(index));
    };
    return view;
}

CaptureView captureView(const MatchValue& argument, CaptureStorage& storage)
{
    if (std::holds_alternative<std::monostate>(argument.value)) return {};
    if (const auto* list = std::get_if<MatchValue::List>(&argument.value)) {
        auto& items = storage.emplace_back();
        items.reserve(list->size());
        for (const auto& item : *list) items.push_back(captureView(item, storage));
        return {CaptureKind::List, 0, items.data(), items.size()};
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
        return {CaptureKind::Keywords, 0, items.data(), items.size()};
    }
    if (const auto* scalar = std::get_if<PatternValue>(&argument.value)) {
        if (const auto* text = std::get_if<std::string>(scalar))
            return {CaptureKind::Text, 0, nullptr, 0, text->data(), text->size()};
        if (const auto value = numericValue(*scalar)) return {CaptureKind::Number, *value};
    }
    if (const auto* module = std::get_if<MatchModule>(&argument.value)) return moduleCaptureView(*module);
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
            *item = moduleCaptureView(remaining[index]);
            return true;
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

void Lsystem::read(const std::string& filename)
{
    try {
        const auto source = detail::readModel(filename);
        const auto compiled = std::make_shared<CompiledModel>(source);
        auto bindings = std::make_shared<ModuleBindings>();
        auto& table = core::ModuleClassTable::get();
        core::ModuleClassList declarations;
        LsysContext::LoadedAliases aliases;
        std::unordered_map<const core::ModuleClass*, StagedMetadata> metadata;
        const auto rememberClass = [&](const core::ModuleClassPtr& type) {
            if (std::find(declarations.begin(), declarations.end(), type) == declarations.end())
                declarations.push_back(type);
        };
        const auto resolveDeclaration = [&](const core::syntax::ModuleDeclaration& module) {
            if (module.alias) {
                const auto type = bindings->findClass(*module.alias);
                if (!type) throw std::invalid_argument("Undefined module '" + *module.alias + "' for alias '" +
                                                       module.name + "'");
                if (module.name == *module.alias) return type;
                context_.validateScopedAliasName(module.name);
                if (!bindings->declarations.emplace(module.name, type).second)
                    throw std::invalid_argument("Redeclaration of alias '" + module.name + "'");
                aliases.emplace_back(module.name, type);
                // Keep a target owned by the active context available after it is suspended.
                const auto* active = core::LsysContext::activeContext();
                if (active && active->isDeclared(type)) rememberClass(type);
                return type;
            }
            if (std::any_of(aliases.begin(), aliases.end(), [&](const auto& alias) {
                    return alias.first == module.name;
                }))
                throw std::invalid_argument("Redeclaration of alias '" + module.name + "' as a module");
            auto type = bindings->findClass(module.name);
            if (!type) {
                type = table.declare(module.name);
                type->desactivate();
            }
            bindings->declarations.emplace(module.name, type);
            rememberClass(type);
            return type;
        };
        const auto attributesOf = [&](const core::ModuleClass& type) -> const core::ModuleClassAttributes* {
            const auto entry = metadata.find(&type);
            return entry == metadata.end() ? nullptr : entry->second.attributes.get();
        };
        const auto parametersOf = [&](const core::ModuleClass& type) {
            const auto entry = metadata.find(&type);
            return entry != metadata.end() && entry->second.parameters ? *entry->second.parameters
                                                                     : type.getParameterNames();
        };
        std::vector<std::shared_ptr<const ModuleFilter>> filters;
        const auto resolveFilters = [&](std::size_t beforeDeclaration) {
            while (filters.size() < source.filters.size()) {
                const auto& filter = source.filters[filters.size()];
                if (filter.beforeDeclaration != beforeDeclaration) break;
                core::ModuleClassList modules;
                modules.reserve(filter.modules.size());
                for (const auto& name : filter.modules) modules.push_back(bindings->getClass(name));
                if (modules.empty()) filters.emplace_back();
                else filters.push_back(std::make_shared<core::ModuleClassFilter>(modules, filter.method));
            }
        };
        // Build declarations in source order without publishing their metadata until loading succeeds.
        for (std::size_t index = 0; index < source.moduleLines.size(); ++index) {
            resolveFilters(index);
            const auto& line = source.moduleLines[index];
            const auto scale = line.metadata.scale
                ? compiled->directiveInteger(scaleSymbol(index), line.source.line, "scale")
                : core::ModuleClass::DEFAULT_SCALE;
            core::ModuleClassList bases;
            for (const auto& name : line.metadata.bases) {
                auto base = bindings->findClass(name);
                if (!base) throw std::invalid_argument("Undefined base class '" + name + "'");
                bases.push_back(std::move(base));
            }
            for (const auto& module : line.declarations) {
                const auto type = resolveDeclaration(module);
                auto& staged = metadata.try_emplace(type.get(), StagedMetadata{type, {}, {}}).first->second;
                if (!module.alias) staged.parameters = module.parameters;
                if (scale == core::ModuleClass::DEFAULT_SCALE && bases.empty()) continue;
                if (!staged.attributes) staged.attributes = std::make_shared<core::ModuleClassAttributes>();
                if (scale != core::ModuleClass::DEFAULT_SCALE) staged.attributes->scale = scale;
                if (!bases.empty()) {
                    if (!staged.parameters) staged.parameters = type->getParameterNames();
                    staged.attributes->setBases(*type, bases, *staged.parameters, attributesOf, parametersOf);
                }
            }
        }
        resolveFilters(source.moduleLines.size());
        ModuleString axiom;
        for (const auto& token : source.axiom) {
            MatchModule module(bindings->getClass(token.name));
            for (const auto value : token.arguments) module.append(value);
            axiom.push_back(std::move(module));
        }
        const auto buildPattern = [&](const auto& build, const detail::SourcePattern& tokens) -> MatchingEngine::PatternString {
            MatchingEngine::PatternString pattern;
            for (const auto& token : tokens) {
                PatternModule module(bindings->getClass(token.name));
                for (const auto& argument : token.arguments) {
                    if (const auto* nested = std::get_if<detail::SourcePattern>(&argument))
                        module.append(PatternArgument::subpattern(build(build, *nested)));
                    else if (const auto* constrained = std::get_if<detail::SourceConstrainedCapture>(&argument)) {
                        const auto& condition = source.constraints.at(constrained->condition);
                        const auto predicate = compiled->constraint(constrained->condition);
                        const auto location = filename + ":" + std::to_string(condition.expression.firstLine);
                        module.append(PatternArgument::constrainedCapture(condition.variable,
                            [compiled, predicate, location, structured = condition.structured](const MatchValue& value) {
                                CaptureStorage storage;
                                const auto view = captureView(value, storage);
                                return (structured || view.kind == CaptureKind::Number) &&
                                       compiled->matches(predicate, view, location);
                            }));
                    } else if (const auto* target = std::get_if<detail::SourceModuleClass>(&argument)) {
                        module.append(PatternArgument::moduleClass(bindings->getClass(target->name)));
                    } else module.append(std::get<PatternArgument>(argument));
                }
                pattern.push_back(std::move(module));
            }
            return pattern;
        };
        const auto lower = [&](const detail::SourcePattern& tokens) { return buildPattern(buildPattern, tokens); };
        for (const auto& tokens : source.queries) bindings->queries.push_back(lower(tokens));
        Lsystem loaded;
        loaded.setFilename(filename);
        loaded.setAxiom(axiom);
        for (std::size_t index = 0; index < source.numericDirectives.size(); ++index) {
            const auto& directive = source.numericDirectives[index];
            const bool derivation = directive.setting == core::syntax::NumericSetting::DerivationLength;
            const auto value = compiled->directiveInteger<std::size_t>(numericSymbol(index), directive.expression.firstLine,
                                                                       derivation ? "derivation length" : "maximum depth");
            if (derivation) loaded.setDerivationLength(value);
            else loaded.setDecompositionMaxDepth(value);
        }
        std::vector<std::size_t> groups;
        groups.reserve(source.groups.size());
        for (std::size_t index = 0; index < source.groups.size(); ++index) {
            const auto line = source.groups[index].firstLine;
            const auto group = compiled->directiveInteger(groupSymbol(index), line, "group");
            if (group < 0)
                throw std::runtime_error("line " + std::to_string(line) + ": Invalid value for group : " + std::to_string(group));
            groups.push_back(static_cast<std::size_t>(group));
        }
        for (std::size_t index = 0; index < source.rules.size(); ++index) {
            const auto& rule = source.rules[index];
            const auto group = rule.group ? groups.at(*rule.group) : 0;
            const auto type = rule.section == core::syntax::RuleSection::Decomposition ? eDecomposition : eProduction;
            const auto& patterns = rule.patterns;
            LsysRule::Patterns nativePatterns{
                lower(patterns.predecessor), lower(patterns.left), lower(patterns.newLeft),
                lower(patterns.right), lower(patterns.newRight)};
            const auto body = compiled->body(index);
            const auto location = filename + ":" + std::to_string(rule.body.firstLine);
            LsysRule nativeRule(std::move(nativePatterns),
                [compiled, bindings, body, location](const MatchArguments& arguments, LsysRule::Query* query)
                    -> std::optional<ModuleString> {
                    CaptureStorage storage;
                    std::vector<CaptureView> captures;
                    captures.reserve(arguments.size());
                    for (const auto& argument : arguments) captures.push_back(captureView(argument, storage));
                    Production output{{}, {}, *bindings, query};
                    const int applied = body(captures.data(), &output, emitModule, queryContext, bindKeywords);
                    if (output.error) std::rethrow_exception(output.error);
                    if (applied < 0) throw std::runtime_error(location + ": exception in C++ rule body");
                    if (!applied) return std::nullopt;
                    return std::move(output.modules);
                }, loaded.nbRules(type, group), group, type == eDecomposition ? 'd' : 'p');
            if (rule.filter) nativeRule.consider(filters.at(*rule.filter));
            loaded.addRule(std::move(nativeRule), type, group);
        }
        LsysContext::LoadedAttributes attributes;
        for (const auto& [type, staged] : metadata) {
            if (staged.parameters) staged.type->setParameterNames(*staged.parameters);
            if (staged.attributes) attributes.emplace_back(staged.type, staged.attributes);
        }
        loaded.ruleRevision_ = ruleRevision_ + 1;
        Base::operator=(loaded);
        context_.replaceLoadedDeclarations(declarations, aliases, std::move(attributes));
    } catch (const std::exception& error) {
        throw std::runtime_error(filename + ": " + error.what());
    }
}

} // namespace cpp
LPY_END_NAMESPACE
