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
#include "modulevtable.h"
#include "matching.h"
#include "lpy_parser.h"
#include "codegen/source_generator.h"
#include "source_parser.h"
#include "../core/lsystembuilder.h"
#include "../core/parsing/lexical.h"
#include "../core/parsing/pattern.h"
#include <plantgl/tool/util_string.h>
#include <plantgl/python/extract_list.h>
#include <QtCore/QFileInfo>
#include <limits>

#include <fstream>

namespace lpy::python {
using namespace boost::python;
TOOLS_USING_NAMESPACE
PGL_USING_NAMESPACE
namespace syntax = LPY(core::syntax);

/*---------------------------------------------------------------------------*/

#ifdef MULTI_THREADED_LSYSTEM
#define ACQUIRE_RESSOURCE  LsysAcquirer ressource(this); 
#define RELEASE_RESSOURCE  
#else
#define ACQUIRE_RESSOURCE  
#define RELEASE_RESSOURCE
#endif

/*---------------------------------------------------------------------------*/

const std::string LpyParsing::InitialisationBeginTag("###### INITIALISATION ######");
const std::string LpyParsing::VersionTag("# -*- lpy version: %f -*-");

/*---------------------------------------------------------------------------*/

const float LpyParsing::LPY_FORMAT_VERSION = 1.0f;
const float LpyParsing::LPY_DEFAULT_FORMAT_VERSION = 1.0f;
const std::vector<float> LpyParsing::getSupportedFormat() { std::vector<float> res; res.push_back(LPY_FORMAT_VERSION); return res; }

bool LpyParsing::isSupportedFormat(float format) { return ( 1.0f <= format && format <= LPY_FORMAT_VERSION); }

/*---------------------------------------------------------------------------*/

inline bool
has_pattern(std::string::const_iterator& pos,
	        std::string::const_iterator beg,
	        std::string::const_iterator end,
			const std::string& pattern){

  size_t s = pattern.size();
  if ( (std::distance(pos,end) >= s) && 
	  (std::string(pos,pos+s) == pattern) ){
	pos+=s;
	return true;
  }
  else return false;
}

inline bool
has_pattern(const std::string& src,
			std::string::const_iterator& pos,
			const std::string& pattern){
 return has_pattern(pos,src.begin(),src.end(),pattern);
}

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

/*---------------------------------------------------------------------------*/
/*---------------------------------------------------------------------------*/


/*---------------------------------------------------------------------------*/

float LpyParsing::getFormatVersion(const std::string& lcode) {
  std::string::const_iterator it = lcode.begin();
  return getFormatVersion(it,it,lcode.end());
}

float LpyParsing::getFormatVersion(std::string::const_iterator& it, std::string::const_iterator begcode, std::string::const_iterator endcode) {
  // Retrieve of lpy format version
  float lpyversion = LPY_DEFAULT_FORMAT_VERSION;
  size_t p = VersionTag.find("%f");
  std::string::const_iterator _it = it;

  if (has_pattern(_it,begcode,endcode,std::string(VersionTag.begin(),VersionTag.begin()+p))) {
	  std::string::const_iterator _it2 = _it;
	  while(_it != endcode && (*_it != ' ' && *_it != '\t'  && *_it != '\n')) { ++_it; }
	  std::string::const_iterator _it3 = _it;
	  if (has_pattern(_it,begcode,endcode,std::string(VersionTag.begin()+p+2,VersionTag.end())) && (_it != endcode && *_it == '\n')){
		lpyversion = atof(std::string(_it2,_it3).c_str());
		it = _it+1;
	  }
  }
  return lpyversion;
}

/*---------------------------------------------------------------------------*/


#define LsysParserSyntaxError(msg) LsysSyntaxError(msg,filename,lineno)
#define LsysParserWarning(msg) LsysWarning(msg,filename,lineno)

#define WindowSpecificEndline 13

using SourceIterator = std::string::const_iterator;

static std::size_t pythonStringEnd(std::string_view source, std::size_t start)
{
    const char quote = source[start];
    const bool triple = start + 2 < source.size() && source[start + 1] == quote && source[start + 2] == quote;
    const auto delimiter = source.substr(start, triple ? 3 : 1);
    for (auto pos = start + delimiter.size(); pos < source.size(); ++pos) {
        if (source[pos] == '\\' && pos + 1 < source.size()) ++pos;
        else if (source.substr(pos, delimiter.size()) == delimiter) return pos + delimiter.size();
        else if (!triple && source[pos] == '\n') return pos;
    }
    return source.size();
}

static void checkLstringComment(std::string_view source, std::size_t pos, int lineno)
{
    if (LsysContext::current()->warnWithSharpModule()) {
        const auto next = syntax::skipHorizontalSpace(source, pos + 1, source.size());
        if (next < source.size() && source[next] == '(')
            LsysSyntaxError("Found symbol '#' after Lstring. Considered as begining of comments in Lpy (Compatibility pb with cpfg). Use '_' instead.", "", lineno);
        LsysWarning("Found symbol '#' after Lstring. Considered as begining of comments", "", lineno);
    }
}

std::string pythonLayout(std::string_view source)
{
    std::string layout(source);
    for (std::size_t pos = 0; pos < source.size();) {
        if (source[pos] == '#' || source[pos] == '"' || source[pos] == '\'') {
            const bool comment = source[pos] == '#';
            const auto end = comment ? syntax::lineEnd(source, pos) : pythonStringEnd(source, pos);
            if (comment) ++pos; // Keep the boundary of an unindented Python comment.
            while (pos < end) {
                if (layout[pos] != '\n') layout[pos] = ' ';
                ++pos;
            }
        } else {
            ++pos;
        }
    }
    return layout;
}

syntax::SourceDocument LpyParsing::parseDocument(std::string source, bool allowVariadicParameters)
{
    syntax::ParseOptions options{syntax::HostSyntax::Indented, allowVariadicParameters, {}};
    const auto initialisation = source.find(InitialisationBeginTag);
    if (initialisation != std::string::npos) options.initialisation = initialisation;
    return syntax::parseDocument(std::move(source), pythonLayout, options);
}

syntax::SourceDocument LpyParsing::readDocument(const std::string& filename, bool allowVariadicParameters)
{
    return parseDocument(syntax::readSourceFile(filename), allowVariadicParameters);
}

static std::size_t pythonArgumentToken(std::string_view source, std::size_t pos)
{
    if (source[pos] == '#') return syntax::lineEnd(source, pos);
    if (source[pos] == '"' || source[pos] == '\'') return pythonStringEnd(source, pos);
    return pos;
}

core::ModuleClassPtr parseModuleClass(std::string::const_iterator begin, std::string::const_iterator end,
                                std::size_t& length)
{
    auto& table = core::ModuleClassTable::get();
    if (auto type = table.findPrefix(begin, end, length)) return type;
    if (table.mandatory_declaration || begin == end) return {};

    auto type = table.declare(std::string(1, *begin));
    LsysContext::currentContext()->declare(type);
    length = 1;
    return type;
}

static std::vector<ParamModule> readPythonFilter(const std::string& operand)
{
    const auto tokens = LpyParsing::parselstring(operand);
    std::vector<ParamModule> modules;
    modules.reserve(tokens.size());
    // Keep the evaluated arguments alive through resolution of the whole operand.
    for (const auto& [id, arguments] : tokens) modules.emplace_back(id, arguments);
    return modules;
}

static core::ModuleClassPtr filterModuleClass(const ParamModule& module)
{
    return module.getClass();
}

core::ModuleClassList resolveFilterModules(const std::string& modules)
{
    return core::resolveFilterClasses(readPythonFilter(modules), filterModuleClass);
}

static syntax::ModuleResolver pythonModuleResolver(SourceIterator origin, bool production)
{
    return [origin, production](syntax::SourceSpan name) {
        std::size_t length = 0;
        const auto type = python::parseModuleClass(origin + name.begin, origin + name.end, length);
        if (!type) return syntax::ModuleName{};
        auto form = syntax::ModuleForm::Plain;
        if (type == core::ModuleClass::GetModule)
            form = production ? syntax::ModuleForm::Insertion : syntax::ModuleForm::Capture;
        else if (type == core::ModuleClass::CpfgSurface) form = syntax::ModuleForm::Surface;
        return syntax::ModuleName{length, form};
    };
}

static syntax::LstringComment pythonLstringComment(std::string_view source, int lineno)
{
    return [source, lineno](syntax::SourceSpan comment) {
        checkLstringComment(source, comment.begin, lineno < 0 ? -1 : static_cast<int>(comment.line));
    };
}

syntax::LstringNode readPythonLstring(std::string_view source, syntax::SourceSpan span,
                                            SourceIterator origin, char delimiter, bool production, int lineno)
{
    try {
        return syntax::parseLstring(source, source, span, {delimiter, true, pythonArgumentToken, production},
                                    pythonModuleResolver(origin, production),
                                    pythonLstringComment(source.substr(0, span.end), lineno));
    } catch (const syntax::ParseError& error) {
        LsysSyntaxError(error.what(), "", lineno < 0 ? -1 : static_cast<int>(error.line));
    }
    return {span, {}};
}

static ParsedModule materializePythonModule(const syntax::LstringModule& module, std::string_view source)
{
    auto& table = core::ModuleClassTable::get();
    const auto type = table.getClass(std::string(module.name.text(source)));
    ParsedModule parsed{type->getId(), {}, {}};
    if (module.capture) {
        parsed.rawArguments = std::string(module.capture->variable.text(source)) + "," +
                              std::string(module.capture->target.text(source));
        return parsed;
    }
    if (module.insertion) {
        parsed.isInsertion = true;
        parsed.rawArguments = module.insertion->expression.text(source);
        return parsed;
    }
    if (module.shorthand) {
        const auto text = module.shorthand->text(source);
        parsed.arguments.push_back("'" + std::string(text) + "'");
        parsed.rawArguments = parsed.arguments.back() + ",";
    }
    const auto& unpacking = module.arguments.unpacking;
    if (!unpacking.empty()) {
        parsed.hasUnpacking = true;
        auto unpack = unpacking.begin();
        std::string keywordArguments;
        for (const auto& argument : module.arguments.values) {
            if (unpack != unpacking.end() && unpack->source.begin == argument.begin) {
                if (unpack->kind == syntax::UnpackKind::Keywords) {
                    if (!keywordArguments.empty()) keywordArguments += ',';
                    keywordArguments += "**";
                    keywordArguments.append(unpack->operand.text(source));
                } else {
                    parsed.rawArguments += '*';
                    parsed.rawArguments.append(unpack->operand.text(source));
                    parsed.rawArguments += ',';
                }
                ++unpack;
            } else {
                parsed.rawArguments.append(argument.text(source));
                parsed.rawArguments += ',';
            }
        }
        if (!keywordArguments.empty())
            parsed.rawArguments += "PackedArgs((lambda **keywords: keywords)(" + keywordArguments + "))";
    } else {
        for (const auto& argument : module.arguments.values)
            parsed.arguments.emplace_back(argument.text(source));
        if (module.argumentList) parsed.rawArguments.append(module.argumentList->text(source));
    }
    return parsed;
}

std::vector<ParsedModule> materializePythonLstring(const syntax::LstringNode& node, std::string_view source)
{
    std::vector<ParsedModule> modules;
    modules.reserve(node.modules.size());
    for (const auto& module : node.modules)
        modules.push_back(materializePythonModule(module, source));
    return modules;
}

static syntax::PatternParser pythonPatternParser(const std::string& source, int lineno)
{
    return {source, source, {'\n', true, pythonArgumentToken}, pythonModuleResolver(source.cbegin(), false),
            [&source](syntax::SourceSpan name) {
                return core::ModuleClassTable::get().getClass(std::string(name.text(source)))->kind();
            }, {false, MatchingEngine::getModuleMatchingMethod() == MatchingEngine::eMWithStarNValueConstraint},
            pythonLstringComment(source, lineno)};
}

static PatternString lowerPythonPattern(const syntax::PatternNode& node, std::string_view source, int lineno);

static LsysVar lowerPythonCapture(const syntax::CaptureNode& capture, std::string_view source, int lineno)
{
    LsysVar variable(std::string(capture.name.text(source)));
    if (capture.constraint) {
        const auto condition = capture.constraint->expression;
        variable.setCondition(std::string(condition.text(source)),
                              lineno < 0 ? -1 : static_cast<int>(condition.line));
    }
    return variable;
}

static void lowerPythonPatternExpression(PatternModule& module, const syntax::PatternExpression& expression,
                                         std::string_view source, int lineno)
{
    if (const auto* alternative = std::get_if<syntax::AlternativeNode>(&expression)) {
        for (const auto& choice : alternative->choices)
            module.append(LsysVar(boost::python::object(lowerPythonPattern(choice, source, lineno))));
    } else if (const auto* repetition = std::get_if<syntax::RepetitionNode>(&expression)) {
        module.append(LsysVar(boost::python::object(lowerPythonPattern(repetition->pattern, source, lineno))));
        for (const auto& bound : {repetition->minimum, repetition->maximum}) {
            if (bound) module.append(LsysVar(LsysContext::currentContext()->evaluate(std::string(bound->text(source)))));
        }
    } else if (const auto* capture = std::get_if<syntax::ModuleCaptureNode>(&expression)) {
        module.append(lowerPythonCapture(capture->variable, source, lineno));
        const auto target = core::ModuleClassTable::get().getClass(std::string(capture->target.text(source)));
        module.append(LsysVar(boost::python::object(target)));
    } else if (const auto* iterator = std::get_if<syntax::IteratorCaptureNode>(&expression)) {
        module.append(lowerPythonCapture(iterator->variable, source, lineno));
    }
}

static void lowerPythonPatternArguments(PatternModule& module,
                                        const std::vector<syntax::PatternArgumentNode>& arguments,
                                        std::string_view source, int lineno)
{
    const auto method = MatchingEngine::getModuleMatchingMethod();
    const bool constraints = method == MatchingEngine::eMWithStarNValueConstraint;
    for (const auto& argument : arguments) {
        if (const auto* capture = std::get_if<syntax::CaptureNode>(&argument)) {
            const auto name = std::string(capture->name.text(source));
            const auto line = lineno < 0 ? -1 : static_cast<int>(capture->name.line);
            if ((capture->constraint && !constraints) ||
                ((capture->kind == syntax::CaptureKind::PositionalPack ||
                  capture->kind == syntax::CaptureKind::KeywordPack) && method == MatchingEngine::eMSimple))
                LsysError(name + " is invalid", "", line);

            module.append(lowerPythonCapture(*capture, source, lineno));
        } else {
            const auto expression = std::get<syntax::FixedValueNode>(argument).expression;
            const auto value = std::string(expression.text(source));
            if (!constraints) LsysError(value + " is invalid", "", lineno);
            const auto evaluated = LsysContext::currentContext()->try_evaluate(value);
            if (evaluated != boost::python::object()) module.append(LsysVar(evaluated));
        }
    }
}

static PatternString lowerPythonPattern(const syntax::PatternNode& node, std::string_view source, int lineno)
{
    PatternString result;
    result.reserve(node.terms.size());
    for (const auto& term : node.terms) {
        const auto line = lineno < 0 ? -1 : static_cast<int>(term.module.source.line);
        const auto type = core::ModuleClassTable::get().getClass(std::string(term.module.name.text(source)));
        if (term.module.shorthand) {
            const auto module = materializePythonModule(term.module, source);
            result.append(PatternModule(module.id, module.rawArguments, line));
        } else {
            PatternModule module(type->getId());
            if (std::holds_alternative<std::monostate>(term.expression))
                lowerPythonPatternArguments(module, term.arguments, source, lineno);
            else lowerPythonPatternExpression(module, term.expression, source, lineno);
            result.append(module);
        }
    }
    return result;
}

PatternString LpyParsing::parsePattern(const std::string& source, int lineno)
{
    try {
        const auto line = lineno < 0 ? 1u : static_cast<std::size_t>(lineno);
        return lowerPythonPattern(pythonPatternParser(source, lineno).parse({0, source.size(), line}), source, lineno);
    } catch (const syntax::ParseError& error) {
        const auto line = lineno < 0 ? -1 : static_cast<int>(error.line);
        if (error.invalidValue) LsysError(error.what(), "", line);
        else LsysSyntaxError(error.what(), "", line);
    }
    return {};
}

void LpyParsing::parsePatternArguments(PatternModule& module, const std::string& source, int lineno)
{
    try {
        const auto line = lineno < 0 ? 1u : static_cast<std::size_t>(lineno);
        const auto args = syntax::parseLstringArguments(source, source, {0, source.size(), line}, pythonArgumentToken);
        const auto parser = pythonPatternParser(source, lineno);
        if (module.isGetModule()) {
            if (args.hasEmptyArgument || args.values.size() != 2)
                throw syntax::ParseError("Expected '$(variable, Module)' in pattern", line, true);
            lowerPythonPatternExpression(module, parser.moduleCapture({args.values[0], args.values[1]}), source, lineno);
            return;
        }
        const auto node = parser.expression(module.getClass()->kind(), args, line);
        if (std::holds_alternative<std::monostate>(node))
            lowerPythonPatternArguments(module, parser.arguments(args), source, lineno);
        else lowerPythonPatternExpression(module, node, source, lineno);
    } catch (const syntax::ParseError& error) {
        const auto line = lineno < 0 ? -1 : static_cast<int>(error.line);
        if (error.invalidValue) LsysError(error.what(), "", line);
        else LsysSyntaxError(error.what(), "", line);
    }
}

syntax::CodeBody parsePythonBody(const std::string& source, std::string_view layout,
                                       syntax::SourceSpan span, syntax::CodeScope scope, bool knownLines)
{
    try {
        return syntax::Parser(source, layout).code(span, syntax::HostSyntax::Indented, scope);
    } catch (const syntax::ParseError& error) {
        LsysSyntaxError(error.what(), "", knownLines ? static_cast<int>(error.line) : -1);
    }
    return {span, {}};
}

static syntax::ModuleNode readPythonModuleNode(const syntax::Parser& parser, syntax::SourceSpan input,
                                               std::size_t argumentsBegin, char delimiter = '\n')
{
    try {
        return parser.moduleDeclaration(input, argumentsBegin,
            MatchingEngine::getModuleMatchingMethod() != MatchingEngine::eMSimple, delimiter);
    } catch (const std::invalid_argument& error) {
        LsysError(error.what());
    } catch (const std::runtime_error& error) {
        LsysSyntaxError(error.what());
    }
    return {input, {}, {}};
}

/*---------------------------------------------------------------------------*/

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


class Lsystem::SourceBuilder {
public:
    using Builder = core::LsystemBuilder<LsysRule, core::ConsiderFilterPtr>;
    enum { bindModulesFirst = false };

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

    core::ModuleClassPtr findBase(const std::string& name)
    {
        return core::ModuleClassTable::get().find(name);
    }

    void missingBase(const std::string& name, std::size_t line)
    {
        LsysError("Undefined base class '" + name + "'.", "", line);
    }

    core::ModuleClassPtr declareAlias(const syntax::ModuleDeclaration& declaration)
    {
        return context.declareAlias(declaration.name, *declaration.alias);
    }

    core::ModuleClassPtr declareModule(const syntax::ModuleDeclaration& declaration)
    {
        return context.declareModule(declaration.name, declaration.parameters);
    }

    core::ModuleClassAttributes& attributesFor(const core::ModuleClassPtr& type)
    {
        ModuleVTable::ensure(*type);
        return type->mutableAttributes();
    }

    void setModuleBases(const core::ModuleClassPtr& type, core::ModuleClassAttributes& attributes,
                        const core::ModuleClassList& bases)
    {
        attributes.setBases(*type, bases);
    }

    void modulesAdded(const syntax::ModuleNode& module) { generator.appendModules(module); }

    auto readFilter(const syntax::FilterNode& filter)
    {
        return readPythonFilter(std::string(filter.modules.text(rules)));
    }

    core::ModuleClassPtr resolveFilterModule(const ParamModule& token)
    {
        return filterModuleClass(token);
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
            system.addSubLsystem(std::string(path) + ".lpy");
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
        if (context.axiomDecompositionEnabled()) builder.setAxiom(system.__decompose(system.getAxiom()));
    }

private:
    Lsystem& system;
    LocalContext& context;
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

void 
Lsystem::set( const std::string&   _rules , std::string * pycode, 
			  const boost::python::dict& parameters){
  ACQUIRE_RESSOURCE
  std::string filename = getFilename();
  __clear();
  if(!filename.empty())setFilename(filename);
  filename = getShortFilename();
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
      return;
  }

  SourceBuilder backend(*this, document.source, document.layout, filename, pycode);
  SourceBuilder::Builder(*this).build(document.tree, backend);

  RELEASE_RESSOURCE
}

/*---------------------------------------------------------------------------*/

void LsysRule::set(const std::string& rule)
{
    const auto layout = pythonLayout(rule);
    const auto split = syntax::splitRule(layout);
    if (split.end == rule.size())
        LsysError("Ill-formed Rule : unfound delimiter ':' in " + rule, "", lineno);
    const auto firstLine = lineno < 0 ? 1u : static_cast<std::size_t>(lineno);
    try {
        const auto patterns = syntax::Parser(rule, layout).rulePatterns({0, split.end, firstLine});
        setParsed(rule, patterns, rule.substr(split.body), split.kind, split.isStatic,
                  std::count(rule.begin(), rule.end(), '\n'));
    } catch (const syntax::ParseError& error) {
        LsysError(error.what(), "", lineno < 0 ? -1 : static_cast<int>(error.line));
    }
}

void LsysRule::setFromSyntax(const syntax::RuleNode& node, const std::string& source)
{
    if (node.header.end == node.body.begin)
        LsysError("Ill-formed Rule : unfound delimiter ':' in " + std::string(node.source.text(source)), "", lineno);
    setParsed(source, node.patterns, std::string(node.body.text(source)), node.bodyKind, node.isStatic, node.newlines);
}

void LsysRule::setParsed(const std::string& source, const syntax::RulePatternSpans& patterns,
                         std::string definition, syntax::RuleBody bodyKind, bool isStatic, std::size_t newlines)
{
    __codelength = newlines;
    __definition = std::move(definition);
    if (bodyKind == syntax::RuleBody::Successor) __definition.insert(0, " --> ");

    const auto pattern = [&](std::optional<syntax::SourceSpan> span) {
        if (!span) return PatternString();
        return PatternString(std::string(span->text(source)), lineno < 0 ? -1 : static_cast<int>(span->line));
    };
    patterns_.predecessor = pattern(patterns.predecessor);
    if (patterns.left) patterns_.left = pattern(patterns.left);
    if (patterns.newLeft) patterns_.newLeft = pattern(patterns.newLeft);
    if (patterns.right) patterns_.right = pattern(patterns.right);
    if (patterns.newRight) patterns_.newRight = pattern(patterns.newRight);

    refreshQueryFlag();
    if (isStatic) setStatic();
    else {
        if (LsysContext::current()->optimizationLevel >= 2) keepOnlyRelevantVariables();
        parseParameters();
    }
}

/*---------------------------------------------------------------------------*/

std::vector<std::pair<size_t, std::string>>
LpyParsing::parselstring(SourceIterator& beg, SourceIterator endpos, char delim, int lineno, bool production)
{
    if (beg == endpos) return {};
    const std::string_view source(&*beg, endpos - beg);
    const auto node = readPythonLstring(source, {0, source.size(), lineno < 0 ? 1u : static_cast<std::size_t>(lineno)},
                                        beg, delim, production, lineno);
    beg += node.source.end;
    std::vector<std::pair<size_t, std::string>> parsed;
    for (auto& module : materializePythonLstring(node, source))
        parsed.emplace_back(module.id, std::move(module.rawArguments));
    return parsed;
}

/*---------------------------------------------------------------------------*/

LpyParsing::ModDeclarationList 
LpyParsing::parse_moddeclist(std::string::const_iterator& beg,
						  std::string::const_iterator endpos,
						  char delim)
{
    if (beg == endpos) return {};
    try {
        auto parsed = syntax::parseModuleDeclarations(
            std::string_view(&*beg, endpos - beg), delim,
            MatchingEngine::getModuleMatchingMethod() != MatchingEngine::eMSimple);
        beg += parsed.end;
        return std::move(parsed.modules);
    } catch (const std::invalid_argument& error) {
        LsysError(error.what());
    } catch (const std::runtime_error& error) {
        LsysSyntaxError(error.what());
    }
    return {};
}

/*---------------------------------------------------------------------------*/

LpyParsing::ModNameList 
LpyParsing::parse_modlist(std::string::const_iterator& beg,
						  std::string::const_iterator endpos,
						  char delim)
{
  bool first = true;
  ModNameList result;
  std::string::const_iterator _it = beg;
  while(_it != endpos && *_it != delim){
	while ((*_it == ' ' || *_it == '\t' || *_it == '\n')&& *_it != delim)++_it;
	if (_it == endpos || *_it == delim || *_it == ':' || *_it == '#') break;
	if (!first){
		if(*_it != ',') LsysSyntaxError("Invalid syntax in module declaration: Wait for ','.");
		++_it;
		while (_it != endpos && (*_it == ' ' || *_it == '\t' || *_it == '\n')&& *_it != delim)++_it;
		if (_it == endpos || *_it == delim)
			LsysSyntaxError("Invalid syntax in module declaration: Require module name.");
	}
	else first = false;
	std::string::const_iterator bm = _it;
	while(_it != endpos && *_it != ',' && *_it != ' ' && *_it != '\t' && *_it != '\n' && *_it != ':' && *_it != '=' && *_it != '#' && *_it != delim) ++_it;
	if (bm != _it) result.push_back(std::string (bm,_it));
  }
  beg = _it;
  return result;
}

/*---------------------------------------------------------------------------*/

LpyParsing::ModLineDeclaration 
LpyParsing::parse_moddeclaration_line(std::string::const_iterator& beg,
								 std::string::const_iterator endpos,
								 char delim)
{
    if (beg == endpos) return {};
    const std::string_view source(&*beg, endpos - beg);
    auto node = readPythonModuleNode(syntax::Parser(source, source), {0, source.size(), 1}, 0, delim);
    beg += node.source.end;
    return {std::move(node.declarations), std::move(node.metadata)};
}


/*---------------------------------------------------------------------------*/

std::string LpyParsing::trim(const std::string& str)
{
	/// triming name
	std::string::const_iterator _itb = str.begin();
	std::string::const_iterator _ite = str.end();
	while(_itb!=_ite && (*_itb == ' ' || *_itb == '\t' || *_itb == '\n'))_itb++;
	if (_itb == _ite) return std::string();
	char c = *(_ite-1);
	while(_ite != _itb && (c == ' ' || c == '\t' || c == '\n')){ _ite--; c = *(_ite-1); }
	return std::string(_itb,_ite);
}

/*---------------------------------------------------------------------------*/

std::string LpyParsing::removeSpaces(const std::string& str)
{
	/// triming name
	std::string res = str;
	std::string::iterator _itb = res.begin();
	std::string::iterator _itb2 = res.begin();
	std::string::iterator _ite = res.end();
	while(_itb!=_ite) {
		if (*_itb == ' ' || *_itb == '\t' || *_itb == '\n'){
			_itb2 = _itb;
			while (*_itb == ' ' || *_itb == '\t' || *_itb == '\n')_itb++;
			res.erase(_itb2,_itb);
		}
		else _itb++;
	}
	return res;
}

/*---------------------------------------------------------------------------*/

std::vector<std::string> LpyParsing::parse_arguments(std::string::const_iterator beg,
										 std::string::const_iterator end)
{
    if (beg == end) return {};
    const std::string_view source(&*beg, end - beg);
    const auto parsed = syntax::parseLstringArguments(source, source, {0, source.size(), 1}, pythonArgumentToken);
    std::vector<std::string> result;
    result.reserve(parsed.values.size());
    for (const auto& argument : parsed.values) result.emplace_back(argument.text(source));
    return result;
}

bool LpyParsing::isValidVariableName(std::string::const_iterator beg, std::string::const_iterator end)
{
    return beg != end && syntax::isVariableName(std::string_view(&*beg, end - beg),
        MatchingEngine::getModuleMatchingMethod() != MatchingEngine::eMSimple);
}

std::pair<std::string,std::string> LpyParsing::parse_variable(std::string::const_iterator beg,
                                                             std::string::const_iterator end, int lineno)
{
    const auto source = beg == end ? std::string_view{} : std::string_view(&*beg, end - beg);
    const auto text = syntax::trim(source);
    try {
        const auto arg = syntax::parsePatternArgument(text, {0, text.size(), 1}, {false, true});
        if (const auto* capture = std::get_if<syntax::CaptureNode>(&arg)) {
            const auto constraint = capture->constraint;
            return {std::string(capture->name.text(text)),
                    constraint ? std::string(constraint->expression.text(text)) : std::string{}};
        }
        LsysError("Error parsing variable name", "", lineno);
    } catch (const syntax::ParseError& error) {
        LsysError(error.what(), "", lineno);
    }
    return {};
}

/*---------------------------------------------------------------------------*/

bool LpyParsing::isAConstant(std::string::const_iterator beg, std::string::const_iterator end)
{
    return beg != end && syntax::isDecimalLiteral(syntax::trim(std::string_view(&*beg, end - beg)));
}

} // namespace lpy::python
