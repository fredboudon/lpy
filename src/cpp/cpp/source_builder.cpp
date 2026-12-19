// SPDX-License-Identifier: GPL-2.0-or-later
#include "lsystem.h"
#include "compilation.h"
#include "lpy_parser.h"
#include "model_source.h"
#include "compiled_model.h"
#include "../core/keywordarguments.h"
#include "../core/lsystembuilder.h"
#include "../core/sourcemoduledeclarations.h"
#include "../core/parsing/lexical.h"
#include "../core/parsing/model_language.h"
#include <plantgl/scenegraph/scene/shape.h>

#include <boost/container/small_vector.hpp>

#include <exception>
#include <thread>
#include <type_traits>
#include <unordered_map>

namespace lpy::cpp {
namespace {

using detail::SourceModel;
using detail::ObjectValue;

using namespace detail;

struct ModuleBindings : core::SourceModuleClasses {
    std::vector<MatchingEngine::PatternString> queries;
};

ParamModule dynamicModule(const core::ModuleClassPtr& type, const std::vector<ParameterValue>& values) {
    ParamModule module(type);
    module.editArguments<NativeArguments>();
    for (const auto& value : values) module.append(value);
    return module;
}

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
        const auto field = detail::MatchingBackend::argument_at(*static_cast<const core::ParamModule*>(payload), index);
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
    std::optional<PGL::ScenePtr> replacement;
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
            if (!scene && state.renderScene) {
                state.replacement.emplace();
                return true;
            }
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
    [](void* event) noexcept { static_cast<HookState*>(event)->context.stop(); },
    [](void* event, bool enabled) noexcept { static_cast<HookState*>(event)->context.frameDisplay(enabled); },
    [](void* event, const char* message, std::size_t size) noexcept {
        auto& state = *static_cast<HookState*>(event);
        try {
            state.context.requestSelection(std::string(std::string_view(message, size)));
        } catch (...) {
            state.production.error = std::current_exception();
        }
    },
    [](void* event, const char* name, std::size_t length, const ScalarView* args,
       std::size_t count, const void* original, const RecordView* record) noexcept {
        emitModule(&static_cast<HookState*>(event)->production, name, length, args, count, original, record);
    }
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
        if (!target) return production.context->match(left, pattern).has_value();
        return production.context->capture(left, pattern, [&](const std::string& name, const MatchValue& value) {
            CaptureStorage storage;
            const auto view = captureView(value, storage);
            if (!capture(target, name.data(), name.size(), &view))
                throw std::runtime_error("Cannot store C++ context capture '" + name + "'");
        });
    } catch (...) {
        production.error = std::current_exception();
        return -1;
    }
}

// Keep the AST at a fixed address until the last plan and source references
// have been consumed. No loaded library, context or turtle is needed here.
struct PreparedSource {
    core::syntax::SourceDocument document;
    core::LsystemBuildPlan plan;
    SourceModel source;
    std::unique_ptr<QTemporaryDir> directory;
};

} // namespace

class Lsystem::SourceBuilder : public core::LsystemBuildNotifications {
public:
    using Builder = core::LsystemBuilder<LsysRule>;

    SourceBuilder(const PreparedSource& prepared, LsysContext& context, const std::string& filename,
                  std::unique_ptr<QTemporaryDir> library, const core::RuntimeParameterValues& overrides)
        : document(prepared.document), context(context), filename(filename),
          source(prepared.source), buildPlan(prepared.plan),
          compiled(std::make_shared<CompiledModel>(std::move(library)))
    {
        if (compiled->hasRuntimeParameters())
            parameterLeases = std::make_shared<detail::RuntimeParameterLeaseState>();
        if (!overrides.empty()) compiled->setRuntimeParameters(overrides);
    }

    std::shared_ptr<CompiledModel> parameterModel() const {
        return parameterLeases ? compiled : nullptr;
    }
    detail::RuntimeParameterLease parameterLease() const {
        return detail::RuntimeParameterLease(parameterLeases);
    }
    void publishParameterLeases() {
        if (parameterLeases) {
            const std::lock_guard lock(parameterLeases->mutex);
            parameterLeases->published = true;
        }
    }

    void prepare(const core::syntax::SyntaxTree&, core::LsystemBuildPlan& plan)
    {
        plan = buildPlan;
    }

    int evaluateScale(const core::syntax::ModuleNode& line)
    {
        const auto index = source.index(line);
        return line.metadata.scale
            ? compiled->directiveInteger(scaleSymbol(index), line.source.line, "scale")
            : core::ModuleClass::DEFAULT_SCALE;
    }

    auto& moduleDeclarations() { return modules; }

    [[noreturn]] void missingBase(const std::string& name, std::size_t)
    {
        throw std::invalid_argument("Undefined base class '" + name + "'");
    }

    core::ModuleClassList resolveFilter(const core::syntax::FilterNode& node) const
    {
        return core::resolveFilterClasses(source.filters.at(source.index(node)), [&](auto span) {
            return bindings->getClass(std::string(span.text(document.source)));
        });
    }

    ModuleFactory moduleFactory() const {
        std::unordered_map<const core::ModuleClass*, CompiledModel::ExternalFactory> factories;
        for (const auto& [name, index] : source.typedModuleIndices)
            factories.emplace(bindings->getClass(name).get(), compiled->moduleFactory(index));
        return [compiled = compiled, bindings = bindings, factories = std::move(factories),
                lease = parameterLease()]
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
        return compiled->directiveInteger<std::size_t>(numericSymbol(source.index(node)), node.expression.line,
                                                       core::syntax::numericDirectiveName(node.setting));
    }

    std::size_t evaluateGroup(const core::syntax::GroupNode& node)
    {
        const auto line = node.expression.line;
        const auto group = compiled->directiveInteger(groupSymbol(source.index(node)), line, "group");
        if (group < 0)
            throw std::runtime_error("line " + std::to_string(line) + ": Invalid value for group : " + std::to_string(group));
        return static_cast<std::size_t>(group);
    }

    LsysRule prepareRule(const core::syntax::RuleNode& node, std::size_t id, std::size_t group, char prefix)
    {
        const auto index = source.index(node);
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
        native.parameterLease_ = parameterLease();
        if (rule.staticProduction) native.setStaticProduction(execute({}, nullptr).value().takeString());
        return native;
    }

    void publish() {
        decltype(context.hooks_) hooks;
        for (std::size_t index = 0; index < hooks.size(); ++index) {
            const auto hook = compiled->hook(hookNames[index]);
            if (!hook) continue;
            hooks[index] = [compiled = compiled, bindings = bindings, hook, index, filename = filename,
                            lease = parameterLease()]
                (LsysContext& active, const core::AxialTree& source, core::AxialTree* editable,
                 const LsysContext::SceneProvider& scene) -> core::HookResult {
                HookState event{active, source, editable, scene, {{}, {}, *bindings, nullptr, compiled}, {}, {}, {}};
                const auto status = hook(&event, active.getIterationNb(), &hookAccess);
                if (event.production.error) std::rethrow_exception(event.production.error);
                if (status < 0)
                    throw std::runtime_error(filename + ": exception in C++ " + hookNames[index]);
                if (event.snapshot && !*event.snapshot) event.snapshot.reset();
                return {{std::move(event.replacement), std::move(event.snapshot)},
                        std::move(event.production.modules).takeString()};
            };
        }
        modules.publish(context);
        context.hooks_ = std::move(hooks);
    }

private:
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
                        [compiled = compiled, predicate, location, structured = condition.structured,
                         lease = parameterLease()](const MatchValue& value) {
                            // A detached PatternArgument may share this predicate
                            // without copying its owning rule. Guard such calls
                            // against a host parameter write; whole-rule copies
                            // additionally pin the source snapshot.
                            const detail::RuntimeParameterLease readLease(lease);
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
    const SourceModel& source;
    const core::LsystemBuildPlan& buildPlan;
    std::shared_ptr<CompiledModel> compiled;
    std::shared_ptr<detail::RuntimeParameterLeaseState> parameterLeases;
    std::shared_ptr<ModuleBindings> bindings = std::make_shared<ModuleBindings>();
    core::StagedModuleDeclarations modules{*bindings};
};

std::unique_ptr<Lsystem> Lsystem::loadModelSource(std::string source, const std::string& filename)
{
    auto system = std::make_unique<Lsystem>();
    system->reloadModel(std::move(source), filename);
    return system;
}

void Lsystem::reloadModel(std::string source, const std::string& filename)
{
    Compilation job(std::move(source), filename);
    job.compile(false);
    job.install(*this, false);
}

ParamModule Lsystem::makeBackendModule(const std::string& name, const std::vector<ParameterValue>& values) const {
    if (moduleFactory_) return moduleFactory_(name, values);
    return dynamicModule(resolveModuleClass(name), values);
}

struct Compilation::State {
    enum class Phase { Pending, Compiling, Ready };
    const std::thread::id owner = std::this_thread::get_id();
    std::atomic<Phase> phase{Phase::Pending};
    std::atomic<bool> cancelled{false};
    std::string source, filename, label;
    detail::ModuleNames names;
    detail::Compiler compiler;
    std::unique_ptr<PreparedSource> prepared;

    void checkCancelled() const {
        if (cancelled) throw std::runtime_error("C++ compilation cancelled");
    }

    void parse(PreparedSource& prepared, std::string input) const {
        auto& document = prepared.document;
        document = LpyParsing::parseDocument(std::move(input));
        checkCancelled();
        prepared.source = detail::lowerModel(document.source, document.layout, document.tree,
                                             prepared.plan, names);
        checkCancelled();
    }

    bool reusable() const {
        return !cancelled && phase == Phase::Ready;
    }
};

Compilation::Compilation(std::string source, std::string filename) : state_(std::make_unique<State>())
{
    state_->source = std::move(source);
    state_->filename = std::move(filename);
    state_->label = state_->filename.empty() ? "<string>" : state_->filename;
    core::render::initializeModuleClasses();
    const auto& table = core::ModuleClassTable::get();
    for (const auto& name : table.getNames()) {
        if (const auto type = table.find(name)) {
            state_->names.kinds.emplace(name, type->kind());
            state_->names.longest = std::max(state_->names.longest, name.size());
        }
    }
}

Compilation::~Compilation() = default;

void Compilation::compile() { compile(true); }

void Compilation::compile(bool trackDependencies)
{
    auto& job = *state_;
    auto expected = State::Phase::Pending;
    if (!job.phase.compare_exchange_strong(expected, State::Phase::Compiling))
        throw std::runtime_error("C++ compilation already started");
    job.checkCancelled();
    auto input = job.source;
    core::syntax::takeModelLanguage(input, job.filename, Lsystem::modelLanguage);
    try {
        auto prepared = std::make_unique<PreparedSource>();
        job.parse(*prepared, std::move(input));
        prepared->directory = job.compiler.compile(prepared->source, job.label, job.cancelled, trackDependencies);
        job.checkCancelled();
        job.prepared = std::move(prepared);
        job.phase = State::Phase::Ready;
    } catch (const core::syntax::ParseError& error) {
        throw std::runtime_error(job.label + ": line " + std::to_string(error.line) + ": " + error.what());
    } catch (const std::exception& error) {
        throw std::runtime_error(job.label + ": " + error.what());
    }
}

void Compilation::cancel() noexcept { state_->cancelled = true; }

bool Compilation::canTrackDependencies() const
{
    return state_->reusable() && state_->compiler.canTrackDependencies();
}

bool Compilation::isCurrent() const
{
    return canTrackDependencies() && isCurrent(Compilation(state_->source, state_->filename));
}

bool Compilation::isCurrent(const Compilation& candidate) const
{
    const auto& next = *candidate.state_;
    if (!canTrackDependencies() || next.cancelled || next.source != state_->source ||
        next.filename != state_->filename) return false;
    // A previous load may have registered new classes, including this model's
    // own declarations. Replay name resolution only when the snapshot differs.
    if (next.names.kinds != state_->names.kinds) {
        try {
            auto input = next.source;
            core::syntax::takeModelLanguage(input, next.filename, Lsystem::modelLanguage);
            PreparedSource parsed;
            next.parse(parsed, std::move(input));
            if (parsed.source.resolution != state_->prepared->source.resolution) return false;
        } catch (const std::exception&) {
            return false;
        }
    }
    return state_->compiler.isCurrent(next.compiler, *state_->prepared->directory, next.cancelled);
}

std::unique_ptr<Lsystem> Compilation::load()
{
    return load({});
}

std::unique_ptr<Lsystem> Compilation::load(const core::RuntimeParameterValues& overrides)
{
    if (std::this_thread::get_id() != state_->owner)
        throw std::runtime_error("Load the C++ model on the constructing thread");
    auto system = std::make_unique<Lsystem>();
    install(*system, true, overrides);
    return system;
}

void Compilation::install(Lsystem& system, bool keepLibrary, const core::RuntimeParameterValues& overrides)
{
    auto& job = *state_;
    job.checkCancelled();
    if (job.phase != State::Phase::Ready) throw std::runtime_error("No prepared C++ model available");
    const auto& prepared = job.prepared;
    try {
        auto library = keepLibrary ? CompiledModel::copyLibrary(*prepared->directory) : std::move(prepared->directory);
        job.checkCancelled();
        Lsystem::SourceBuilder backend(*prepared, system.context_, job.label, std::move(library), overrides);
        system.reloadPreparedModel(job.filename, [&](core::Lsystem& loaded) {
            Lsystem::SourceBuilder::Builder(loaded).buildStaged(prepared->document.tree, backend);
        }, [&] {
            auto factory = backend.moduleFactory();
            backend.publish();
            system.clearDebugger();
            system.moduleFactory_ = std::move(factory);
            system.runtimeParameterModel_ = backend.parameterModel();
            system.runtimeParameterLease_ = backend.parameterLease();
            backend.publishParameterLeases();
        });
    } catch (const std::exception& error) {
        throw std::runtime_error(job.label + ": " + error.what());
    }
}

} // namespace lpy::cpp
