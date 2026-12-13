/* ---------------------------------------------------------------------------
 #
 #       L-Py: L-systems in Python
 #
 #       Copyright 2003-2008 UMR Cirad/Inria/Inra Dap - Virtual Plant Team
 #
 #       File author(s): F. Boudon (frederic.boudon@cirad.fr)
 #
 # ---------------------------------------------------------------------------
 #
 #                      GNU General Public Licence
 #
 #       This program is free software; you can redistribute it and/or
 #       modify it under the terms of the GNU General Public License as
 #       published by the Free Software Foundation; either version 2 of
 #       the License, or (at your option) any later version.
 #
 #       This program is distributed in the hope that it will be useful,
 #       but WITHOUT ANY WARRANTY; without even the implied warranty of
 #       MERCHANTABILITY or FITNESS For A PARTICULAR PURPOSE. See the
 #       GNU General Public License for more details.
 #
 #       You should have received a copy of the GNU General Public
 #       License along with this program; see the file COPYING. If not,
 #       write to the Free Software Foundation, Inc., 59
 #       Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 #
 # ---------------------------------------------------------------------------
 */

#include "lsystem.h"
#include "lpy_parser.h"
#include "codegen/source_generator.h"
#include "../core/lsystembuilder.h"
#include "../core/sourcemoduledeclarations.h"
#include "../core/parsing/lexical.h"
#include <frameobject.h>
#include <filesystem>
#include <limits>
#include <sstream>

namespace lpy::python {
using namespace boost::python;
namespace syntax = lpy::core::syntax;

namespace {

using SourceIterator = std::string::const_iterator;

struct SourceLocation {
    std::string filename;
    int line;
};

struct ExpandedSource {
    std::string text;
    std::vector<SourceLocation> origins;
    bool hasIncludes = false;

    void append(SourceIterator begin, SourceIterator end, const std::string& filename, int line)
    {
        bool startsLine = text.empty() || text.back() == '\n';
        for (auto it = begin; it != end; ++it) {
            if (startsLine) origins.push_back({filename, line});
            startsLine = *it == '\n';
            if (startsLine) ++line;
        }
        text.append(begin, end);
    }

    const SourceLocation* origin(int line) const
    {
        if (line >= 1 && static_cast<size_t>(line) <= origins.size())
            return &origins[line - 1];
        return nullptr;
    }
};

void remapIncludedSourceError(const ExpandedSource& source, const std::string& filename,
                              const std::string& compiledFilename, bool parserError)
{
    if (!PyErr_Occurred() || source.origins.empty()) return;

    PyObject* type;
    PyObject* value;
    PyObject* trace;
    PyErr_Fetch(&type, &value, &trace);
    PyErr_NormalizeException(&type, &value, &trace);

    const auto belongsToSource = [&](const std::string& reported) {
        return reported == compiledFilename ||
               (parserError && (reported == filename || reported == "<string>" ||
                                reported == std::filesystem::u8path(filename).filename().u8string()));
    };

    try {
        object exception(handle<>(borrowed(value)));
        const bool syntaxError = PyErr_GivenExceptionMatches(type, PyExc_SyntaxError);
        if (syntaxError || (PyErr_GivenExceptionMatches(type, PyExc_ValueError) &&
                            PyObject_HasAttrString(value, "filename") &&
                            PyObject_HasAttrString(value, "lineno"))) {
            const object errorFile = exception.attr("filename");
            const object errorLine = exception.attr("lineno");
            if (!errorFile.is_none() && !errorLine.is_none()) {
                const std::string reported = extract<std::string>(errorFile);
                const int line = extract<int>(errorLine);
                const auto* original = belongsToSource(reported) ? source.origin(line) : nullptr;
                if (original) {
                    exception.attr("filename") = original->filename;
                    exception.attr("lineno") = original->line;
                    if (syntaxError && PyObject_HasAttrString(value, "end_lineno")) {
                        const object endLine = exception.attr("end_lineno");
                        if (!endLine.is_none()) {
                            const auto* end = source.origin(extract<int>(endLine));
                            if (end && end->filename == original->filename)
                                exception.attr("end_lineno") = end->line;
                        }
                    }
                    if (!syntaxError || PyObject_HasAttrString(value, "msg")) {
                        const std::string text = extract<std::string>(exception.attr("args")[0]);
                        const auto prefix = reported + ':' + std::to_string(line) + ':';
                        if (text.compare(0, prefix.size(), prefix) == 0) {
                            const auto message = original->filename + ':' + std::to_string(original->line) + ':' +
                                                 text.substr(prefix.size());
                            if (syntaxError) exception.attr("msg") = message;
                            else exception.attr("args") = boost::python::make_tuple(message);
                        }
                    }
                }
            }
        }

        if (trace) {
            std::vector<object> frames;
            object current(handle<>(borrowed(trace)));
            for (; !current.is_none(); current = current.attr("tb_next"))
                frames.push_back(current);
            object remapped;
            const object tracebackType = boost::python::import("types").attr("TracebackType");
            for (auto i = frames.rbegin(); i != frames.rend(); ++i) {
                object frame = i->attr("tb_frame");
                const object code = frame.attr("f_code");
                int line = extract<int>(i->attr("tb_lineno"));
                int instruction = extract<int>(i->attr("tb_lasti"));
                const std::string reported = extract<std::string>(code.attr("co_filename"));
                const auto* original = belongsToSource(reported) ? source.origin(line) : nullptr;
                if (original && (original->filename != reported || original->line != line)) {
                    const std::string name = extract<std::string>(code.attr("co_name"));
                    handle<> location(reinterpret_cast<PyObject*>(PyCode_NewEmpty(
                        original->filename.c_str(), name.c_str(), original->line)));
                    const object globals = frame.attr("f_globals");
                    frame = object(handle<>(reinterpret_cast<PyObject*>(
                        PyFrame_New(PyThreadState_Get(), reinterpret_cast<PyCodeObject*>(location.get()), globals.ptr(), nullptr))));
                    line = original->line;
                    instruction = -1;
                }
                remapped = tracebackType(remapped, frame, instruction, line);
            }
            Py_DECREF(trace);
            trace = incref(remapped.ptr());
        }
    }
    catch (const error_already_set&) {
        // A diagnostic must not replace the original failure.
        PyErr_Clear();
    }

    PyErr_Restore(type, value, trace);
}

ExpandedSource expandPastedSources(const std::string& source, const std::string& filename)
{
    ExpandedSource expanded;
    const auto parent = filename.empty() ? "<string>" : filename;
    std::size_t copied = 0;
    int line = 1, copiedLine = 1;
    for (std::size_t pos = 0; pos < source.size();) {
        const auto end = syntax::lineEnd(source, pos);
        const auto next = end < source.size() ? end + 1 : end;
        const auto start = syntax::skipHorizontalSpace(source, pos, end);
        const auto file = syntax::matchKeyword(source, start, "%pastefile");
        const auto module = syntax::matchKeyword(source, start, "%pastemodule");
        if (!file.empty() || !module.empty()) {
            expanded.hasIncludes = true;
            expanded.append(source.begin() + copied, source.begin() + pos, parent, copiedLine);
            const auto arg = start + file.size() + module.size();
            std::string path(syntax::trim(std::string_view(source).substr(arg, end - arg)));
            if (path.empty()) LsysSyntaxError("invalid file to paste", parent, line);
            if (!module.empty()) {
                const object findPath = boost::python::import("openalea.lpy").attr("determine_lpymodule_path");
                path = boost::python::call<std::string>(findPath.ptr(), path);
            }
            path = std::filesystem::absolute(std::filesystem::u8path(path)).u8string();
            std::string included;
            try { included = syntax::readSourceFile(path); }
            catch (const std::runtime_error&) {
                LsysSyntaxError("Cannot read included file '" + path + "'.", parent, line);
            }
            if (next != end && (included.empty() || included.back() != '\n')) included += '\n';
            expanded.append(included.begin(), included.end(), path, 1);
            copied = next;
            copiedLine = line + 1;
        }
        pos = next;
        ++line;
    }
    if (expanded.hasIncludes) expanded.append(source.begin() + copied, source.end(), parent, copiedLine);
    else expanded.text = source;
    return expanded;
}

} // namespace

#define LsysParserSyntaxError(msg) LsysSyntaxError(msg,filename,lineno)
#define LsysParserWarning(msg) LsysWarning(msg,filename,lineno)

#define WindowSpecificEndline 13

size_t LsysContext::initialiseFrom(const std::string& _lcode)
{
	ContextMaintainer c(this);
#ifndef _WIN32
  std::string _lcode_ = _lcode;
  _lcode_.erase(std::remove(_lcode_.begin(), _lcode_.end(), WindowSpecificEndline), _lcode_.end());
  const std::string& lcode = _lcode_;
#else
  const std::string& lcode = _lcode;
#endif
  return __initialiseFrom(lcode);
}


class Lsystem::SourceBuilder : public core::LsystemBuildNotifications {
public:
    using Builder = core::LsystemBuilder<LsysRule>;

    SourceBuilder(Lsystem& system, const std::string& rules, std::string_view layout,
                  const std::string& filename, std::string* pycode)
        : system(system), context(*system.__context), rules(rules), filename(filename), pycode(pycode), generator(rules, layout) {}

    void lower(const syntax::InitialisationNode&) {}

    void lower(const syntax::HostCodeNode& host) { generator.appendHost(host.source, host.trivia); }

    int evaluateScale(const syntax::ModuleNode& module)
    {
        const auto& scale = module.metadata.scale;
        return scale ? extract<int>(context.evaluate(*scale))() : core::ModuleClass::DEFAULT_SCALE;
    }

    auto& moduleDeclarations() { return modules; }

    void missingBase(const std::string& name, std::size_t line)
    {
        LsysError("Undefined base class '" + name + "'.", "", line);
    }

    void modulesAdded(const syntax::ModuleNode& module) { generator.appendModules(module); }

    core::ModuleClassList resolveFilter(const syntax::FilterNode& filter)
    {
        return resolveFilterModules(std::string(filter.modules.text(rules)));
    }

    void filterResolved(const syntax::FilterNode& filter) { generator.appendComment(filter.source); }

    std::size_t evaluateGroup(const syntax::GroupNode& declaration)
    {
        const auto group = context.readInt(std::string(declaration.expression.text(rules)));
        if (group < 0)
            LsysError("Invalid value for group : " + std::to_string(group) + '.', filename, declaration.source.line);
        generator.appendComment(declaration.source);
        return static_cast<std::size_t>(group);
    }

    void lower(const syntax::EndGroupNode& node) { generator.appendComment(node.source); }

    void lower(const syntax::SectionNode& section)
    {
        if (!section.hasColon) LsysWarning("Colon missing.", filename, section.source.line);
        generator.appendComment(section.source);
    }

    std::optional<std::size_t> evaluateNumeric(const syntax::NumericDirectiveNode& numeric)
    {
        const auto target = std::find_if(std::begin(numericTargets), std::end(numericTargets),
            [&](const NumericTarget& target) { return target.setting == numeric.setting; });
        if (target == std::end(numericTargets)) throw std::logic_error("Unknown Python numeric directive");
        target->line = numeric.source.line;
        generator.appendExpression(target->variable + " = " + std::string(numeric.expression.text(rules)), numeric.source);
        // Python evaluates these assignments as part of the full host program.
        return std::nullopt;
    }

    LsysRule prepareRule(const syntax::RuleNode& node, std::size_t id, std::size_t group, char prefix)
    {
        for (const auto offset : node.unindentedBlankLines)
            LsysWarning("IndentationWarning: missing indent.", filename, node.source.line + offset);
        return system.prepareRule(rules, node.source.line, id, group, prefix, &node);
    }

    void ruleAdded(const syntax::RuleNode& node, LsysRule& rule)
    {
        generator.appendRule(node, rule);
    }

    void lower(const syntax::DirectiveNode& directive)
    {
        const auto lineno = directive.source.line;
        const auto argument = directive.argument.text(rules);
        switch (directive.kind) {
        case syntax::Directive::Axiom: {
            if (!directive.hasColon) LsysParserSyntaxError("Cannot find ':' after Axiom");
            generator.appendAxiom(directive);
            axiomLine = lineno;
            axiomIsFunction = directive.block;
            break;
        }
        case syntax::Directive::EndLsystem:
            generator.appendComment(directive.source);
            break;
        case syntax::Directive::Undeclare: {
            auto begin = rules.cbegin() + directive.argument.begin;
            const auto names = LpyParsing::parse_modlist(begin, rules.cbegin() + directive.argument.end, false);
            for (const auto& name : names) {
                auto module = core::ModuleClassTable::get().find(name);
                if (!module) LsysError("Cannot undeclare a not declared module", filename, lineno);
                context.undeclare(module);
            }
            generator.appendComment(directive.source);
            break;
        }
        case syntax::Directive::LpyImport: {
            const auto path = syntax::trim(argument);
            if (path.empty()) LsysParserSyntaxError("invalid module to import");
            system.importSubLsystem(std::string(path) + ".lpy");
            generator.appendComment(directive.source);
            break;
        }
        case syntax::Directive::None:
            LsysParserWarning("a python function is declared inside production section. Switching to python mode.");
            generator.appendHost(directive.source);
            break;
        default:
            LsysParserSyntaxError("Unsupported LPy directive");
        }
    }

    void compile()
    {
        const auto code = generator.finish();
        if (pycode) *pycode = code;
        context.compileSource(code, filename);
        system.__importPyFunctions();
    }

    std::optional<core::AxialTree> readAxiom()
    {
        if (!context.hasObject(LsysContext::AxiomVariable)) return std::nullopt;
        if (axiomIsFunction) {
            context.func(LsysContext::AxiomVariable);
            auto axiom = context.get_nproduction();
            context.reset_nproduction();
            return axiom;
        }
        try {
            return axialTreeFromList(extract<boost::python::list>(context.getObject(LsysContext::AxiomVariable))());
        } catch (const error_already_set&) {
            PyErr_Clear();
            LsysError("Axiom has an invalid value.", filename, axiomLine);
        }
        return std::nullopt;
    }

    void finish(Builder& builder)
    {
        for (const auto& target : numericTargets) {
            if (!context.hasObject(target.variable)) continue;
            const auto object = context.getObject(target.variable);
            int value = -1;
            try {
                value = extract<int>(object)();
            } catch (const error_already_set&) {
                PyErr_Clear();
                const auto real = extract<float>(object);
                if (real.check()) {
                    const double number = real();
                    if (number >= 0 && number <= std::numeric_limits<int>::max()) {
                        value = static_cast<int>(number);
                        LsysWarning(std::string("Floating point value is given for ") + target.description + ". Rounding.",
                                    filename, target.line);
                    }
                }
            }
            if (value < 0) LsysError(std::string(target.description) + " has an invalid value.", filename, target.line);
            builder.setNumericSetting(target.setting, static_cast<std::size_t>(value));
        }
        context.check_init_functions();
        if (context.axiomDecompositionEnabled()) builder.setAxiom(system.decomposeWorkingTree(system.getAxiom()));
    }

private:
    Lsystem& system;
    LocalContext& context;
    core::ActiveModuleDeclarations modules{context};
    const std::string& rules;
    const std::string& filename;
    std::string* pycode;
    PythonSourceGenerator generator;
    std::size_t axiomLine = 0;
    bool axiomIsFunction = false;
    struct NumericTarget {
        syntax::NumericSetting setting;
        const std::string& variable;
        const char* description;
        std::size_t line = 0;
    };
    NumericTarget numericTargets[3] = {
        {syntax::NumericSetting::DerivationLength, LsysContext::DerivationLengthVariable, "Derivation Length"},
        {syntax::NumericSetting::DecompositionDepth, LsysContext::DecompositionMaxDepthVariable, "Decomposition maximum length"},
        {syntax::NumericSetting::InterpretationDepth, LsysContext::HomomorphismMaxDepthVariable, "Homomorphism maximum length"},
    };
};

bool Lsystem::loadSource(const std::string& _rules, std::string* pycode,
                         const boost::python::dict& parameters)
{
  const auto sourceFilename = getFilename();
  auto expanded = expandPastedSources(_rules, sourceFilename);
  const auto filename = expanded.hasIncludes
      ? (sourceFilename.empty() ? "<string>" : sourceFilename) + " [LPy expanded]"
      : sourceFilename;
#ifndef _WIN32
  expanded.text.erase(std::remove(expanded.text.begin(), expanded.text.end(), WindowSpecificEndline),
                      expanded.text.end());
#endif
  const auto& rules = expanded.text;
  ContextMaintainer m(__context.get());
  try {
      const auto lpyversion = LpyParsing::getFormatVersion(rules);
      if (!LpyParsing::isSupportedFormat(lpyversion)) {
          std::ostringstream error;
          error << "Not supported lpy format : " << lpyversion << ". Supported = " << LpyParsing::LPY_FORMAT_VERSION << '.';
          LsysError(error.str(), filename, 0);
          return false;
      }

      // Initialisation configures the context before syntax such as variadic module arguments is read.
      __context->__initialiseFrom(rules, filename);
      if (len(parameters) > 0) __context->updateNamespace(parameters);

      syntax::SourceDocument document;
      try {
          document = python::LpyParsing::parseDocument(
              rules, MatchingEngine::getModuleMatchingMethod() != MatchingEngine::eMSimple);
      } catch (const syntax::ParseError& error) {
          if (error.invalidValue) LsysError(error.what(), filename, error.line);
          else LsysSyntaxError(error.what(), filename, error.line);
          return false;
      }

      SourceBuilder backend(*this, document.source, document.layout, filename, pycode);
      SourceBuilder::Builder(*this).build(document.tree, backend);
  } catch (const error_already_set&) {
      if (expanded.hasIncludes) remapIncludedSourceError(expanded, sourceFilename, filename, true);
      throw;
  }
  if (expanded.hasIncludes) {
      ExpandedSource map;
      map.origins = std::move(expanded.origins);
      __context->__remapSourceError = [map = std::move(map), sourceFilename, filename] {
          remapIncludedSourceError(map, sourceFilename, filename, false);
      };
  }
  return true;
}

} // namespace lpy::python
