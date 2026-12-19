// SPDX-License-Identifier: GPL-2.0-or-later
#include "source_generator.h"
#include "../model_source.h"
#include "../../core/parsing/lexical.h"

#include <iomanip>
#include <ostream>
#include <sstream>

namespace lpy::cpp::detail {
namespace {

std::string quoteSourceLabel(std::string_view label)
{
    std::ostringstream quoted;
    quoted << '"' << std::oct << std::setfill('0');
    for (unsigned char character : label) {
        if (character == '"' || character == '\\') quoted << '\\' << character;
        else if (character < ' ' || character == 127)
            quoted << '\\' << std::setw(3) << static_cast<unsigned int>(character);
        else quoted << character;
    }
    quoted << '"';
    return quoted.str();
}

void writeBlock(std::ostream& output, const SourceBlock& block, std::string_view quotedLabel)
{
    output << "#line " << block.firstLine << ' ' << quotedLabel << '\n' << block.code;
    if (block.code.empty() || block.code.back() != '\n') output << '\n';
    output << "#line 1 \"lpy-generated.cpp\"\n";
}

void writeIntegerDirective(std::ostream& output, const std::string& symbol, const SourceBlock& expression,
                           std::string_view quotedLabel, const char* type = "int")
{
    output << "LPY_EXPORT int " << symbol << '(' << type << "* lpy_result) noexcept {\n"
           << "    try { *lpy_result = lpy_directive_integer<" << type << ">(\n";
    writeBlock(output, expression, quotedLabel);
    output << "); return 0; } catch (...) { return -1; }\n}\n";
}

void writeTypedModules(std::ostream& output, const SourceModel& model, std::string_view quotedLabel)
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
        writeBlock(output, {signature.line, declaration.str()}, quotedLabel);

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

} // namespace

void writeSource(std::ostream& output, const SourceModel& model, std::string_view sourceLabel)
{
    const auto quotedLabel = quoteSourceLabel(sourceLabel);
    // Only scalar views and opaque handles cross the shared-library boundary.
    output << R"cpp(#include <lpy/model/model.h>
#include <lpy/model/detail/hook_dispatch.h>

#ifdef _WIN32
#define LPY_EXPORT extern "C" __declspec(dllexport)
#else
#define LPY_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace lpy::cpp { using namespace lpy::model::detail; }
using namespace lpy::cpp;

LPY_EXPORT const void* lpy_runtime_parameter_read(const void* previous, RuntimeParameterView* view) noexcept {
    return readRuntimeParameter(previous, view);
}

LPY_EXPORT RuntimeParameterStatus lpy_runtime_parameters_write(const RuntimeParameterUpdate* updates,
                                                               std::size_t count, std::size_t* failed) noexcept {
    return writeRuntimeParameters(updates, count, failed);
}
)cpp";
    output << "namespace lpy::cpp { namespace {\n";
    for (std::size_t index = 0; index < model.typedModules.size(); ++index) {
        const auto factory = detail::typedModuleSymbol(index);
        output << "template<class... Args> LpyModule " << factory << "(std::string, Args&&...);\n"
               << "template<class... Args> void " << factory << "_emit(Producer&, std::string_view, Args&&...);\n"
               << "template<class Module> LpyModule " << factory << "_packed(Module module);\n";
    }
    output << "} }\n";
    for (const auto& block : model.declarations) writeBlock(output, block, quotedLabel);
    for (const char* name : hookNames) {
        const std::string_view hookName(name);
        const auto dispatch = hookName == "StartInterpretation" || hookName == "EndInterpretation"
            ? "invokeHook<true>" : "invokeHook";
        output << "namespace { template<class... Args> NoHook " << name << "(const Args&...) { return {}; } }\n"
               << "LPY_EXPORT int lpy_hook_" << name
               << "(void* context, std::size_t iteration, const HookAccess* access) noexcept {\n"
               << "    auto withEvent = [](auto& value) { return " << name << "(value); };\n"
               << "    auto withScene = [](auto& value, auto scene) { return ";
        if (hookName == "EndEach" || hookName == "End")
            output << name << "(value, scene)";
        else
            output << "NoHook{}";
        output << "; };\n"
               << "    auto withoutEvent = [] { return " << name << "(); };\n"
               << "    try {\n"
               << "        if (!context) return " << dispatch << "(nullptr, withScene, withEvent, withoutEvent);\n"
               << "        DerivationEvent event{iteration, access->tree.size(context), {context, access->tree}, context, *access};\n"
               << "        return " << dispatch << "(&event, withScene, withEvent, withoutEvent);\n"
               << "    } catch (...) { return -1; }\n}\n";
    }
    output << "namespace lpy::cpp { namespace {\n";
    writeTypedModules(output, model, quotedLabel);
    output << "} }\n";
    output << "namespace lpy::cpp {\n"
           << "LPY_EXPORT int lpy_axiom(void* output, Emit emit, BindKeywords bindKeywords) noexcept {\n"
           << "    QueryScope activeQuery(output, nullptr, bindKeywords);\n"
           << "    Producer produce{output, emit};\n"
           << "    try {\n        const auto axiom =\n";
    writeBlock(output, *model.axiom, quotedLabel);
    output << "        ;\n        for (const auto& module : axiom) produce(module);\n"
           << "        return 0;\n    } catch (...) { return -1; }\n}\n";
    for (std::size_t index = 0; index < model.fixedValues.size(); ++index) {
        output << "LPY_EXPORT int " << fixedValueSymbol(index) << "(void* output, EmitScalar emit) noexcept {\n"
               << "    try {\n        const LpyScalar value(\n";
        writeBlock(output, model.fixedValues[index], quotedLabel);
        output << "        );\n        emit(output, value.view());\n"
               << "        return 0;\n    } catch (...) { return -1; }\n}\n";
    }
    for (std::size_t index = 0; index < model.moduleLines.size(); ++index) {
        const auto& line = *model.moduleLines[index];
        if (!line.metadata.scale) continue;
        writeIntegerDirective(output, scaleSymbol(index), {line.source.line, *line.metadata.scale}, quotedLabel);
    }
    for (std::size_t index = 0; index < model.groups.size(); ++index)
        writeIntegerDirective(output, groupSymbol(index), model.groups[index], quotedLabel);
    for (std::size_t index = 0; index < model.numericDirectives.size(); ++index)
        writeIntegerDirective(output, numericSymbol(index), model.numericDirectives[index], quotedLabel, "std::size_t");
    for (std::size_t index = 0; index < model.constraints.size(); ++index) {
        const auto& constraint = model.constraints[index];
        output << "LPY_EXPORT int " << constraintSymbol(index) << "(const CaptureView* argument) noexcept {\n"
               << "    try {\n        return [](" << (constraint.structured ? "LpyCapture " : "LpyScalar ")
               << PatternVariable(constraint.variable).varname() << ") { return static_cast<bool>((\n";
        writeBlock(output, constraint.expression, quotedLabel);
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
        writeBlock(output, rule.body, quotedLabel);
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

} // namespace lpy::cpp::detail
