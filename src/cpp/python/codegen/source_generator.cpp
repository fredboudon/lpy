// SPDX-License-Identifier: GPL-2.0-or-later
#include "source_generator.h"
#include "../source_parser.h"
#include "../parser_trace.h"
#include "../lpy_parser.h"
#include "../lsyscontext.h"
#include "../lsysrule.h"
#include "../../core/parsing/lexical.h"

#include <plantgl/tool/util_string.h>
#include <algorithm>
#include <sstream>

namespace lpy::python {
namespace syntax = core::syntax;

static std::string emitPythonLstring(const std::vector<ParsedModule>& modules);
static std::string emitParametricProduction(const std::vector<ParsedModule>& modules,
                                            std::size_t sourceLines, std::size_t* productionId = nullptr);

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
            traceBodyModules(production->successor ? "-->" : syntax::productionKeyword(production->command).data(),
                             line, production->wrapped, production->wrapped, !lstring.modules.empty());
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
            if (const auto* path = parserTracePath(); path && *path) {
                std::vector<std::string> tokens{std::string(syntax::contextQueryKeyword(query.side)), "("};
                if (!syntax::trim(query.pattern.text(source)).empty()) tokens.emplace_back("PATTERN");
                if (query.captures) tokens.insert(tokens.end(), {",", "PYTHON_EXPRESSION"});
                tokens.emplace_back(")");
                traceParser(path, "construct", line, tokens,
                            {query.side == syntax::ContextSide::Left ? "left_context" : "right_context"});
            }
            const PatternString pattern(std::string(query.pattern.text(source)), line);
            const auto id = PatternStringManager::get().register_pattern(pattern);
            auto call = "p" + std::string(syntax::contextQueryKeyword(query.side)) + "(" + TOOLS(number)(id);
            if (query.captures) {
                call += ", ";
                call.append(query.captures->text(source));
            } else LsysWarning("No parameter dictionary found in arguments.", "", line);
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

void PythonSourceGenerator::appendHost(syntax::SourceSpan span, bool trivia)
{
    if (trivia) code_.append(span.text(source_));
    else code_ += translatePythonHost(source_, layout_, span);
}

void PythonSourceGenerator::appendModules(const syntax::ModuleNode& node)
{
    for (const auto& declaration : node.declarations) {
        if (LpyParsing::isValidVariableName(declaration.name))
            code_ += declaration.name + " = ModuleClass.get('" + declaration.name + "'); ";
    }
    appendComment(node.source);
}

void PythonSourceGenerator::appendComment(syntax::SourceSpan span)
{
    appendPythonComment(code_, span.text(source_));
}

void PythonSourceGenerator::appendExpression(const std::string& expression, syntax::SourceSpan span)
{
    const auto original = span.text(source_);
    code_ += expression;
    const auto missingLines = std::count(original.begin(), original.end(), '\n') -
                              std::count(expression.begin(), expression.end(), '\n');
    if (missingLines > 0) code_.append(missingLines, '\n');
}

void PythonSourceGenerator::appendRule(const syntax::RuleNode& node, LsysRule& rule)
{
    code_ += rule.getCoreCode(node, source_);
    callers_ += rule.getCallerCode();
}

void PythonSourceGenerator::appendAxiom(const syntax::DirectiveNode& node)
{
    const auto parsed = readPythonLstring(source_, node.argument, source_.cbegin(), '\n', true, node.source.line);
    const auto axiom = emitPythonLstring(materializePythonLstring(parsed, source_));
    appendExpression(node.block ? "def " + LsysContext::AxiomVariable + "() :"
                                : LsysContext::AxiomVariable + " = " + axiom,
                     node.source);
}

std::string PythonSourceGenerator::finish()
{
    if (!callers_.empty()) code_ += '\n' + callers_;
    return std::move(code_);
}

} // namespace lpy::python
