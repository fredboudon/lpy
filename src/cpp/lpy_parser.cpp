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
#include <plantgl/tool/util_string.h>
#include <plantgl/python/extract_list.h>
#include <QtCore/QFileInfo>
#include <frameobject.h>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <variant>
#include <map>

using namespace boost::python;
TOOLS_USING_NAMESPACE
PGL_USING_NAMESPACE
LPY_USING_NAMESPACE

/*---------------------------------------------------------------------------*/

#ifdef MULTI_THREADED_LSYSTEM
#define ACQUIRE_RESSOURCE  LsysAcquirer ressource(this); 
#define RELEASE_RESSOURCE  
#else
#define ACQUIRE_RESSOURCE  
#define RELEASE_RESSOURCE
#endif

/*---------------------------------------------------------------------------*/

namespace {

// Diagnostic stream for the grammar checker. Only grammar symbols and actions
// are emitted, so embedded Python and module names need no escaping.
const char* parserTracePath()
{
    return std::getenv("LPY_PARSER_TRACE");
}

void traceParser(const char* path, const char* grammar, int lineno,
                 const std::vector<std::string>& tokens, const std::vector<std::string>& actions)
{
    if (!path || !*path) return;
    std::string record = std::string(grammar) + '\t' + std::to_string(lineno) + '\t';
    for (const auto& token : tokens) record += token + ' ';
    record += '\t';
    for (const auto& action : actions) record += action + ' ';
    record += '\n';
    if (auto* file = std::fopen(path, "ab")) {
        std::fwrite(record.data(), 1, record.size(), file);
        std::fclose(file);
    }
}

void traceBodyModules(const char* keyword, int lineno, bool wrapped, bool closed, bool hasModules)
{
    const auto path = parserTracePath();
    if (!path || !*path) return;
    std::vector<std::string> tokens{keyword};
    if (wrapped) tokens.emplace_back("(");
    if (hasModules) tokens.emplace_back("MODULE_STRING");
    if (closed) tokens.emplace_back(")");
    traceParser(path, "construct", lineno, tokens,
                {std::string(keyword) == "-->" ? "arrow" : keyword});
}

} // namespace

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
			        const std::string& pattern){
  size_t s = pattern.size();
  if (std::distance(pos,end) < s) return false;
  std::string::const_iterator res = pos+s;
  if ((std::string(pos,pos+s) == pattern)  && 
	  ( (pos==beg) || !isalnum(*(pos-1)) )  && 
	  ( (res==end) || !isalnum(*(res)) )
	 ){
	pos=res;
	return true;
  }
  else return false;
}

inline bool
has_keyword_pattern(const std::string& src,
			std::string::const_iterator& pos,
			const std::string& pattern){
 return has_keyword_pattern(pos,src.begin(),src.end(),pattern);
}

/*---------------------------------------------------------------------------*/

inline 
void ToEndline(std::string::const_iterator& _it, std::string::const_iterator _end,int& lineno){
	while( _it!=_end && (*_it)!='\n') ++_it;
    if(_it!=_end && (*_it)=='\n') { ++lineno; ++_it; }
}

inline 
void ToEndlineA(std::string::const_iterator& _it,std::string::const_iterator _end, int& lineno){
	while( _it!=_end && (*_it)!='\n' && (*_it)!='A' && (*_it)!='I' && (*_it)!='a' && (*_it)!='m' && (*_it)!='n' && (*_it)!='p' && (*_it)!='#' && (*_it)!='\'' && (*_it)!='"' ) ++_it;
    if(_it!=_end && (*_it)=='\n') 
    { 
        ++lineno; ++_it;
    }
}

#define toendline(a,b) ToEndline(a,b,lineno)
#define toendlineA(a,b) ToEndlineA(a,b,lineno)

/*---------------------------------------------------------------------------*/

inline 
bool notOnlySpace(std::string::const_iterator beg, std::string::const_iterator end){
	while( beg!=end) 
        if ( (*beg)!=' ' && (*beg)!='\t'&& (*beg)!='\n') return true;
        else ++beg;
	return false;
}

/*---------------------------------------------------------------------------*/
namespace {

using SourceIterator = std::string::const_iterator;

using ParsedModules = std::vector<std::pair<size_t, std::string>>;
std::string emitModuleList(const ParsedModules& modules);

void preserveSourceNewlines(std::string& translation, size_t sourceNewlines)
{
    const size_t generated = std::count(translation.begin(), translation.end(), '\n');
    if (generated < sourceNewlines) translation.append(sourceNewlines - generated, '\n');
}

std::string emitMakestring(const ParsedModules& modules, size_t sourceNewlines)
{
    auto translation = "AxialTree(" + emitModuleList(modules);
    preserveSourceNewlines(translation, sourceNewlines);
    return translation + ")";
}

struct ParsedParametricModule {
    size_t id;
    std::string variable;
    std::vector<std::string> arguments;
};

using ParsedParametricModules = std::vector<ParsedParametricModule>;

ParsedParametricModules readParametricArguments(const ParsedModules& modules)
{
    ParsedParametricModules result;
    result.reserve(modules.size());
    for (const auto& module : modules) {
        if (module.first == ModuleClass::GetModule->getId())
            result.push_back({module.first, module.second, {}});
        else
            result.push_back({module.first, {}, LpyParsing::parse_arguments(module.second)});
    }
    return result;
}

std::string emitParametricProduction(const ParsedParametricModules& modules, size_t sourceNewlines,
                                     size_t* productionId = nullptr);

enum class Directive {
#define LPY_DIRECTIVE(id, keyword, payload) id,
#include "lsystem_directives.inc"
#undef LPY_DIRECTIVE
};

enum class DirectivePayload {
    ColonPayload,
    ValueAfterColon,
    ValueBeforeColon,
    SectionHeader,
    LineTail,
    ModuleDeclarations,
    ModuleNames,
    NamedSource,
    AxialPayload
};

struct DirectiveSyntax {
    const char* keyword;
    DirectivePayload payload;
};

const DirectiveSyntax& directiveSyntax(Directive directive)
{
    static constexpr DirectiveSyntax syntax[] = {
#define LPY_DIRECTIVE(id, keyword, payload) {keyword, DirectivePayload::payload},
#include "lsystem_directives.inc"
#undef LPY_DIRECTIVE
    };
    return syntax[static_cast<size_t>(directive)];
}

bool matchDirective(SourceIterator& it, SourceIterator begin, SourceIterator end,
                    Directive directive)
{
    return has_keyword_pattern(it, begin, end, directiveSyntax(directive).keyword);
}

SourceIterator findDirectiveColon(SourceIterator it, SourceIterator end)
{
    while (it != end && *it != ':' && *it != '\n') ++it;
    return it;
}

SourceIterator directiveLineEnd(SourceIterator it, SourceIterator end)
{
    const auto newline = std::find(it, end, '\n');
    return newline == end ? end : newline + 1;
}

enum class DirectiveValuePosition { BeforeColon, AfterColon };

struct DirectiveLine {
    SourceIterator valueBegin;
    SourceIterator valueEnd;
    SourceIterator end;
    bool hasColon;

    std::string value() const { return std::string(valueBegin, valueEnd); }
};

DirectiveLine readDirectiveLine(SourceIterator afterKeyword, SourceIterator end,
                                DirectiveValuePosition position = DirectiveValuePosition::AfterColon)
{
    const auto colon = findDirectiveColon(afterKeyword, end);
    if (colon == end || *colon != ':')
        return {colon, colon, colon, false};

    const auto lineEnd = directiveLineEnd(colon + 1, end);
    if (position == DirectiveValuePosition::BeforeColon)
        return {afterKeyword, colon, lineEnd, true};
    return {colon + 1, lineEnd, lineEnd, true};
}

struct ImportDirective {
    std::string moduleName;
    SourceIterator end;
};

ImportDirective readImportDirective(SourceIterator afterKeyword, SourceIterator end)
{
    const auto valueBegin = afterKeyword == end ? end : afterKeyword + 1;
    const auto lineEnd = directiveLineEnd(valueBegin, end);
    return {LpyParsing::trim(std::string(valueBegin, lineEnd)), lineEnd};
}

struct SectionLine {
    SourceIterator end;
    bool warnMissingColon;
};

SectionLine readSectionLine(SourceIterator afterKeyword, SourceIterator end)
{
    auto it = afterKeyword;
    bool warnMissingColon = true;
    // Preserve the legacy warning for section lines.
    while (it != end && *it != '\n') {
        ++it;
        if (it == end || *it != ':') warnMissingColon = false;
    }
    if (it != end) ++it;
    return {it, warnMissingColon};
}

struct FileAxiom {
    ParsedModules modules;
    bool function;
};

struct ParsedFileDirective {
    using Payload = std::variant<DirectiveLine, ImportDirective, SectionLine, FileAxiom,
                                 LpyParsing::ModLineDeclaration, LpyParsing::ModNameList,
                                 std::monostate>;
    Directive kind;
    SourceIterator begin;
    SourceIterator end;
    int sourceLine;
    int nextLine;
    Payload payload;
};

DirectiveLine readFileValue(Directive id, SourceIterator afterKeyword, SourceIterator end,
                            const std::string& filename, int lineno)
{
    const auto& syntax = directiveSyntax(id);
    const bool beforeColon = syntax.payload == DirectivePayload::ValueBeforeColon;
    const bool requireValue = beforeColon || syntax.payload == DirectivePayload::ValueAfterColon;
    const auto field = readDirectiveLine(afterKeyword, end, beforeColon
                       ? DirectiveValuePosition::BeforeColon : DirectiveValuePosition::AfterColon);
    if (!field.hasColon) {
        const std::string expected = beforeColon ? "Cannot find value and ':' after " : "Cannot find ':' after ";
        LsysSyntaxError(expected + syntax.keyword, filename, lineno);
    }
    else if (requireValue && !notOnlySpace(field.valueBegin, field.valueEnd)) {
        LsysSyntaxError(std::string("Cannot find value for ") + syntax.keyword, filename, lineno);
    }
    return field;
}

ParsedFileDirective readFileDirective(Directive id, SourceIterator begin, SourceIterator afterKeyword, SourceIterator end,
                                      const std::string& filename, int lineno)
{
    const auto line = [&](SourceIterator next, ParsedFileDirective::Payload payload) {
        const bool newline = next != afterKeyword && *(next - 1) == '\n';
        return ParsedFileDirective{id, begin, next, lineno, lineno + newline, std::move(payload)};
    };
    switch (id) {
    case Directive::Axiom:
    case Directive::LowercaseAxiom: {
        auto it = findDirectiveColon(afterKeyword, end);
        if (it == end || *it != ':') {
            LsysSyntaxError("Cannot find ':' after Axiom", filename, lineno);
            return line(it, FileAxiom{{}, false});
        }
        auto modules = LpyParsing::parselstring(++it, end, '\n', lineno, true);
        if (it != end) ++it;
        const bool function = modules.empty() && it != end && (*it == '\t' || *it == ' ');
        return line(it, FileAxiom{std::move(modules), function});
    }
    case Directive::Module: {
        auto it = afterKeyword;
        auto modules = LpyParsing::parse_moddeclaration_line(it, end);
        return {id, begin, it, lineno, lineno, std::move(modules)};
    }
    case Directive::Undeclare: {
        auto it = afterKeyword;
        auto modules = LpyParsing::parse_modlist(it, end, '\n');
        return {id, begin, it, lineno, lineno, std::move(modules)};
    }
    case Directive::Pastefile:
    case Directive::Pastemodule:
    case Directive::Lpyimport: {
        auto import = readImportDirective(afterKeyword, end);
        return line(import.end, std::move(import));
    }
    case Directive::Production:
    case Directive::Decomposition:
    case Directive::Homomorphism:
    case Directive::Interpretation: {
        const auto section = readSectionLine(afterKeyword, end);
        return line(section.end, section);
    }
    case Directive::Endgroup:
    case Directive::Endlsystem:
        return line(directiveLineEnd(afterKeyword, end), std::monostate{});
    default: {
        const auto field = readFileValue(id, afterKeyword, end, filename, lineno);
        return line(field.end, field);
    }
    }
}

void applyModuleDeclarations(LsysContext& context, const LpyParsing::ModLineDeclaration& modules,
                             int lineno)
{
    int scale = ModuleClass::DEFAULT_SCALE;
    ModuleClassList inheritance;
    if(!modules.second.empty()){
        auto it = modules.second.find("scale");
        if (it != modules.second.end()) {
            scale = extract<int>(context.evaluate(it->second))();
        }
        it = modules.second.find("base");
        if (it != modules.second.end()) {
            std::string inherit = LpyParsing::removeSpaces(it->second);
            if(!inherit.empty()) {
                if (inherit[0] == '[' || inherit[0] == '('){
                    inherit.insert(inherit.begin()+1,'\'');
                    size_t len = inherit.size();
                    if (inherit[len-1] != ']' && inherit[len-1] != ')')
                        LsysError("Invalid base modules '"+it->second+"'","",lineno);
                    inherit.insert(inherit.end()-1,'\'');
                    std::string::iterator itinh = inherit.begin();
                    size_t nbelem = 0;
                    while (itinh != inherit.end()){
                        itinh = std::find<std::string::iterator>(itinh,inherit.end(),',');
                        if (itinh != inherit.end()){
                            nbelem += 1;
                            inherit.insert(itinh+1,'\'');
                            inherit.insert(itinh,'\'');
                            itinh += 2;
                        }
                    }
                    if (nbelem == 0) {
                        inherit.insert(inherit.end()-1,',');
                    }
                }
                else {
                    inherit.insert(inherit.begin(),'\'');
                    inherit.insert(inherit.begin(),'[');
                    inherit.insert(inherit.end(),'\'');
                    inherit.insert(inherit.end(),']');
                }
                std::vector<std::string> inheritedclassnames = extract_vec<std::string>(context.evaluate(inherit))();
                for(std::vector<std::string>::const_iterator iticl = inheritedclassnames.begin(); iticl != inheritedclassnames.end(); ++iticl){
                    ModuleClassPtr bsclass = ModuleClassTable::get().find(*iticl);
                    if (!bsclass) LsysError("Undefined base class '"+*iticl+"'.","",lineno);
                    inheritance.push_back(bsclass);
                }
            }
        }
    }
    for(LpyParsing::ModDeclarationList::const_iterator itmod = modules.first.begin();
         itmod != modules.first.end(); ++itmod){
        ModuleClassPtr mod;
        if(!itmod->alias){
            mod = ModuleClassTable::get().declare(itmod->name);
            context.declare(mod);
            if(!itmod->parameters.empty()){
                std::vector<std::string> args = LpyParsing::parse_arguments(itmod->parameters);
                for(std::vector<std::string>::const_iterator itarg = args.begin(); itarg != args.end(); ++itarg){
                    if(!LpyParsing::isValidVariableName(*itarg))LsysError("Invalid parameter name '"+*itarg+"'","",lineno);
                }
                mod->setParameterNames(args);
            }
            else mod->setParameterNames(std::vector<std::string>());
        }
        else {
            mod = ModuleClassTable::get().alias(itmod->name,itmod->parameters);
            context.declareAlias(itmod->name,mod);
        }
        if(scale != ModuleClass::DEFAULT_SCALE)mod->setScale(scale);
        if(!inheritance.empty())mod->setBases(inheritance);
    }
}

} // namespace

static std::pair<SourceIterator, bool>
readPythonString(SourceIterator it, SourceIterator end)
{
    const char token = *it;
    ++it;
    const bool triple = end - it >= 2 && *it == token && *(it + 1) == token;
    if (triple) it += 2;
    while (it != end) {
        if (*it == '\\') {
            ++it;
            if (it != end) ++it;
        }
        else if (*it == token &&
                 (!triple || (end - it >= 3 && *(it + 1) == token && *(it + 2) == token))) {
            it += triple ? 3 : 1;
            return {it, true};
        }
        else ++it;
    }
    return {end, false};
}

// Read up to a delimiter outside Python strings, comments and nested groups.
static std::string::const_iterator
readPythonFragment(std::string::const_iterator it,
                   std::string::const_iterator end,
                   const std::string& delimiters,
                   int lineno = -1, bool axialPattern = false)
{
    std::vector<char> closing;
    while (it != end) {
        const char token = *it;
        if (closing.empty() && delimiters.find(token) != std::string::npos)
            return it;

        switch (token) {
        case '\'':
        case '"': {
            const auto string = readPythonString(it, end);
            it = string.first;
            if (!string.second)
                LsysSyntaxError("Unterminated string in Python fragment.", "", lineno);
            continue;
        }
        case '#':
            while (it != end && *it != '\n') ++it;
            continue;
        case '(':
            closing.push_back(')');
            break;
        case '[':
            if (!axialPattern || !closing.empty()) closing.push_back(']');
            break;
        case '{':
            if (!axialPattern || !closing.empty()) closing.push_back('}');
            break;
        case ')':
        case ']':
        case '}':
            // At the top level of an LPy pattern these are module symbols.
            if (axialPattern && closing.empty() && token != ')') break;
            if (closing.empty() || closing.back() != token)
                LsysSyntaxError("Unexpected closing delimiter in Python fragment.", "", lineno);
            else closing.pop_back();
            break;
        }
        ++it;
    }
    if (!closing.empty())
        LsysSyntaxError("Unclosed delimiter in Python fragment.", "", lineno);
    return end;
}

// Keep top-level pattern symbols separate from nested Python argument delimiters.
struct ParsedContextQuery {
    std::string prefix;
    PatternString pattern;
    std::string suffix;
    size_t sourceNewlines = 0;
};

static ParsedContextQuery readContextQuery(SourceIterator keyword, SourceIterator& it,
                                           SourceIterator end, const std::string& filename, int lineno)
{
    while (it != end && (*it == ' ' || *it == '\t')) ++it;
    if (it == end || *it != '(') {
        LsysSyntaxError("Cannot find opening bracket of InContext", filename, lineno);
        it = end;
        return {};
    }

    const auto patternBegin = it + 1;
    auto close = readPythonFragment(patternBegin, end, ",)", lineno, true);
    auto parameters = close;
    const auto path = parserTracePath();
    std::vector<std::string> tokens;
    if (path && *path) {
        tokens.emplace_back(keyword, std::find_if(keyword, it, [](char c) { return c == ' ' || c == '\t'; }));
        tokens.emplace_back("(");
        if (patternBegin != close) tokens.emplace_back("PATTERN");
    }
    while (close != end && *close == ',') {
        parameters = close;
        close = readPythonFragment(close + 1, end, ",)", lineno);
        if (!tokens.empty()) {
            tokens.emplace_back(",");
            if (parameters + 1 != close) tokens.emplace_back("PYTHON_EXPRESSION");
        }
    }
    if (close == end) {
        LsysSyntaxError("Cannot find closing bracket of InContext", filename, lineno);
        it = end;
        return {};
    }
    if (parameters == close)
        LsysWarning("No parameter dictionary found in arguments.", filename, lineno);

    if (!tokens.empty()) {
        tokens.emplace_back(")");
        traceParser(path, "construct", lineno, tokens,
                    {tokens.front() == "InLeftContext" ? "left_context" : "right_context"});
    }
    it = close + 1;
    return {std::string(keyword, patternBegin),
            PatternString(std::string(patternBegin, parameters), lineno),
            std::string(parameters, close), static_cast<size_t>(std::count(keyword, parameters, '\n'))};
}

static void emitContextQuery(std::string& code, const ParsedContextQuery& query)
{
    if (query.prefix.empty()) return;
    const size_t id = PatternStringManager::get().register_pattern(query.pattern);
    auto translation = "p" + query.prefix + TOOLS(number)(id);
    preserveSourceNewlines(translation, query.sourceNewlines);
    code += translation + query.suffix + ')';
}

/*---------------------------------------------------------------------------*/
std::string::const_iterator next_token(std::string::const_iterator _it2,
									   std::string::const_iterator end,
									   bool withbrackets = true)
{
    if(_it2 != end){
		  if(*_it2 == '"'){ // skip string
			_it2++;
			while(_it2 != end && *_it2 != '"')_it2++;
			if(_it2 != end)_it2++;
		  }
		  else if(*_it2 == '\''){ // skip string
			_it2++;
			while(_it2 != end && *_it2 != '\'')_it2++;
			if(_it2 != end)_it2++;
		  }
		  else if(*_it2 == '('){ // skip expression
			int nbOpenParenthesis = 1;
			while(_it2 != end && (*_it2 != ')' || nbOpenParenthesis > 0)){
				_it2++;
				if(_it2 != end) {
					if(*_it2 == '(') ++nbOpenParenthesis;
					else if (*_it2 == ')') --nbOpenParenthesis;
					// skip strings
					else if(*_it2 == '"') { _it2++; while(_it2 != end && *_it2 != '"')_it2++; }
					else if(*_it2 == '\''){ _it2++; while(_it2 != end && *_it2 != '\'')_it2++; }
                }
			}
			if(_it2 != end)_it2++;
		  }
		 else if(withbrackets && *_it2 == '['){ // skip array
			int nbOpenBracket = 1;
			while(_it2 != end && (*_it2 != ']' || nbOpenBracket > 0)){
				_it2++;
				if(_it2 != end) {
					if(*_it2 == '[') ++nbOpenBracket;
					else if (*_it2 == ']') --nbOpenBracket;
					// skip strings
					else if(*_it2 == '"') { _it2++; while(_it2 != end && *_it2 != '"')_it2++; }
					else if(*_it2 == '\''){ _it2++; while(_it2 != end && *_it2 != '\'')_it2++; }
                }
			}
			if(_it2 != end)_it2++;
		  }
		  else if(withbrackets && *_it2 == '{'){ // skip dict
			int nbOpenBracket = 1;
			while(_it2 != end && (*_it2 != '}' || nbOpenBracket > 0)){
				_it2++;
				if(_it2 != end) {
					if(*_it2 == '{') ++nbOpenBracket;
					else if (*_it2 == '}') --nbOpenBracket;
					// skip strings
					else if(*_it2 == '"') { _it2++; while(_it2 != end && *_it2 != '"')_it2++; }
					else if(*_it2 == '\''){ _it2++; while(_it2 != end && *_it2 != '\'')_it2++; }
                }
			}
			if(_it2 != end)_it2++;
		  }
		  else _it2++;
	}
	return _it2;
}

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


namespace {

struct FilePython {
    SourceIterator begin;
    SourceIterator end;
};

struct FileRule {
    std::string source;
    int lineno;
    int section;
    int group;
    ConsiderFilterPtr filter;
};

struct FileInlineModules {
    Directive kind;
    ParsedModules modules;
    ParsedParametricModules production;
    size_t sourceNewlines;
    bool hasPayload;
    bool lineDelimited;
};

FileInlineModules readFileInlineModules(Directive kind, SourceIterator& it, SourceIterator end, int lineno)
{
    while (it != end && (*it == ' ' || *it == '\t')) ++it;
    const bool lineDelimited = it == end || *it != '(';
    if (!lineDelimited) ++it;
    const auto payload = it;
    FileInlineModules result{kind, {}, {}, 0, it != end, lineDelimited};
    if (result.hasPayload) {
        auto modules = LpyParsing::parselstring(it, end, lineDelimited ? '\n' : ')', lineno, true);
        traceBodyModules(directiveSyntax(kind).keyword, lineno, !lineDelimited, !lineDelimited && it != end,
                         !modules.empty());
        result.sourceNewlines = std::count(payload, it, '\n');
        if (kind == Directive::Makestring) result.modules = std::move(modules);
        else result.production = readParametricArguments(modules);
        if (it != end && (!lineDelimited || kind == Directive::Makestring)) ++it;
    }
    return result;
}

using FileElement = std::variant<FilePython, FileRule, ParsedFileDirective,
                                 ParsedContextQuery, FileInlineModules>;

struct FileItem {
    FileElement element;
    std::string translation;
};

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

#include <fstream>

namespace {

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
                                reported == QFileInfo(filename.c_str()).fileName().toStdString()));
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
                    if (!syntaxError) {
                        const tuple args = extract<tuple>(exception.attr("args"));
                        const std::string text = extract<std::string>(args[0]);
                        const auto prefix = reported + ':' + std::to_string(line) + ':';
                        if (text.compare(0, prefix.size(), prefix) == 0)
                            exception.attr("args") = boost::python::make_tuple(
                                original->filename + ':' + std::to_string(original->line) + ':' +
                                text.substr(prefix.size()));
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
    const std::string sourceName = filename.empty() ? "<string>" : filename;
    auto copied = source.cbegin();
    auto it = copied;
    int copiedLine = 1;
    int lineno = 1;
    while (it != source.cend()) {
        const auto start = it;
        Directive kind;
        if (*it == '%' && matchDirective(it, source.cbegin(), source.cend(), Directive::Pastefile))
            kind = Directive::Pastefile;
        else if (*it == '%' && matchDirective(it, source.cbegin(), source.cend(), Directive::Pastemodule))
            kind = Directive::Pastemodule;
        else {
            if (*it == '\n') ++lineno;
            ++it;
            continue;
        }

        const auto directive = readFileDirective(kind, start, it, source.cend(), filename, lineno);
        const auto& import = std::get<ImportDirective>(directive.payload);
        expanded.hasIncludes = true;
        expanded.append(copied, start, sourceName, copiedLine);
        if (import.moduleName.empty())
            LsysSyntaxError("invalid file to paste", filename, directive.nextLine);
        else {
            auto path = import.moduleName;
            if (kind == Directive::Pastemodule) {
                const object findPath = boost::python::import("openalea.lpy").attr("determine_lpymodule_path");
                path = boost::python::call<std::string>(findPath.ptr(), path);
            }
            const std::string includedPath = QFileInfo(path.c_str()).absoluteFilePath().toStdString();
            std::ifstream file(includedPath.c_str());
            if (!file)
                LsysSyntaxError("Cannot read included file '" + includedPath + "'.", sourceName, lineno);
            std::ostringstream contents;
            contents << file.rdbuf();
            const auto included = contents.str();
            expanded.append(included.cbegin(), included.cend(), includedPath, 1);
        }

        it = copied = directive.end;
        lineno = copiedLine = directive.nextLine;
    }
    if (expanded.hasIncludes) expanded.append(copied, source.cend(), sourceName, copiedLine);
    else expanded.text = source;
    return expanded;
}

} // namespace

void Lsystem::set(const std::string& source, std::string* pycode,
                  const boost::python::dict& parameters)
{
    ACQUIRE_RESSOURCE
    Lsystem prepared;
    const auto filename = getFilename();
    for (const auto* option : __context->options) {
        if (auto* candidate = prepared.__context->options.find(option->name))
            candidate->setSelection(option->getCurrentValueId());
    }
    prepared.__context->LsysContext::operator=(*__context);
    prepared.__context->clear();
    if (!filename.empty()) prepared.setFilename(filename);
    std::string generated;

    // A new context can reuse an existing class by name, including its parameter table.
    std::map<ModuleClassPtr, std::vector<std::string>> parametersBefore;
    for (const auto& module : __context->declaredModules())
        parametersBefore.emplace(module, module->getParameterNames());
    for (const auto& module : ModuleClass::getPredefinedClasses())
        parametersBefore.emplace(module, module->getParameterNames());

    try {
        prepared.prepareModel(source, pycode ? &generated : nullptr, parameters, *this);
    }
    catch (...) {
        PyObject* type;
        PyObject* value;
        PyObject* traceback;
        PyErr_Fetch(&type, &value, &traceback);
        for (const auto& item : parametersBefore) item.first->setParameterNames(item.second);
        prepared.__context.reset();
        PyErr_Restore(type, value, traceback);
        throw;
    }

    const bool wasCurrent = __context->isCurrent();
    if (wasCurrent) __context->done();
    auto previousContext = std::exchange(__context, std::move(prepared.__context));
    __rules.swap(prepared.__rules);
    std::swap(__axiom, prepared.__axiom);
    __max_derivation = prepared.__max_derivation;
    __decomposition_max_depth = prepared.__decomposition_max_depth;
    __interpretation_max_depth = prepared.__interpretation_max_depth;
    __currentGroup = 0;
    __lastcomputedscene = PGL(ScenePtr)();
    __newrules = true;
    if (wasCurrent) __context->makeCurrent();
    if (pycode) pycode->swap(generated);
    RELEASE_RESSOURCE
}

void Lsystem::prepareModel(const std::string& _rules, std::string* pycode,
                           const boost::python::dict& parameters, Lsystem& owner)
{
    const std::string sourceFilename = getFilename();
    const std::string filename = getShortFilename();
    reference_existing_object::apply<Lsystem*>::type converter;
    __context->setObject("__lsystem__", object(handle<>(converter(&owner))));
  int lineno = 1;
  auto expanded = expandPastedSources(_rules, sourceFilename);
  const auto compiledFilename = expanded.hasIncludes
      ? (sourceFilename.empty() ? "<string>" : sourceFilename) + " [LPy expanded]"
      : sourceFilename;
#ifndef _WIN32
  expanded.text.erase(std::remove(expanded.text.begin(), expanded.text.end(), WindowSpecificEndline),
                      expanded.text.end());
#endif
  const auto& rules = expanded.text;
  try {

  ContextMaintainer m(__context.get());

  std::string::const_iterator begcode = rules.begin();
  std::string::const_iterator _it = begcode;
  std::string::const_iterator endcode = rules.end();
  std::string::const_iterator endpycode = endcode;
  std::string::const_iterator _it2 = _it;
  std::string::const_iterator beg = rules.begin();
  bool inmodulecode = false;
  std::string modulecode;
  std::string rule;
  std::string addedcode;
  int axiom_lineno;
  bool axiom_is_function = false;
  int max_derivation_lineno = -1;
  int decomposition_max_depth_lineno = -1;
  int homomorphism_max_depth_lineno = -1;
  int omode = -1;
  int mode = -1;
  lineno = 1;
  int group = 0;
  ConsiderFilterPtr currentConsider;
  // Retrieve of lpy format version
  float lpyversion = LpyParsing::getFormatVersion(_it2,begcode,endpycode);
  if (!LpyParsing::isSupportedFormat(lpyversion)){
	  std::stringstream stream;
	  stream << "Not supported lpy format : " << lpyversion << ". Supported = " << LpyParsing::LPY_FORMAT_VERSION << ".";
	  LsysError(stream.str(),filename,0);
  }
  // version has been found. lineno should be increment.
  else if (_it != _it2) { _it = _it2; ++lineno; }
  
  //  context initialisation
  size_t initpos = __context->__initialiseFrom(rules, compiledFilename);
  if (len(parameters) > 0){
	  __context->updateNamespace(parameters);
  }

  if (initpos != std::string::npos) endpycode = rules.begin()+initpos;

  const auto applyFileDirective = [&](const ParsedFileDirective& directive, std::string& code) {
    _it = directive.end;
    lineno = directive.nextLine;
    const auto comment = [&](const char* prefix = "# ") {
        code += prefix + std::string(directive.begin, directive.end);
    };
    switch (directive.kind) {
    case Directive::Axiom:
    case Directive::LowercaseAxiom: {
        const auto& axiom = std::get<FileAxiom>(directive.payload);
        axiom_lineno = directive.sourceLine;
        if (axiom.function) {
            code += "def " + LsysContext::AxiomVariable + "() :\n";
            axiom_is_function = true;
        }
        else code += LsysContext::AxiomVariable + " = " + emitModuleList(axiom.modules) + '\n';
        break;
    }
    case Directive::Module: {
        const auto& modules = std::get<LpyParsing::ModLineDeclaration>(directive.payload);
        applyModuleDeclarations(*__context, modules, directive.sourceLine);
        for (const auto& module : modules.first) {
            if (&module != &modules.first.front()) code += " ; ";
            if (LpyParsing::isValidVariableName(module.name))
                code += module.name + " = ModuleClass.get('" + module.name + "')";
        }
        comment(" # ");
        break;
    }
    case Directive::Undeclare:
        comment(" # ");
        for (const auto& name : std::get<LpyParsing::ModNameList>(directive.payload)) {
            const auto module = ModuleClassTable::get().find(name);
            if (module) __context->undeclare(module);
            else LsysError("Cannot undeclare a not declared module", filename, lineno);
        }
        break;
    case Directive::Lpyimport: {
        const auto& import = std::get<ImportDirective>(directive.payload);
        if (import.moduleName.empty()) LsysParserSyntaxError("invalid module to import");
        else addSubLsystem(import.moduleName + ".lpy");
        comment();
        break;
    }
    case Directive::DerivationLength:
        max_derivation_lineno = directive.sourceLine;
        code += LsysContext::DerivationLengthVariable + " = " + std::get<DirectiveLine>(directive.payload).value();
        break;
    case Directive::MaximumDepth: {
        const bool decomposition = mode == 1;
        (decomposition ? decomposition_max_depth_lineno : homomorphism_max_depth_lineno) = directive.sourceLine;
        const auto& variable = decomposition ? LsysContext::DecompositionMaxDepthVariable
                                             : LsysContext::HomomorphismMaxDepthVariable;
        code += variable + " = " + std::get<DirectiveLine>(directive.payload).value();
        break;
    }
    case Directive::Group: {
        group = __context->readInt(std::get<DirectiveLine>(directive.payload).value());
        if (group < 0)
            LsysError("Invalid value for group : " + TOOLS(number)(group) + '.', filename, directive.sourceLine);
        comment();
        break;
    }
    case Directive::Consider:
    case Directive::Ignore: {
        const bool ignore = directive.kind == Directive::Ignore;
        const auto& field = std::get<DirectiveLine>(directive.payload);
        if (field.valueBegin == endpycode) {
            if (mode == -1)
                LsysParserSyntaxError(std::string("Cannot find value for ") + directiveSyntax(directive.kind).keyword);
            else currentConsider = ConsiderFilterPtr();
        }
        else if (ignore && mode != -1)
            currentConsider = ConsiderFilter::ignore(std::string(field.valueBegin, field.valueEnd - 1));
        else if (ignore) currentConsider = ConsiderFilter::ignore(field.value());
        else currentConsider = ConsiderFilter::consider(field.value());
        comment();
        break;
    }
    case Directive::Production:
    case Directive::Decomposition:
    case Directive::Homomorphism:
    case Directive::Interpretation:
        if (std::get<SectionLine>(directive.payload).warnMissingColon)
            LsysWarning("Colon missing.", filename, directive.sourceLine);
        comment(directive.kind == Directive::Decomposition ? "#" : "# ");
        mode = directive.kind == Directive::Production ? 0
             : directive.kind == Directive::Decomposition ? 1 : 2;
        beg = _it;
        break;
    case Directive::Endgroup:
        comment();
        group = 0;
        beg = _it;
        break;
    case Directive::Endlsystem:
        comment();
        mode = -1;
        beg = _it;
        break;
    default:
        break;
    }
  };

  std::vector<FileItem> file;
  // Apply each element as it is read, so declarations and imports are visible to
  // the parser when it resolves the modules in the next element.
  const auto processItem = [&](FileElement element) {
    file.push_back({std::move(element), {}});
    auto& entry = file.back();
    const auto& parsed = entry.element;
    auto& code = entry.translation;
    if (std::holds_alternative<FilePython>(parsed)) return;
    if (const auto* rule = std::get_if<FileRule>(&parsed)) {
        auto& compiled = __addRule(rule->source, rule->section, rule->group, rule->lineno, rule->filter);
        code += compiled.getCoreCode();
        addedcode += compiled.getCallerCode();
    }
    else if (const auto* directive = std::get_if<ParsedFileDirective>(&parsed)) {
        applyFileDirective(*directive, code);
    }
    else if (const auto* query = std::get_if<ParsedContextQuery>(&parsed)) {
        emitContextQuery(code, *query);
    }
    else {
        const auto& modules = std::get<FileInlineModules>(parsed);
        if (modules.kind == Directive::Makestring) {
            code += modules.hasPayload ? emitMakestring(modules.modules, modules.sourceNewlines)
                                       : "AxialTree()";
            if (modules.lineDelimited) code += '\n';
        }
        else {
            if (modules.kind == Directive::Produce) code += "return ";
            code += "pproduce";
            if (modules.hasPayload)
                code += emitParametricProduction(modules.production, modules.sourceNewlines);
        }
    }
  };

  const auto processPython = [&](SourceIterator start, SourceIterator end) {
    if (start != end) processItem(FilePython{start, end});
  };

  const auto processRule = [&] {
    const int sourceLine = lineno - std::count(rule.begin(), rule.end(), '\n');
    processItem(FileRule{std::move(rule), sourceLine, mode, group, currentConsider});
    rule.clear();
  };

  const auto processFileDirective = [&](Directive id) {
    processItem(readFileDirective(id, _it2, _it, endpycode, filename, lineno));
  };

  const auto processInlineModules = [&](Directive id) {
    processPython(beg, _it2);
    processItem(readFileInlineModules(id, _it, endpycode, lineno));
    beg = _it;
    toendlineA(_it, endpycode);
  };

  while(_it!=endpycode){
	// printf("******'%c' %i\n",*_it,std::distance(begcode,_it));
	switch(mode){
	case -1:
	  {
		switch(*_it){
	    case '#':
			while(_it != endpycode && *_it != '\n')++_it;
			break;
	    case '\'':
			++_it;
			while(_it != endpycode && *_it != '\'')++_it;
			if (_it != endpycode) ++_it;
			break;
	    case '"':
			++_it;
			while(_it != endpycode && *_it != '"')++_it;
			if (_it != endpycode) ++_it;
			break;
		case 'a':
		case 'A':
		  _it2 = _it;
		  if((matchDirective(_it, begcode, endpycode, Directive::Axiom) ||
                  matchDirective(_it, begcode, endpycode, Directive::LowercaseAxiom)) &&
			 (_it2 == rules.begin() || *(_it2-1) == '\n')){
            processPython(beg, _it2);
            processFileDirective(*_it2 == 'A' ? Directive::Axiom : Directive::LowercaseAxiom);
            beg = _it;
		  }
          else {if(_it!=endpycode)++_it; toendlineA(_it,endpycode); }
		  break;
		case 'n':
		  _it2 = _it;
          if(matchDirective(_it,begcode,endpycode,Directive::Nproduce)){
            processInlineModules(Directive::Nproduce);
		  }
          else {if(_it!=endpycode)++_it; toendlineA(_it,endpycode); }
		  break;
		case 'm':
		  _it2 = _it;
          if(matchDirective(_it,begcode,endpycode,Directive::Module)){
            processPython(beg, _it2);
            processFileDirective(Directive::Module);
            beg = _it;
            toendlineA(_it,endpycode);
		  }
		  else if(matchDirective(_it,begcode,endpycode,Directive::Makestring)){
            processInlineModules(Directive::Makestring);
		  }
          else {if(_it!=endpycode)++_it; toendlineA(_it,endpycode); }
		  break;
		case 'u':
		  _it2 = _it;
          if(matchDirective(_it,begcode,endpycode,Directive::Undeclare)){
            processPython(beg, _it2);
            processFileDirective(Directive::Undeclare);
            beg = _it;
            toendlineA(_it,endpycode);
		  }
          else {if(_it!=endpycode)++_it; toendlineA(_it,endpycode); }
		  break;
		case 'p':
		  _it2 = _it;
		  if(matchDirective(_it,begcode,endpycode,Directive::Production)){
            processPython(beg, _it2);
            processFileDirective(Directive::Production);
		  }
		  else if(matchDirective(_it,begcode,endpycode,Directive::Produce)){
            processInlineModules(Directive::Produce);
		  }
		  else { if(_it!=endpycode)++_it; toendlineA(_it,endpycode); }
		  break;
		case 'd':
		  _it2 = _it;
		  if(matchDirective(_it,begcode,endpycode,Directive::DerivationLength)){
            processPython(beg, _it2);
            processFileDirective(Directive::DerivationLength);
            beg = _it;
		  }
		  else toendlineA(_it,endpycode);
		  break;
		case 'l':
		  _it2 = _it;
		  if(matchDirective(_it,begcode,endpycode,Directive::Lpyimport)){
            processPython(beg, _it2);
            processFileDirective(Directive::Lpyimport);
            beg = _it;
		  }
		  else toendlineA(_it,endpycode);
		  break;
		case 'c':
		  _it2 = _it;
		  if(matchDirective(_it,begcode,endpycode,Directive::Consider)){
            processPython(beg, _it2);
            processFileDirective(Directive::Consider);
            beg = _it;
		  }
		  else toendlineA(_it,endpycode);
		  break;
		case 'e':
          _it2 = _it;
		  if(matchDirective(_it,begcode,endpycode,Directive::Endlsystem)){
            LsysParserSyntaxError("endlsystem found before production statement.");
		  }
          else toendlineA(_it,endpycode);
		  break;
		case 'i':
		  _it2 = _it;
		  if(matchDirective(_it,begcode,endpycode,Directive::Ignore)){
            processPython(beg, _it2);
            processFileDirective(Directive::Ignore);
            beg = _it;
		  }
		  else toendlineA(_it,endpycode);
		  break;
		case 'I': // python comments before rules
		  _it2 = _it;
			if (has_keyword_pattern(_it,begcode,endpycode,"InLeftContext") || has_keyword_pattern(_it,begcode,endpycode,"InRightContext")){
                processPython(beg, _it2);
                processItem(readContextQuery(_it2, _it, endpycode, filename, lineno));
                lineno += std::count(_it2, _it, '\n');
                beg = _it;
			}
			else { if(_it!=endpycode)++_it; toendlineA(_it,endpycode); }
		  break;
		default:
		  toendlineA(_it,endpycode);
		  break;
		}
	  }
	  break;
	case 0:
	case 1:
	case 2:
		switch(*_it){
		case 'e':
          _it2 = _it;
		  if(matchDirective(_it,begcode,endpycode,Directive::Endlsystem)){
            if (!rule.empty()) {
                processRule();
            }
            processFileDirective(Directive::Endlsystem);
		  }
		  else if(matchDirective(_it,begcode,endpycode,Directive::Endgroup)){
            if (!rule.empty()) {
                processRule();
            }
            processFileDirective(Directive::Endgroup);
		  }
		  else {
			if(!rule.empty()){
              processRule();
			}
			beg = _it;
			toendline(_it,endpycode);
			rule += std::string(beg,_it);
		  }
		  break;
		case 'd':
		  if(!rule.empty()){
              processRule();
		  }
		  _it2 = _it;
		  if(mode == 0 && matchDirective(_it,begcode,endpycode,Directive::DerivationLength)){
            processFileDirective(Directive::DerivationLength);
		  }
		  else if(matchDirective(_it,begcode,endpycode,Directive::Decomposition)){
            processFileDirective(Directive::Decomposition);
		  }
		  else if(has_keyword_pattern(_it,begcode,endpycode,"def")){
			mode = -1;
			beg = _it2;
            LsysParserWarning("a python function is declared inside production section. Switching to python mode.");
		  }
		  else {
			beg = _it;
			toendline(_it,endpycode);
			rule += std::string(beg,_it);
		  }
		  break;
		case 'h':
		  if(!rule.empty()){
            processRule();
		  }
		  _it2 = _it;
          if(matchDirective(_it,begcode,endpycode,Directive::Homomorphism)){
            processFileDirective(Directive::Homomorphism);
		  }
		  else {
			beg = _it;
			toendline(_it,endpycode);
			rule += std::string(beg,_it);
		  }
		  break;
		case 'g':
		  if(!rule.empty()){
              processRule();
		  }
		  _it2 = _it;
		  if(matchDirective(_it,begcode,endpycode,Directive::Group)){
            processFileDirective(Directive::Group);
		  }
		  else {
			beg = _it;
			toendline(_it,endpycode);
			rule += std::string(beg,_it);
		  }
		  break;
		case 'p':
		  if(!rule.empty()){
            processRule();
		  }
		  _it2 = _it;
		  if(matchDirective(_it,begcode,endpycode,Directive::Production)){
            processFileDirective(Directive::Production);
		  }
		  else {
			beg = _it;
			toendline(_it,endpycode);
			rule += std::string(beg,_it);
		  }
		  break;
		case 'm':
		  if(!rule.empty()){
            processRule();
		  }
		  _it2 = _it;
		  if((mode == 1||mode == 2) && matchDirective(_it,begcode,endpycode,Directive::MaximumDepth)){
            processFileDirective(Directive::MaximumDepth);
		  }
		  else {
			beg = _it;
			toendline(_it,endpycode);
			rule += std::string(beg,_it);
		  }
		  break;
		case 'c':
		  if(!rule.empty()){
            processRule();
		  }
		  _it2 = _it;
		  if(matchDirective(_it,begcode,endpycode,Directive::Consider)){
            processFileDirective(Directive::Consider);
		  }
		  else {
			beg = _it;
			toendline(_it,endpycode);
			rule += std::string(beg,_it);
		  }
		  break;
		case 'i':
		  if(!rule.empty()){
            processRule();
		  }
		  _it2 = _it;
		  if(matchDirective(_it,begcode,endpycode,Directive::Ignore)){
            processFileDirective(Directive::Ignore);
		  }
		  if(matchDirective(_it,begcode,endpycode,Directive::Interpretation)){
            processFileDirective(Directive::Interpretation);
		  }
		  else {
			beg = _it;
			toendline(_it,endpycode);
			rule += std::string(beg,_it);
		  }
		  break;
		case '#': // python comments before rules
		  if(!rule.empty()){
            processRule();
		  }
		  beg = _it;
		  toendline(_it,endpycode);
		  processPython(beg, _it);
		  break;
		case ' ':
		case '\t':
		  if(rule.empty())
              LsysParserSyntaxError("IndentationError: unexpected indent.");
		  beg = _it;
		  toendline(_it,endpycode);
		  rule += std::string(beg,_it);
		  break;
#ifndef _WIN32
		case WindowSpecificEndline: // Window end line style
#endif
		case '\n':		  
		  if(!rule.empty()){
			  beg = _it;
			  size_t newlineno = lineno;
			  while(_it != endpycode && *_it == '\n') {++newlineno; ++_it; }
			  if (_it != endpycode && (*_it == ' ' || *_it == '\t')){
				  LsysParserWarning("IndentationWarning: missing indent.");
				  rule +=  std::string(beg,_it); 
			  }
			  else { 
				processRule();
				processPython(beg, _it);
			  }
			  lineno = newlineno;
		  }
		  else { processPython(_it, _it + 1); ++lineno; ++_it; }
          // std::cerr << lineno << ':' << std::distance<std::string::const_iterator>(rules.begin(),_it)  << std::endl;
          break;
		default:
		  if(!rule.empty()){
            processRule();
		  }
		  beg = _it;
		  toendline(_it,endpycode);
		  rule += std::string(beg,_it);
		  break;
		}
	  break;
	case 3:
	  if(_it != endpycode)processPython(_it, endpycode);
	  _it = endpycode;
	default:
	  break;
	}
  }
  if(!rule.empty()){
    processRule();
  }
  if (mode == -1)
   processPython(beg, _it);
  std::string code;
  for (const auto& item : file) {
      if (const auto* python = std::get_if<FilePython>(&item.element))
          code.append(python->begin, python->end);
      else code += item.translation;
  }
  if (!addedcode.empty())
	code+='\n'+addedcode;
  if(pycode) *pycode = code;
  // printf("%s",code.c_str());
  __context->compileSource(code, compiledFilename);
  __importPyFunctions();
  if (__context->hasObject(LsysContext::AxiomVariable)){
      if (!axiom_is_function){
          try
          { __axiom = AxialTree(extract<boost::python::list>(__context->getObject(LsysContext::AxiomVariable))); }
          catch(error_already_set const &)
          { 
		      PyErr_Clear();
              LsysError("Axiom has an invalid value.",filename,axiom_lineno); 
          }
      }
      else {
          // Execute function axiom
           __context->func(LsysContext::AxiomVariable);
           __axiom =  __context->get_nproduction();
           __context->reset_nproduction();
      }
  }
  if (__context->hasObject(LsysContext::DerivationLengthVariable)){
      try
      { __max_derivation = extract<int>(__context->getObject(LsysContext::DerivationLengthVariable)); }
      catch(error_already_set const &)
      { 
          PyErr_Clear();
          extract<float> t(__context->getObject(LsysContext::DerivationLengthVariable));
          if (t.check()) {
              __max_derivation = (int)t();
              LsysWarning("Floating point value is given for derivation Length. Rounding.",filename,max_derivation_lineno); 
          }
          else LsysError("Derivation Length has an invalid value.",filename,max_derivation_lineno); 
      }
  }
  if (__context->hasObject(LsysContext::DecompositionMaxDepthVariable)){
      try
      { __decomposition_max_depth = extract<int>(__context->getObject(LsysContext::DecompositionMaxDepthVariable)); }
      catch(error_already_set const &)
      { 
          PyErr_Clear();
          extract<float> t(__context->getObject(LsysContext::DecompositionMaxDepthVariable));
          if (t.check()) {
              __decomposition_max_depth = (int)t();
              LsysWarning("Floating point value is given for decomposition maximum length. Rounding.",filename,decomposition_max_depth_lineno); 
          }
          else LsysError("Decomposition maximum length has an invalid value.",filename,decomposition_max_depth_lineno); 
      }
  }
  if (__context->hasObject(LsysContext::HomomorphismMaxDepthVariable)){
      try
      { __interpretation_max_depth = extract<int>(__context->getObject(LsysContext::HomomorphismMaxDepthVariable)); }
      catch(error_already_set const &)
      { 
          PyErr_Clear();
          extract<float> t(__context->getObject(LsysContext::HomomorphismMaxDepthVariable));
          if (t.check()) {
              __interpretation_max_depth = (int)t();
              LsysWarning("Floating point value is given for homomorphism maximum length. Rounding.",filename,homomorphism_max_depth_lineno); 
          }
          else LsysError("Homomorphism maximum length has an invalid value.",filename,homomorphism_max_depth_lineno); 
      }
  }
  __context->check_init_functions();

  if (__context->axiomDecompositionEnabled())
    __axiom = __decompose(__axiom);

  }
  catch (const error_already_set&) {
      if (expanded.hasIncludes) remapIncludedSourceError(expanded, sourceFilename, compiledFilename, true);
      throw;
  }
  if (expanded.hasIncludes) {
      ExpandedSource sourceMap;
      sourceMap.origins = std::move(expanded.origins);
      __context->__remapSourceError = [sourceMap = std::move(sourceMap), sourceFilename, compiledFilename] {
          remapIncludedSourceError(sourceMap, sourceFilename, compiledFilename, false);
      };
  }
}

/*---------------------------------------------------------------------------*/

namespace {

struct RuleHeader {
    std::string predecessor;
    std::string leftContext;
    std::string newLeftContext;
    std::string rightContext;
    std::string newRightContext;
    std::string::const_iterator body;
    bool arrow = false;
    bool isStatic = false;
};

using RuleHeaderField = std::string RuleHeader::*;

struct RuleHeaderProduction {
    std::initializer_list<const char*> separators;
    std::initializer_list<RuleHeaderField> fields;
};

const RuleHeaderProduction ruleHeaderProductions[] = {
#include "rule_header_productions.inc"
};

RuleHeader readRuleHeader(const std::string& rule, int lineno)
{
    RuleHeader header;
    const auto end = rule.end();
    header.body = end;
    auto section = rule.begin();
    auto it = section;
    std::vector<std::string> separators;
    std::vector<std::string> patterns;
    const std::string staticArrow = "-static->";
    const std::string staticMarker = "@static";

    while (it != end) {
        const auto offset = it - rule.begin();
        if (*it == ':') {
            header.body = it + 1;
            auto marker = header.body;
            while (marker != end && (*marker == ' ' || *marker == '\t')) ++marker;
            if (rule.compare(marker - rule.begin(), staticMarker.size(), staticMarker) == 0) {
                header.body = marker + staticMarker.size();
                header.isStatic = true;
            }
            break;
        }
        if (*it == '-' && (it == rule.begin() || *(it - 1) != '-')) {
            if (rule.compare(offset, 3, "-->") == 0) {
                header.body = it + 3;
                header.arrow = true;
                break;
            }
            if (rule.compare(offset, staticArrow.size(), staticArrow) == 0) {
                header.body = it + staticArrow.size();
                header.arrow = true;
                header.isStatic = true;
                break;
            }
        }
        if (*it == '(') {
            it = readPythonFragment(it + 1, end, ")", lineno);
            if (it != end) ++it;
            continue;
        }
        if (*it != '<' && *it != '>') {
            it = next_token(it, end, false);
            continue;
        }

        const char separator = *it;
        const bool doubled = it + 1 != end && *(it + 1) == separator;
        patterns.emplace_back(section, it);
        separators.emplace_back(doubled ? 2 : 1, separator);
        it += doubled ? 2 : 1;
        section = it;
    }

    if (it == end) {
        LsysError("Ill-formed Rule : unfound delimiter ':' in " + rule, "", lineno);
        return header;
    }

    patterns.emplace_back(section, it);
    for (const auto& production : ruleHeaderProductions) {
        if (!std::equal(separators.begin(), separators.end(),
                        production.separators.begin(), production.separators.end()))
            continue;
        auto pattern = patterns.begin();
        for (const auto field : production.fields)
            header.*field = std::move(*pattern++);
        if (header.predecessor.empty())
            LsysError("Ill-formed Rule Header : No Predecessor found : " + rule, "", lineno);
        return header;
    }
    LsysError("Ill-formed Rule Header : " + rule, "", lineno);
    return header;
}

} // namespace

namespace {

enum class RuleBodyKind {
#define LPY_RULE_BODY(kind, keyword, payload) kind,
#include "rule_body_syntax.inc"
#undef LPY_RULE_BODY
};
enum class RuleBodyPayload { InlineModules, ModuleString, ContextQuery };

struct RuleBodySyntax {
    RuleBodyKind kind;
    std::string keyword;
    RuleBodyPayload payload;
};

const RuleBodySyntax* matchRuleBodyConstruct(SourceIterator& it, SourceIterator begin, SourceIterator end)
{
    static const RuleBodySyntax constructs[] = {
#define LPY_RULE_BODY(kind, keyword, payload) {RuleBodyKind::kind, keyword, RuleBodyPayload::payload},
#include "rule_body_syntax.inc"
#undef LPY_RULE_BODY
    };
    const auto identifier = [](char c) {
        return c == '_' || isalnum(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 128;
    };
    for (const auto& syntax : constructs) {
        if (*it != syntax.keyword.front() || end - it < syntax.keyword.size())
            continue;
        const auto after = it + syntax.keyword.size();
        if (syntax.kind != RuleBodyKind::Arrow &&
            ((it != begin && identifier(*(it - 1))) || (after != end && identifier(*after))))
            continue;
        if (std::equal(it, after, syntax.keyword.begin())) {
            it = after;
            return &syntax;
        }
    }
    return nullptr;
}

struct ParsedRuleMakestring {
    ParsedModules modules;
    size_t sourceNewlines;
};

struct ParsedRuleProduction {
    RuleBodyKind kind;
    ParsedParametricModules modules;
    size_t sourceNewlines;
};

} // namespace

LPY_BEGIN_NAMESPACE

struct ParsedRuleBody {
    using Part = std::variant<std::string, ParsedRuleMakestring, ParsedRuleProduction, ParsedContextQuery>;
    std::vector<Part> parts;
};

LPY_END_NAMESPACE

namespace {

std::shared_ptr<const ParsedRuleBody> readRuleBody(const std::string& source, int lineno)
{
    auto body = std::make_shared<ParsedRuleBody>();
    const auto begin = source.cbegin();
    const auto end = source.cend();
    auto copied = begin;
    auto it = begin;
    int lineOffset = 0;
    while (it != end) {
        if (*it == '\n') {
            ++lineOffset;
            ++it;
            continue;
        }
        if (*it == '#') {
            it = std::find(it, end, '\n');
            continue;
        }
        if (*it == '\'' || *it == '"') {
            const auto endString = readPythonString(it, end).first;
            lineOffset += std::count(it, endString, '\n');
            it = endString;
            continue;
        }

        const auto start = it;
        const auto* syntax = matchRuleBodyConstruct(it, begin, end);
        if (!syntax) {
            ++it;
            continue;
        }

        if (copied != start) body->parts.emplace_back(std::string(copied, start));
        const int sourceLine = lineno == -1 ? lineno : lineno + lineOffset;
        if (syntax->payload == RuleBodyPayload::ContextQuery) {
            body->parts.emplace_back(readContextQuery(start, it, end, "", sourceLine));
        }
        else {
            char delimiter = '\n';
            if (syntax->payload == RuleBodyPayload::ModuleString) {
                while (it != end && (*it == ' ' || *it == '\t')) ++it;
                if (it != end && *it == '(') {
                    delimiter = ')';
                    ++it;
                }
            }
            const auto payload = it;
            auto modules = LpyParsing::parselstring(it, end, delimiter, sourceLine, true);
            traceBodyModules(syntax->keyword.c_str(), sourceLine, delimiter == ')',
                             delimiter == ')' && it != end, !modules.empty());
            const size_t sourceNewlines = std::count(payload, it, '\n');
            if (syntax->kind == RuleBodyKind::Makestring)
                body->parts.emplace_back(ParsedRuleMakestring{std::move(modules), sourceNewlines});
            else
                body->parts.emplace_back(ParsedRuleProduction{
                    syntax->kind, readParametricArguments(modules), sourceNewlines});
            if (delimiter == ')' && it != end) ++it;
        }
        lineOffset += std::count(start, it, '\n');
        copied = it;
    }
    if (copied != end) body->parts.emplace_back(std::string(copied, end));
    return body;
}

} // namespace

void LsysRule::set(const std::string& rule)
{
  const RuleHeader header = readRuleHeader(rule, lineno);
  __codelength = std::count(rule.begin(), rule.end(), '\n');
  __predecessor = PatternString(header.predecessor, lineno);
  if (!header.leftContext.empty()) __leftcontext = PatternString(header.leftContext, lineno);
  if (!header.newLeftContext.empty()) __newleftcontext = PatternString(header.newLeftContext, lineno);
  if (!header.rightContext.empty()) __rightcontext = PatternString(header.rightContext, lineno);
  if (!header.newRightContext.empty()) __newrightcontext = PatternString(header.newRightContext, lineno);
  __definition.assign(header.body, rule.end());
  if (header.arrow) __definition.insert(0, " --> ");
  __parsedBody = readRuleBody(__definition, lineno);
  __hasquery = __predecessor.hasRequestModule()
			|| __newleftcontext.hasRequestModule()
			|| __leftcontext.hasRequestModule()
			|| __newrightcontext.hasRequestModule()
			|| __rightcontext.hasRequestModule();
  // check variables
  if (header.isStatic) setStatic();
  else {
	if (LsysContext::current()->optimizationLevel >= 2)
		keepOnlyRelevantVariables();
	parseParameters();
  }
}

std::string LsysRule::getCoreCode()
{
  std::stringstream res;
  std::string definition;
  if (__parsedBody) {
      for (const auto& part : __parsedBody->parts) {
          if (const auto* python = std::get_if<std::string>(&part)) {
              definition += *python;
          }
          else if (const auto* query = std::get_if<ParsedContextQuery>(&part)) {
              emitContextQuery(definition, *query);
          }
          else if (const auto* modules = std::get_if<ParsedRuleMakestring>(&part)) {
              definition += emitMakestring(modules->modules, modules->sourceNewlines);
          }
          else {
              const auto& production = std::get<ParsedRuleProduction>(part);
              if (production.kind != RuleBodyKind::Nproduce) definition += "return ";
              size_t id;
              definition += "pproduce" +
                            emitParametricProduction(production.modules, production.sourceNewlines, &id);
              if (production.kind == RuleBodyKind::Arrow &&
                  LsysContext::current()->optimizationLevel >= 1 &&
                  !ParametricProduction::get(id)->hasArgs())
                  setStatic();
          }
      }
  }
  if(definition.empty()) res << "\t\tpass\n";
  else {
	res << definition;
	if (__definition.back() != '\t' && __definition.back() != '\n') res << "\n";
  }
  std::stringstream head;
  head << "def " << functionName() << "(";

  if(__prefix == 'h' && LsysContext::current()->turtle_in_interpretation && !__isStatic){ head << "turtle," ; } 
  if(!__formalparameters.empty())
    for(std::vector<std::string>::const_iterator _it = __formalparameters.begin();
    _it != __formalparameters.end(); ++_it){
	     if(_it != __formalparameters.begin()) 
            head << ',';
	    head << *_it;
  }
  head << ") :"; //  #" << name() << "\n";
  return head.str() + res.str();
}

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
  const auto modules = parselstring(beg, endpos, delim, lineno, true);
  if (nbModules) *nbModules = modules.size();
  return emitModuleList(modules);
}

std::string LpyParsing::lstring2pyparam(std::string::const_iterator& beg,
                                       std::string::const_iterator endpos,
                                       char delim, int lineno, size_t* productionId)
{
  const auto start = beg;
  const auto modules = parselstring(beg, endpos, delim, lineno, true);
  return emitParametricProduction(readParametricArguments(modules),
                                  std::count(start, beg, '\n'), productionId);
}

namespace {

std::string emitModuleList(const ParsedModules& parsedstring)
{
  std::string result("[");
  bool first = true;
  for(std::vector<std::pair<size_t,std::string> >::const_iterator it = parsedstring.begin();
	  it != parsedstring.end(); ++it){
		if(!first) result += ",";
		else first = false;
		if (it->first == ModuleClass::GetModule->getId()){
			result += it->second;
		}
		else {
			std::string mod_id = TOOLS(number)(it->first);
			bool has_arg = (it->second.size() > 0);
			if (has_arg) result += "(";
			result += mod_id;
			if (has_arg) result += ","+it->second+")";
		}
  } // end for
  result += "]";
  return result;
}

std::string emitParametricProduction(const ParsedParametricModules& modules, size_t nbInitialLine,
                                     size_t* pprod_id)
{
  std::string result;
  ParametricProductionPtr pprod = ParametricProduction::create();
  if (modules.empty()) pprod->append_module_type("None");
  for (const auto& module : modules) {
      if (module.id == ModuleClass::GetModule->getId()) {
          pprod->append_variable_module();
          result += "," + module.variable;
          continue;
      }
      pprod->append_module_type(module.id);
      const std::string unpacking = "PackedArgs(";
      for (const auto& arg : module.arguments) {
          if (LpyParsing::isAConstant(arg)) {
              pprod->append_module_value(LsysContext::current()->evaluate(arg));
          }
          else if (arg.size() > unpacking.size() && arg.compare(0, unpacking.size(), unpacking) == 0) {
              pprod->append_module_star_variable();
              result += "," + arg.substr(unpacking.size(), arg.size() - unpacking.size() - 1);
          }
          else {
              pprod->append_module_variable();
              result += "," + arg;
          }
      }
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


} // namespace

/*---------------------------------------------------------------------------*/


namespace {

enum class ModuleStringMode { Production, Pattern };
enum class ModuleToken { Module, GetModule, Surface };
enum class ModuleLookahead { End, Arguments, Other };
enum class ModuleSyntax { Bare, WithArguments, Variable, Capture, Surface };

constexpr ModuleSyntax moduleStringSyntax[2][3][3] = {
#include "module_string_syntax.inc"
};

std::pair<size_t, std::string>
parseAModule(SourceIterator& it, SourceIterator end, ModuleStringMode mode, int lineno,
             std::vector<std::string>* tokens = nullptr, std::vector<std::string>* actions = nullptr)
{
    size_t nameSize = 0;
    const ModuleClassPtr module = ModuleClassTable::get().parse(it, end, nameSize);
    if (!module) {
        LsysSyntaxError(std::string("Invalid symbol '") + *it + "' in AxialTree.", "", lineno);
        ++it;
        return {};
    }
    it += nameSize;
    while (it != end && (*it == ' ' || *it == '\t')) ++it;

    ModuleToken token = ModuleToken::Module;
    if (module == ModuleClass::GetModule) token = ModuleToken::GetModule;
    else if (module == ModuleClass::CpfgSurface) token = ModuleToken::Surface;

    ModuleLookahead lookahead = ModuleLookahead::End;
    if (it != end)
        lookahead = *it == '(' ? ModuleLookahead::Arguments : ModuleLookahead::Other;
    const auto syntax = moduleStringSyntax[static_cast<size_t>(mode)]
                                         [static_cast<size_t>(token)]
                                         [static_cast<size_t>(lookahead)];
    if (tokens) {
        constexpr const char* kinds[] = {"MODULE", "GET_MODULE", "SURFACE"};
        constexpr const char* names[] = {"bare", "with_arguments", "variable", "capture", "surface"};
        tokens->emplace_back(kinds[static_cast<size_t>(token)]);
        actions->emplace_back(names[static_cast<size_t>(syntax)]);
    }
    const size_t moduleId = module->getId();
    std::string args;
    switch (syntax) {
    case ModuleSyntax::Bare:
        return {moduleId, args};
    case ModuleSyntax::Variable: {
        const auto variable = it;
        while (it != end && (*it == '_' || isalnum(static_cast<unsigned char>(*it)))) ++it;
        if (tokens && it != variable) tokens->emplace_back("VARIABLE");
        return {moduleId, std::string(variable, it)};
    }
    case ModuleSyntax::Capture: {
        if (tokens) tokens->emplace_back("CAPTURED_MODULE");
        const auto captured = parseAModule(it, end, mode, lineno);
        const ModuleClassPtr capturedClass = ModuleClassTable::get().find(captured.first);
        if (!capturedClass) return {moduleId, args};
        if (capturedClass == ModuleClass::GetModule)
            LsysSyntaxError("Invalid construction for get module '$" + capturedClass->name + "'.", "", lineno);
        return {moduleId, captured.second + "," + capturedClass->name};
    }
    case ModuleSyntax::Surface:
        if (tokens) tokens->emplace_back("SURFACE_LABEL");
        args = std::string("'") + *it + "',";
        ++it;
        if (it == end || *it != '(') return {moduleId, args};
        break;
    case ModuleSyntax::WithArguments:
        break;
    }

    if (tokens) tokens->emplace_back("ARGUMENTS");
    const auto argsBegin = ++it;
    auto lastArg = argsBegin;
    auto argsEnd = readPythonFragment(argsBegin, end, ",)", lineno);
    while (argsEnd != end && *argsEnd == ',') {
        lastArg = argsEnd + 1;
        argsEnd = readPythonFragment(lastArg, end, ",)", lineno);
    }
    if (argsEnd == end) {
        it = end;
        LsysSyntaxError("Invalid syntax in AxialTree: expected ')'.", "", lineno);
        return {moduleId, args};
    }
    it = argsEnd + 1;

    while (lastArg != argsEnd && (*lastArg == ' ' || *lastArg == '\t')) ++lastArg;
    if (mode == ModuleStringMode::Production && lastArg != argsEnd && *lastArg == '*') {
        auto variable = lastArg + 1;
        if (variable != argsEnd && *variable == '*') ++variable;
        if (variable != argsEnd && LpyParsing::isValidVariableName(variable, argsEnd)) {
            args.append(argsBegin, lastArg);
            args += "PackedArgs(";
            args.append(variable, it);
            return {moduleId, args};
        }
    }
    args.append(argsBegin, argsEnd);
    return {moduleId, args};
}

} // namespace

std::vector<std::pair<size_t,std::string> > 
LpyParsing::parselstring( std::string::const_iterator& beg,
					  std::string::const_iterator endpos,
					  char delim,
					  int lineno,
					  bool production)
{
  const auto mode = production ? ModuleStringMode::Production : ModuleStringMode::Pattern;
  const auto path = parserTracePath();
  const bool tracing = path && *path;
  std::vector<std::string> tokens, actions;
  std::vector<std::pair<size_t,std::string> > result;
  std::string::const_iterator _it = beg;
  while(_it != endpos && (*_it == ' ' || *_it == '\t'))_it++;
  while(_it != endpos && *_it != delim){
	if(*_it == '#') {// skip comments
		++_it;
		if(LsysContext::current()->warnWithSharpModule()){
		    while(_it != endpos && (*_it == ' ' || *_it == '\t'))++_it;
			if(_it != endpos && *_it == '(') LsysSyntaxError("Found symbol '#' after Lstring. Considered as begining of comments in Lpy (Compatibility pb with cpfg). Use '_' instead.","",lineno);
			else LsysWarning("Found symbol '#' after Lstring. Considered as begining of comments","",lineno);
		}
		while(_it != endpos && *_it != '\n' && *_it != delim)++_it;
	}
	else if(*_it == '(')
		LsysSyntaxError("Found module named  '('","",lineno);
	else if(*_it == ')')
		LsysSyntaxError("Found module named  ')'","",lineno);
	else if(*_it == ' ' || *_it == '\t' || *_it == '\n'){
      // skip space and tabulation in the string
	  _it++;
    }
#ifndef _WIN32
	else if(*_it == WindowSpecificEndline) {
	  // if windows end line char appear, skip
	  _it++;
	}
#endif
	else {		
		result.push_back(parseAModule(_it, endpos, mode, lineno,
                                      tracing ? &tokens : nullptr, tracing ? &actions : nullptr));
	}
  } // end while
  if (tracing)
      traceParser(path, production ? "production_string" : "pattern_string", lineno, tokens, actions);
  beg = _it;
  return result;
}

/*---------------------------------------------------------------------------*/

namespace {

#include "module_declaration_syntax.inc"

bool isModuleDeclarationEnd(char c, char delimiter)
{
    return c == delimiter || c == '\n' || c == ModuleAttributesMarker || c == '#';
}

} // namespace

LpyParsing::ModDeclarationList
LpyParsing::parse_moddeclist(std::string::const_iterator& beg,
                            std::string::const_iterator endpos,
                            char delim)
{
    ModDeclarationList result;
    auto it = beg;
    const auto skipSpace = [&] {
        while (it != endpos && (*it == ' ' || *it == '\t')) ++it;
    };

    while (it != endpos) {
        skipSpace();
        if (it == endpos || isModuleDeclarationEnd(*it, delim)) break;
        if (!result.empty()) {
            if (*it != ModuleListSeparator) {
                LsysSyntaxError(std::string("Invalid syntax in module declaration: Wait for ','instead of '") + *it + "'");
                break;
            }
            ++it;
            skipSpace();
            if (it == endpos || isModuleDeclarationEnd(*it, delim)) break;
        }

        const auto nameBegin = it;
        while (it != endpos && !isModuleDeclarationEnd(*it, delim) &&
               *it != ModuleListSeparator && *it != ModuleAssignment &&
               *it != ModuleParametersBegin && *it != ' ' && *it != '\t')
            ++it;
        if (nameBegin == it) {
            LsysSyntaxError("Invalid empty name in declaration of " +
                           PGL_NAMESPACE_NAME::number(result.size() + 1) + " module.");
            break;
        }
        result.emplace_back(std::string(nameBegin, it));
        auto& declaration = result.back();
        skipSpace();
        if (it == endpos || isModuleDeclarationEnd(*it, delim)) break;

        switch (moduleSuffix(*it)) {
        case ModuleSuffix::Alias: {
            ++it;
            skipSpace();
            const auto target = it;
            while (it != endpos && (*it == '_' || isalnum(static_cast<unsigned char>(*it)))) ++it;
            declaration.alias = true;
            declaration.parameters.assign(target, it);
            break;
        }
        case ModuleSuffix::Parameters: {
            const auto parameters = ++it;
            it = readPythonFragment(parameters, endpos, std::string(1, ModuleParametersEnd));
            if (it == endpos) {
                LsysSyntaxError("Invalid syntax in module declaration: Wait for ')'.");
                break;
            }
            declaration.parameters.assign(parameters, it);
            ++it;
            break;
        }
        case ModuleSuffix::None:
            if (*it == ModuleListSeparator) break;
            LsysSyntaxError("Invalid syntax in module declaration: Wait for ',','=',':','(','#'.");
            beg = it;
            return result;
        }
    }
    beg = it;
    return result;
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
	while (_it != endpos && *_it != delim && (*_it == ' ' || *_it == '\t' || *_it == '\n')) ++_it;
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
    ModLineDeclaration result;
    auto it = beg;
    result.first = parse_moddeclist(it, endpos, delim);
    if (it != endpos && *it == ModuleAttributesMarker) {
        const std::string valueDelimiters = std::string("\n#") + ModuleListSeparator + delim;
        const auto skipSpace = [&] {
            while (it != endpos && *it != delim && (*it == ' ' || *it == '\t' || *it == '\n'))
                ++it;
        };

        do {
            ++it;
            skipSpace();
            const auto keyBegin = it;
            while (it != endpos && *it != delim &&
                   (isalnum(static_cast<unsigned char>(*it)) || *it == '_'))
                ++it;
            const std::string key(keyBegin, it);
            skipSpace();
            if (it == endpos || *it == delim || *it != ModuleAssignment) {
                LsysSyntaxError("Invalid module attribute in module declaration ('=' missing).");
                break;
            }
            ++it;
            skipSpace();
            const auto valueBegin = it;
            it = readPythonFragment(valueBegin, endpos, valueDelimiters);
            result.second[key].assign(valueBegin, it);
        } while (it != endpos && *it != delim && *it == ModuleListSeparator);
    }
    beg = it;
    return result;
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
    std::vector<std::string> result;
    while (beg != end) {
        const auto separator = readPythonFragment(beg, end, ",");
        std::string argument = trim(std::string(beg, separator));
        if (!argument.empty()) result.push_back(argument);
        if (separator == end) break;
        beg = separator + 1;
    }
    return result;
}

bool LpyParsing::isValidVariableName(std::string::const_iterator beg,
						 			 std::string::const_iterator end)
{
	if (beg == end)return false;
	while(beg != end && (*beg == ' ' || *beg == '\t'))++beg;
	if (beg == end)return false;
	if(*beg == '*' && MatchingEngine::getModuleMatchingMethod() != MatchingEngine::eMSimple){
		++beg;		
		if(beg == end)return false;
		if(*beg == '*') { ++beg; if(beg == end) return false; }

		while(beg != end && (*beg == ' ' || *beg == '\t'))++beg; 
	}
	bool b = true;
	if(beg != end && (isalpha(*beg) || *beg == '_')) ++beg;
	else return false;
	while(beg != end && (b = (isalnum(*beg) || *beg == '_')))beg++;
	return b;
}

std::pair<std::string,std::string> LpyParsing::parse_variable(std::string::const_iterator beg,
						 						             std::string::const_iterator end,
															 int lineno)
{
	std::string::const_iterator it = beg;
	while (it != end && *it == ' ' && *it == '\t')++it;
	std::string::const_iterator begname = it;
	std::string::const_iterator begfilter = begname;
	if(it == end)LsysError("Error parsing variable name (1)","",lineno);
	if(*it == '-'){ ++it;  
		while (it != end && *it == ' ' && *it == '\t')++it;
		if(it == end) return std::pair<std::string,std::string>("-","");
		else LsysError("Error parsing variable name with '-' (3)","",lineno);
	}
	if(*it == '*'){ ++it; begfilter = it; }
	if(it == end) LsysError("Error parsing variable name (2)","",lineno);
	if(*it == '*'){ ++it; begfilter = it; }
	if(it != end && (isalpha(*it) || *it == '_'))++it;
	else LsysError("Error parsing variable name (2)","",lineno);
	while(it != end && (isalnum(*it) || *it == '_'))++it;
	std::string varname(begname,it);
	while (it != end && *it == ' ' && *it == '\t')++it;
	if(it == end) return std::pair<std::string,std::string>(varname,"");
	if (*it == 'i' && (++it) != end &&  *it == 'f'){
		while (it != end && *it == ' ' && *it == '\t')++it;
		if(it == end)LsysError("Error parsing filter of variable","",lineno);
		begfilter = it;
	}
	return std::pair<std::string,std::string>(varname,std::string(begfilter,end));
}


/*---------------------------------------------------------------------------*/

bool LpyParsing::isAConstant(std::string::const_iterator beg,
							 std::string::const_iterator end){    
	std::string::const_iterator it = beg;
	while (it != end && *it == ' ' && *it == '\t')++it;
	bool isd = false;
	if(*it == '+' || *it == '-' || *it == '.'  || (isd = isdigit(*it))){
		// look for a number
		++it;
		if(it == end) return isd;
		while(it != end && isdigit(*it))++it;
		if(it == end) return true;
		if(*it == '.') ++it;
		if(it == end) return true;
		while(it != end && isdigit(*it))++it;
		if(it == end) return true;
		if(*it == 'e') ++it;
		if(it == end) return false;
		if(*it == '+' || *it == '-') ++it;
		if(it == end) return false;
		while(it != end && isdigit(*it))++it;
		while (it != end && *it == ' ' && *it == '\t')++it;
		if(it == end) return true;
		else return false;
	}
	else if(std::distance(it,end) > 4 && std::string(it,end) == "None") return true;
	return false;
}
