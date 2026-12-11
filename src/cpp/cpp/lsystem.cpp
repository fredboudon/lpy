// SPDX-License-Identifier: GPL-2.0-or-later
#include "lsystem.h"
#include "lpy_parser.h"
#include "model_source.h"
#include "compiled_model.h"
#include "../core/keywordarguments.h"
#include "../core/lsystembuilder.h"
#include "../core/parsing/lexical.h"
#include "../core/render/animation.h"
#include "../core/render/plot.h"
#include <plantgl/scenegraph/scene/shape.h>


#include <boost/container/small_vector.hpp>

#include <exception>
#include <sstream>
#include <type_traits>
#include <unordered_map>

namespace lpy::cpp {
namespace {

using detail::SourceBlock;
using detail::SourceModel;
using detail::ObjectValue;
using detail::ObjectView;

using namespace detail;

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
    [](void* event, bool enabled) noexcept { static_cast<HookState*>(event)->context.frameDisplay(enabled); }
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

    void prepare(const core::syntax::SyntaxTree& tree, core::LsystemBuildPlan& plan)
    {
        source = detail::lowerModel(document.source, document.layout, tree, plan);
        compiled = std::make_shared<CompiledModel>(source);
    }

    int evaluateScale(const core::syntax::ModuleNode& line)
    {
        const auto index = source.index(line);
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

    const auto& readFilter(const core::syntax::FilterNode& node) const
    {
        return source.filters.at(source.index(node));
    }

    core::ModuleClassPtr resolveFilterModule(core::syntax::SourceSpan name) const
    {
        return bindings->getClass(std::string(name.text(document.source)));
    }

    void filterResolved(const core::syntax::FilterNode&) {}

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
        if (rule.staticProduction) native.setStaticProduction(execute({}, nullptr).value().takeString());
        return native;
    }

    void ruleAdded(const core::syntax::RuleNode&, LsysRule&) {}

    void finish(Builder&)
    {
        for (auto& [type, staged] : metadata) {
            if (staged.parameters) {
                core::ParameterNameDict names;
                if (type->isPredefined()) {
                    for (std::size_t i = 0; i < staged.parameters->size(); ++i)
                        names.emplace((*staged.parameters)[i], i);
                    if (!staged.attributes) staged.attributes = std::make_shared<core::ModuleClassAttributes>();
                    staged.attributes->scopedParameterNames = std::move(names);
                } else {
                    for (std::size_t i = 0; i < staged.parameters->size(); ++i)
                        names[(*staged.parameters)[i]] = i;
                    parameterNames.emplace_back(staged.type, std::move(names));
                }
            }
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
                 const LsysContext::SceneProvider& scene, bool publishSnapshot) -> LsysContext::SceneUpdate {
                HookState event{active, source, editable, scene, {{}, {}, *bindings, nullptr, compiled}, {}, {}, {}};
                const auto status = hook(&event, active.getIterationNb(), &hookAccess);
                if (event.production.error) std::rethrow_exception(event.production.error);
                if (status < 0)
                    throw std::runtime_error(filename + ": exception in C++ " + hookNames[index]);
                if (event.replacement) return event.replacement;
                if (publishSnapshot && event.snapshot && *event.snapshot) return event.snapshot;
                return std::nullopt;
            };
        }
        context.replaceLoadedDeclarations(declarations, aliases, std::move(attributes));
        for (auto& [type, names] : parameterNames) type->swapParameterNames(names);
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
    std::vector<std::pair<core::ModuleClassPtr, core::ParameterNameDict>> parameterNames;
    std::unordered_map<const core::ModuleClass*, StagedMetadata> metadata;
};

core::AxialTree Lsystem::derive(const core::AxialTree& source, std::size_t iterations) {
    return derive(source, 0, iterations);
}

core::AxialTree Lsystem::derive(const core::AxialTree& source, std::size_t startingIteration,
                                std::size_t iterations) {
    return deriveWithNativeHooks(source, startingIteration, iterations, DerivationRun::Standalone);
}

core::AxialTree Lsystem::deriveWithNativeHooks(const core::AxialTree& source, std::size_t start,
                                              std::size_t iterations, DerivationRun run) {
    return runDerivation(context_, source, start, iterations, false, run,
        [this] { context_.frameDisplay(true); },
        [&](DerivationHook hook, core::AxialTree& tree, bool) {
            if (!context_.hasHook(hook)) return;
            if (hook == DerivationHook::EndEach || hook == DerivationHook::End) {
                const auto input = tree;
                const bool publishSnapshot = hook != DerivationHook::End || !lastComputedScene_.get();
                auto scene = context_.runSceneHook(hook, tree, [&](bool currentTree) {
                    if (currentTree) return sceneInterpretation(tree);
                    return core::render::callbackScene(context_.isFrameDisplayed(), [&] { return sceneInterpretation(input); });
                }, publishSnapshot);
                if (scene) lastComputedScene_.set(std::move(*scene));
            } else context_.runHook(hook, tree);
        },
        [this, iterations](core::AxialTree&, std::size_t index) { context_.frameDisplay(index + 1 == iterations); },
        [](core::AxialTree&, std::size_t) { return true; },
        [this] { return IterationControl{getDirection(), getGroup()}; });
}

core::AxialTree Lsystem::animate(const core::AxialTree& source, double dt, std::size_t start,
                                std::size_t iterations) {
    return core::render::animateFrames(context_, source, dt, start, iterations,
        [this](const core::AxialTree& tree, std::size_t step) {
            return deriveWithNativeHooks(tree, step, 1, DerivationRun::Continuation);
        },
        [this](const core::AxialTree& tree, bool reuseScene) { plot(tree, reuseScene); });
}

void Lsystem::record(const std::string& prefix, const core::AxialTree& source, std::size_t start,
                     std::size_t iterations, const std::string& suffix) {
    core::render::recordFrames(context_, prefix, source, start, iterations, suffix,
        [this](const core::AxialTree& tree, std::size_t step) {
            return deriveWithNativeHooks(tree, step, 1, DerivationRun::Continuation);
        },
        [this](const core::AxialTree& tree, bool reuseScene) { plot(tree, reuseScene); });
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
    backend.publish();
    swapDerivation(loaded);
    clearDebugger();
    moduleFactory_ = std::move(factory);
    lastComputedScene_.clear();
}

} // namespace lpy::cpp
