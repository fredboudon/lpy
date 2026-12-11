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
#include <fstream>
#include <limits>
#include <sstream>

namespace lpy::python {
using namespace boost::python;
namespace syntax = lpy::core::syntax;

namespace {

inline bool
has_keyword_pattern(std::string::const_iterator& pos,
	                std::string::const_iterator beg,
	                std::string::const_iterator end,
			        std::string_view pattern){
  if (beg == end) return false;
  const std::string_view source(&*beg, std::distance(beg, end));
  const auto match = syntax::matchKeyword(source, std::distance(beg, pos), pattern);
  pos += match.size();
  return !match.empty();
}

/*---------------------------------------------------------------------------*/

inline
void ToEndline(std::string::const_iterator& _it, std::string::const_iterator _end,int& lineno){
	while( _it!=_end && (*_it)!='\n') ++_it;
    if(_it!=_end && (*_it)=='\n') { ++lineno; ++_it; }
}

#define toendline(a,b) ToEndline(a,b,lineno)

/*---------------------------------------------------------------------------*/

inline
bool notOnlySpace(std::string::const_iterator beg, std::string::const_iterator end){
	while( beg!=end)
        if ( (*beg)!=' ' && (*beg)!='\t'&& (*beg)!='\n') return true;
        else ++beg;
	return false;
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
  for(std::string::iterator _itEr = _lcode_.begin(); _itEr != _lcode_.end(); ++_itEr)
    if (*_itEr == WindowSpecificEndline) _lcode_.erase(_itEr);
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
        : system(system), context(system.__context), rules(rules), filename(filename), pycode(pycode), generator(rules, layout) {}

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
        context.compile(code);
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
  const auto filename = getShortFilename();
//  printf("A\n");
  int lineno = 1;
  std::string _nrules;
  {
      std::string::const_iterator lbeg = _rules.begin();
      for(std::string::const_iterator _it = lbeg; _it != _rules.end(); ++_it){
        if (*_it == '%'){
            std::string::const_iterator _it2 = _it;
            if(has_keyword_pattern(_it,_rules.begin(),_rules.end(),"\%pastefile") ) {
                _nrules.append(lbeg, _it2);
                _it++;
                std::string::const_iterator begname = _it;
                toendline(_it,_rules.end());
                if(begname != _rules.end()) {
                    if (notOnlySpace(begname,_it)){
                      std::string modulename = LpyParsing::trim(std::string(begname,_it));
                      std::ifstream subfile(modulename.c_str());
                      std::stringstream buffer;
                      buffer << subfile.rdbuf();
                      subfile.close();
                      _nrules += buffer.str();
                    }
                    else LsysParserSyntaxError("invalid file to paste");
                }
                else LsysParserSyntaxError("invalid file to paste");
                lbeg = _it;
            }
			else if(has_keyword_pattern(_it,_rules.begin(),_rules.end(),"\%pastemodule") ) {
                _nrules.append(lbeg, _it2);
                _it++;
                std::string::const_iterator begname = _it;
                toendline(_it,_rules.end());
                if(begname != _rules.end()) {
                    if (notOnlySpace(begname,_it)){
                      std::string modulename = LpyParsing::trim(std::string(begname,_it));
					  boost::python::object lpymodulefinder = boost::python::import("openalea.lpy").attr("determine_lpymodule_path");
					  modulename = boost::python::call<std::string>(lpymodulefinder.ptr(), boost::python::object(modulename));
                      std::ifstream subfile(modulename.c_str());
                      std::stringstream buffer;
                      buffer << subfile.rdbuf();
                      subfile.close();
                      _nrules += buffer.str();
                    }
                    else LsysParserSyntaxError("invalid file to paste");
                }
                else LsysParserSyntaxError("invalid file to paste");
                lbeg = _it;
            }
        }
      }
      _nrules.append(lbeg, _rules.end());
  }


#ifndef _WIN32
  std::string _rules_ = _nrules;
  for(std::string::iterator _itEr = _rules_.begin(); _itEr != _rules_.end(); ++_itEr)
    if (*_itEr == WindowSpecificEndline) _rules_.erase(_itEr);
  const std::string& rules = _rules_;
#else
  const std::string& rules = _nrules;
#endif

  ContextMaintainer m(&__context);

  const auto lpyversion = LpyParsing::getFormatVersion(rules);
  if (!LpyParsing::isSupportedFormat(lpyversion)) {
      std::ostringstream error;
      error << "Not supported lpy format : " << lpyversion << ". Supported = " << LpyParsing::LPY_FORMAT_VERSION << '.';
      LsysError(error.str(), filename, 0);
      return false;
  }

  // Initialisation configures the context before syntax such as variadic module arguments is read.
  __context.__initialiseFrom(rules);
  if (len(parameters) > 0) __context.updateNamespace(parameters);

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
  return true;
}

} // namespace lpy::python
