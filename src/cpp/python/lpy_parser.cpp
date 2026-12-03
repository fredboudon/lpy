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
#include "matching.h"
#include "lpy_parser.h"
#include "../core/parsing/lexical.h"
#include "../core/parsing/pattern.h"
#include <plantgl/tool/util_string.h>
#include <plantgl/python/extract_list.h>
#include <QtCore/QFileInfo>

using namespace boost::python;
TOOLS_USING_NAMESPACE
PGL_USING_NAMESPACE
LPY_USING_NAMESPACE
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

struct ParsedModule {
    std::size_t id;
    std::string rawArguments;
    std::vector<std::string> arguments;
    bool hasUnpacking = false;
    bool isInsertion = false;
};

static std::string emitPythonLstring(const std::vector<ParsedModule>& modules);
static std::string emitParametricProduction(const std::vector<ParsedModule>& modules,
                                            std::size_t sourceLines, size_t* pprod_id = nullptr);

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

static std::string pythonLayout(std::string_view source)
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

static std::size_t pythonArgumentToken(std::string_view source, std::size_t pos)
{
    if (source[pos] == '#') return syntax::lineEnd(source, pos);
    if (source[pos] == '"' || source[pos] == '\'') return pythonStringEnd(source, pos);
    return pos;
}

static syntax::ModuleResolver pythonModuleResolver(SourceIterator origin, bool production)
{
    return [origin, production](syntax::SourceSpan name) {
        std::size_t length = 0;
        const auto type = python::parseModuleClass(origin + name.begin, origin + name.end, length);
        if (!type) return syntax::ModuleName{};
        auto form = syntax::ModuleForm::Plain;
        if (type == ModuleClass::GetModule)
            form = production ? syntax::ModuleForm::Insertion : syntax::ModuleForm::Capture;
        else if (type == ModuleClass::CpfgSurface) form = syntax::ModuleForm::Surface;
        return syntax::ModuleName{length, form};
    };
}

static syntax::LstringComment pythonLstringComment(std::string_view source, int lineno)
{
    return [source, lineno](syntax::SourceSpan comment) {
        checkLstringComment(source, comment.begin, lineno < 0 ? -1 : static_cast<int>(comment.line));
    };
}

static syntax::LstringNode readPythonLstring(std::string_view source, syntax::SourceSpan span,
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
    auto& table = ModuleClassTable::get();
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

static std::vector<ParsedModule> materializePythonLstring(const syntax::LstringNode& node, std::string_view source)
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
                return ModuleClassTable::get().getClass(std::string(name.text(source)))->kind();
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
        const auto target = ModuleClassTable::get().getClass(std::string(capture->target.text(source)));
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
        const auto type = ModuleClassTable::get().getClass(std::string(term.module.name.text(source)));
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

static syntax::CodeBody parsePythonBody(const std::string& source, std::string_view layout,
                                       syntax::SourceSpan span, syntax::CodeScope scope, bool knownLines = true)
{
    try {
        return syntax::Parser(source, layout).code(span, syntax::HostSyntax::Indented, scope);
    } catch (const syntax::ParseError& error) {
        LsysSyntaxError(error.what(), "", knownLines ? static_cast<int>(error.line) : -1);
    }
    return {span, {}};
}

static std::string lowerPythonBody(const std::string& source, const syntax::CodeBody& body,
                                    bool knownLines = true, bool* staticSuccessor = nullptr)
{
    std::string code;
    for (const auto& entry : body.nodes) {
        if (const auto* host = std::get_if<syntax::HostCodeNode>(&entry)) {
            code.append(host->source.text(source));
        } else if (const auto* production = std::get_if<syntax::ProductionNode>(&entry)) {
            const int line = knownLines ? static_cast<int>(production->source.line) : -1;
            const auto lstring = readPythonLstring(source, production->operand, source.cbegin(),
                                                    production->wrapped ? '\0' : '\n', true, line);
            const auto modules = materializePythonLstring(lstring, source);
            const auto original = production->source.text(source);
            const auto sourceLines = std::count(original.begin(), original.end(), '\n');
            if (production->command == syntax::ProductionCommand::MakeString) {
                auto value = emitPythonLstring(modules);
                const auto missingLines = sourceLines - std::count(value.begin(), value.end(), '\n');
                if (missingLines > 0) value.append(missingLines, '\n');
                code += "AxialTree(" + value + ")";
            } else {
                size_t id;
                const auto prefix = production->command == syntax::ProductionCommand::Produce ? "return pproduce" : "pproduce";
                code += prefix + emitParametricProduction(modules, sourceLines, &id);
                if (staticSuccessor && production->successor && !ParametricProduction::get(id)->hasArgs())
                    *staticSuccessor = true;
            }
        } else {
            const auto& query = std::get<syntax::ContextQueryNode>(entry);
            const int line = knownLines ? static_cast<int>(query.source.line) : -1;
            const PatternString pattern(std::string(query.pattern.text(source)), line);
            const auto id = PatternStringManager::get().register_pattern(pattern);
            auto call = "p" + std::string(syntax::contextQueryKeyword(query.side)) + "(" + TOOLS(number)(id);
            if (query.captures) {
                call += ", ";
                call.append(query.captures->text(source));
            } else LsysWarning("No parameter dictionnay found in arguments. ", "", line);
            const auto original = query.source.text(source);
            const auto missingLines = std::count(original.begin(), original.end(), '\n') -
                                      std::count(call.begin(), call.end(), '\n');
            if (missingLines > 0) call.append(missingLines, '\n');
            code += call + ')';
        }
    }
    return code;
}

static std::string translatePythonHost(const std::string& source, std::string_view layout, syntax::SourceSpan span)
{
    return lowerPythonBody(source, parsePythonBody(source, layout, span, syntax::CodeScope::Host));
}

static void appendPythonComment(std::string& code, std::string_view source)
{
    for (std::size_t pos = 0; pos < source.size();) {
        const auto end = syntax::lineEnd(source, pos);
        const auto next = end < source.size() ? end + 1 : end;
        code += "# ";
        code.append(source.substr(pos, next - pos));
        pos = next;
    }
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

#include <fstream>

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
  const auto initpos = __context.__initialiseFrom(rules);
  if (len(parameters) > 0) __context.updateNamespace(parameters);

  const auto layout = pythonLayout(rules);
  syntax::ParseOptions options;
  options.host = syntax::HostSyntax::Indented;
  options.allowVariadicParameters = MatchingEngine::getModuleMatchingMethod() != MatchingEngine::eMSimple;
  if (initpos != std::string::npos) options.initialisation = initpos;

  syntax::SyntaxTree tree;
  try {
      tree = syntax::Parser(rules, layout).parse(options);
  } catch (const syntax::ParseError& error) {
      if (error.invalidValue) LsysError(error.what(), filename, error.line);
      else LsysSyntaxError(error.what(), filename, error.line);
      return;
  }

  std::string code;
  std::string addedcode;
  int axiom_lineno = 0;
  bool axiom_is_function = false;
  int max_derivation_lineno = 0;
  int decomposition_max_depth_lineno = 0;
  int homomorphism_max_depth_lineno = 0;
  int mode = -1;
  int group = 0;
  ConsiderFilterPtr currentConsider;
  const auto emitExpression = [&](const std::string& generated, std::string_view original) {
      code += generated;
      const auto missingLines = std::count(original.begin(), original.end(), '\n') -
                                std::count(generated.begin(), generated.end(), '\n');
      if (missingLines > 0) code.append(missingLines, '\n');
  };

  for (const auto& entry : tree.nodes) {
      if (std::holds_alternative<syntax::InitialisationNode>(entry)) continue;
      const auto span = std::visit([](const auto& node) { return node.source; }, entry);
      const auto original = span.text(rules);
      lineno = static_cast<int>(span.line);
      if (const auto* host = std::get_if<syntax::HostCodeNode>(&entry)) {
          if (host->trivia) code.append(original);
          else code += translatePythonHost(rules, layout, span);
      } else if (const auto* module = std::get_if<syntax::ModuleNode>(&entry)) {
          const auto& metadata = module->metadata;
          const int scale = metadata.scale ? extract<int>(__context.evaluate(*metadata.scale))()
                                           : ModuleClass::DEFAULT_SCALE;
          ModuleClassList inheritance;
          for (const auto& name : metadata.bases) {
              auto base = ModuleClassTable::get().find(name);
              if (!base) LsysError("Undefined base class '" + name + "'.", "", lineno);
              inheritance.push_back(std::move(base));
          }
          for (const auto& declaration : module->declarations) {
              ModuleClassPtr type;
              if (declaration.alias) {
                  type = ModuleClassTable::get().alias(declaration.name, *declaration.alias);
                  __context.declareAlias(declaration.name, type);
              } else {
                  type = ModuleClassTable::get().declare(declaration.name);
                  __context.declare(type);
                  type->setParameterNames(declaration.parameters);
              }
              if (scale != ModuleClass::DEFAULT_SCALE) { ModuleVTable::ensure(*type); type->setScale(scale); }
              if (!inheritance.empty()) { ModuleVTable::ensure(*type); type->setBases(inheritance); }
          }
          for (const auto& declaration : module->declarations) {
              if (LpyParsing::isValidVariableName(declaration.name))
                  code += declaration.name + " = ModuleClass.get('" + declaration.name + "'); ";
          }
          appendPythonComment(code, original);
      } else if (const auto* rule = std::get_if<syntax::RuleNode>(&entry)) {
          for (const auto offset : rule->unindentedBlankLines)
              LsysWarning("IndentationWarning: missing indent.", filename, lineno + offset);
          auto& compiled = __addRule(rules, mode, group, lineno, currentConsider, rule);
          code += compiled.getCoreCode(*rule, rules);
          addedcode += compiled.getCallerCode();
      } else {
          const auto& directive = std::get<syntax::DirectiveNode>(entry);
          const auto argument = directive.argument.text(rules);
          switch (directive.kind) {
          case syntax::Directive::Axiom: {
              if (!directive.hasColon) LsysParserSyntaxError("Cannot find ':' after Axiom");
              const auto parsed = readPythonLstring(rules, directive.argument, rules.cbegin(), '\n', true, lineno);
              const auto axiom = emitPythonLstring(materializePythonLstring(parsed, rules));
              axiom_lineno = lineno;
              axiom_is_function = directive.block;
              emitExpression(axiom_is_function ? "def " + LsysContext::AxiomVariable + "() :"
                                               : LsysContext::AxiomVariable + " = " + axiom,
                             original);
              break;
          }
          case syntax::Directive::DerivationLength:
              if (!directive.hasColon) LsysParserSyntaxError("Cannot find ':' after derivation length");
              if (syntax::trim(argument).empty()) LsysParserSyntaxError("Cannot find value for derivation length");
              max_derivation_lineno = lineno;
              emitExpression(LsysContext::DerivationLengthVariable + " = " + std::string(argument), original);
              break;
          case syntax::Directive::MaximumDepth:
              if (!directive.hasColon) LsysParserSyntaxError("Cannot find ':' after maximum depth");
              if (syntax::trim(argument).empty()) LsysParserSyntaxError("Cannot find value for maximum depth");
              if (mode == 1) {
                  decomposition_max_depth_lineno = lineno;
                  emitExpression(LsysContext::DecompositionMaxDepthVariable + " = " + std::string(argument), original);
              } else {
                  homomorphism_max_depth_lineno = lineno;
                  emitExpression(LsysContext::HomomorphismMaxDepthVariable + " = " + std::string(argument), original);
              }
              break;
          case syntax::Directive::Production:
          case syntax::Directive::Decomposition:
          case syntax::Directive::Interpretation:
          case syntax::Directive::Homomorphism:
              if (!directive.hasColon) LsysParserWarning("Colon missing.");
              mode = directive.kind == syntax::Directive::Production ? 0
                   : directive.kind == syntax::Directive::Decomposition ? 1 : 2;
              appendPythonComment(code, original);
              break;
          case syntax::Directive::Group:
              if (!directive.hasColon || syntax::trim(argument).empty())
                  LsysParserSyntaxError("Cannot find value and ':' after group");
              group = __context.readInt(std::string(argument));
              if (group < 0) LsysError("Invalid value for group : " + std::to_string(group) + '.', filename, lineno);
              appendPythonComment(code, original);
              break;
          case syntax::Directive::EndGroup:
              group = 0;
              appendPythonComment(code, original);
              break;
          case syntax::Directive::EndLsystem:
              if (mode == -1) LsysParserSyntaxError("endlsystem found before production statement.");
              mode = -1;
              appendPythonComment(code, original);
              break;
          case syntax::Directive::Consider:
          case syntax::Directive::Ignore:
              if (!directive.hasColon) LsysParserSyntaxError("Cannot find ':' after " +
                  std::string(directive.kind == syntax::Directive::Consider ? "consider" : "ignore"));
              if (syntax::trim(argument).empty()) currentConsider = ConsiderFilterPtr();
              else if (directive.kind == syntax::Directive::Consider)
                  currentConsider = ConsiderFilter::consider(std::string(argument));
              else currentConsider = ConsiderFilter::ignore(std::string(argument));
              appendPythonComment(code, original);
              break;
          case syntax::Directive::Undeclare: {
              auto begin = rules.cbegin() + directive.argument.begin;
              const auto names = LpyParsing::parse_modlist(begin, rules.cbegin() + directive.argument.end, false);
              for (const auto& name : names) {
                  auto module = ModuleClassTable::get().find(name);
                  if (!module) LsysError("Cannot undeclare a not declared module", filename, lineno);
                  __context.undeclare(module);
              }
              appendPythonComment(code, original);
              break;
          }
          case syntax::Directive::LpyImport: {
              const auto path = syntax::trim(argument);
              if (path.empty()) LsysParserSyntaxError("invalid module to import");
              addSubLsystem(std::string(path) + ".lpy");
              appendPythonComment(code, original);
              break;
          }
          case syntax::Directive::None:
              LsysParserWarning("a python function is declared inside production section. Switching to python mode.");
              mode = -1;
              code += translatePythonHost(rules, layout, span);
              break;
          default:
              LsysParserSyntaxError("Unsupported LPy directive");
          }
      }
  }
  if (!addedcode.empty())
	code+='\n'+addedcode;
  if(pycode) *pycode = code;
  // printf("%s",code.c_str());
  try {
    __context.compile(code);
  }
  catch (const error_already_set& e) {
    if (PyErr_ExceptionMatches(PyExc_SyntaxError)){
        // PyErr_SyntaxLocation(getFilename().c_str(), 0);
    }
    boost::python::throw_error_already_set();
  //  boost::python::handle_exception();
  }
  __importPyFunctions();
  if (__context.hasObject(LsysContext::AxiomVariable)){
      if (!axiom_is_function){
          try
          { Base::setAxiom(AxialTree(extract<boost::python::list>(__context.getObject(LsysContext::AxiomVariable)))); }
          catch(error_already_set const &)
          { 
		      PyErr_Clear();
              LsysError("Axiom has an invalid value.",filename,axiom_lineno); 
          }
      }
      else {
          // Execute function axiom
           __context.func(LsysContext::AxiomVariable);
           Base::setAxiom(__context.get_nproduction());
           __context.reset_nproduction();
      }
  }
  if (__context.hasObject(LsysContext::DerivationLengthVariable)){
      try
      { derivationLength_ = extract<int>(__context.getObject(LsysContext::DerivationLengthVariable)); }
      catch(error_already_set const &)
      { 
          PyErr_Clear();
          extract<float> t(__context.getObject(LsysContext::DerivationLengthVariable)); 
          if (t.check()) {
              derivationLength_ = (int)t();
              LsysWarning("Floating point value is given for derivation Length. Rounding.",filename,max_derivation_lineno); 
          }
          else LsysError("Derivation Length has an invalid value.",filename,max_derivation_lineno); 
      }
  }
  if (__context.hasObject(LsysContext::DecompositionMaxDepthVariable)){
      try
      { decompositionDepth_ = extract<int>(__context.getObject(LsysContext::DecompositionMaxDepthVariable)); }
      catch(error_already_set const &)
      { 
          PyErr_Clear();
          extract<float> t(__context.getObject(LsysContext::DecompositionMaxDepthVariable)); 
          if (t.check()) {
              decompositionDepth_ = (int)t();
              LsysWarning("Floating point value is given for decomposition maximum length. Rounding.",filename,decomposition_max_depth_lineno); 
          }
          else LsysError("Decomposition maximum length has an invalid value.",filename,decomposition_max_depth_lineno); 
      }
  }
  if (__context.hasObject(LsysContext::HomomorphismMaxDepthVariable)){
      try
      { interpretationDepth_ = extract<int>(__context.getObject(LsysContext::HomomorphismMaxDepthVariable)); }
      catch(error_already_set const &)
      { 
          PyErr_Clear();
          extract<float> t(__context.getObject(LsysContext::HomomorphismMaxDepthVariable)); 
          if (t.check()) {
              interpretationDepth_ = (int)t();
              LsysWarning("Floating point value is given for homomorphism maximum length. Rounding.",filename,homomorphism_max_depth_lineno); 
          }
          else LsysError("Homomorphism maximum length has an invalid value.",filename,homomorphism_max_depth_lineno); 
      }
  }
  __context.check_init_functions();

  if (__context.axiomDecompositionEnabled())
    Base::setAxiom(__decompose(getAxiom()));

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

std::string LsysRule::getCoreCode()
{
    const auto layout = pythonLayout(__definition);
    const auto firstLine = lineno < 0 ? 1u : static_cast<std::size_t>(lineno);
    const auto body = parsePythonBody(__definition, layout, {0, layout.size(), firstLine},
                                      syntax::CodeScope::Rule, lineno >= 0);
    return getCoreCode(body, __definition, false);
}

std::string LsysRule::getCoreCode(const syntax::RuleNode& node, const std::string& source)
{
    return getCoreCode(node.code, source, node.bodyKind == syntax::RuleBody::Successor);
}

std::string LsysRule::getCoreCode(const syntax::CodeBody& body, const std::string& source, bool successorPrefix)
{
  bool staticSuccessor = false;
  auto definition = lowerPythonBody(source, body, lineno >= 0, &staticSuccessor);
  if (staticSuccessor && LsysContext::current()->optimizationLevel >= 1) setStatic();
  if (successorPrefix) definition.insert(0, " ");

  std::stringstream res;
  if (definition.empty()) res << "\t\tpass\n";
  else {
    res << definition;
    const auto original = body.source.text(source);
    if (!original.empty() && original.back() != '\t' && original.back() != '\n') res << "\n";
  }
  std::stringstream head;
  head << "def " << functionName() << "(";

  if(prefix_ == 'h' && LsysContext::current()->turtle_in_interpretation && !static_){ head << "turtle," ; }
  if(!formalParameters_.empty())
    for(std::vector<std::string>::const_iterator _it = formalParameters_.begin();
    _it != formalParameters_.end(); ++_it){
	     if(_it != formalParameters_.begin())
            head << ',';
	    head << *_it;
  }
  head << ") :"; //  #" << name() << "\n";
  return head.str() + res.str();
}

/*---------------------------------------------------------------------------*/
	
/*---------------------------------------------------------------------------*/

std::string LpyParsing::lstring2py(const std::string& lcode,
				 std::string::const_iterator& beg)
{ return lstring2py(beg,lcode.end()); }

std::string LpyParsing::lstring2py(const std::string& lcode)
{ std::string::const_iterator beg = lcode.begin();
  return lstring2py(beg,lcode.end()); }

/*---------------------------------------------------------------------------*/

std::string LpyParsing::lstring2py( std::string::const_iterator& beg,
								    std::string::const_iterator endpos,
								    char delim, int lineno, int * nbModules){
  if (beg == endpos) {
      if (nbModules) *nbModules = 0;
      return "[]";
  }
  const std::string_view source(&*beg, endpos - beg);
  const auto parsed = readPythonLstring(source, {0, source.size(), lineno < 0 ? 1u : static_cast<std::size_t>(lineno)},
                                        beg, delim, true, lineno);
  beg += parsed.source.end;
  const auto modules = materializePythonLstring(parsed, source);
  if (nbModules) *nbModules = modules.size();
  return emitPythonLstring(modules);
}

static std::string emitPythonLstring(const std::vector<ParsedModule>& parsedstring)
{
  std::string result("[");
  bool first = true;
  for(std::vector<ParsedModule>::const_iterator it = parsedstring.begin();
	  it != parsedstring.end(); ++it){
		if(!first) result += ",";
		else first = false;
		if (it->isInsertion){
			result += it->rawArguments;
		}
		else {
			std::string mod_id = TOOLS(number)(it->id);
			bool has_arg = (it->rawArguments.size() > 0);
			if (has_arg) result += "(";
			result += mod_id;
			if (has_arg) result += ","+it->rawArguments+")";
		}
  } // end for
  result += "]";
  return result;
}

std::string LpyParsing::lstring2pyparam( std::string::const_iterator& beg,
								    std::string::const_iterator endpos,
								    char delim, int lineno,
									size_t * pprod_id){
  if (beg == endpos) return emitParametricProduction({}, 0, pprod_id);
  const std::string_view source(&*beg, endpos - beg);
  const auto parsed = readPythonLstring(source, {0, source.size(), lineno < 0 ? 1u : static_cast<std::size_t>(lineno)},
                                        beg, delim, true, lineno);
  beg += parsed.source.end;
  return emitParametricProduction(materializePythonLstring(parsed, source),
                                  std::count(source.begin(), source.begin() + parsed.source.end, '\n'), pprod_id);
}

static std::string emitParametricProduction(const std::vector<ParsedModule>& parsedstring,
                                            std::size_t nbInitialLine, size_t* pprod_id)
{
  std::string result;
  ParametricProductionPtr pprod = ParametricProduction::create();
  if(parsedstring.empty()){ 
	  pprod->append_module_type("None");
  }
  else {
	  for(std::vector<ParsedModule>::const_iterator it = parsedstring.begin();
		  it != parsedstring.end(); ++it){
			  if (it->isInsertion){
				  // in the case of production $ is only followed by a var name.
				  pprod->append_variable_module();
				  result += "," + it->rawArguments;
			  }
              else if (it->hasUnpacking) {
                  pprod->append_variable_module();
                  result += ",ParamModule((" + TOOLS(number)(it->id) + "," + it->rawArguments + "))";
              }
			  else {
				  pprod->append_module_type(it->id);
				  if (!it->arguments.empty()) {
					  const auto& args = it->arguments;
					  for(std::vector<std::string>::const_iterator itArg = args.begin(); itArg != args.end(); ++itArg){
						  if(LpyParsing::isAConstant(*itArg)){
							  pprod->append_module_value(LsysContext::current()->evaluate(*itArg));
						  }
						  else {
							  std::string m = "PackedArgs(";                                
							  if(itArg->size() > m.size() && std::string(itArg->begin(),itArg->begin()+m.size()) == m) {
								pprod->append_module_star_variable();
								result += "," + std::string(itArg->begin()+m.size(),itArg->end()-1); 
							  }
							  else {
								pprod->append_module_variable();
								result += "," + *itArg;
							  }
						  }
					  }
				  }
			  }
	  } // end for
  }
  LsysContext::current()->add_pproduction(pprod);
  size_t id = pprod->pid();
  if(pprod_id) *pprod_id = id;
  size_t nbResultLine = std::count(result.begin(),result.end(),'\n');
  std::string complementcode;
  for(;nbResultLine < nbInitialLine; ++nbResultLine) complementcode += '\n';
  result = "(" + TOOLS(number)(id) + result + complementcode+ ")";
  return result;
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
