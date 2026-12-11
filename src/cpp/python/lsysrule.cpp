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

#include "lsysrule.h"
#include "matching.h"
#include "lpy_parser.h"
#include "lsyscontext.h"
#include "../core/tracker.h"
#include "argcollector_core.h"
#include <boost/version.hpp>
#include <sstream>
#include <plantgl/tool/util_mutex.h>

#include "execution.h"

namespace lpy::python {
using namespace boost::python;
#define bp boost::python

/*---------------------------------------------------------------------------*/

void RuleBackend::append_captures(Arguments& destination, const Arguments& captures)
{
    ArgsCollector::append_args(destination, captures);
}

void RuleBackend::append_captures(Arguments& destination, Arguments&& captures)
{
    ArgsCollector::append_args(destination, std::move(captures));
}

LsysRule::LsysRule(const LsysRule& other)
    : Base(other), lineno(other.lineno), __definition(other.__definition), __function(other.__function),
      __codelength(other.__codelength), mutex(std::make_shared<PglMutex>())
{
    IncTracker(LsysRule)
}

LsysRule::LsysRule(size_t id, size_t group, char prefix, int line)
    : Base(id, group, prefix), lineno(line), __codelength(0), mutex(std::make_shared<PglMutex>())
{
    IncTracker(LsysRule)
}

LsysRule::~LsysRule()
{
    DecTracker(LsysRule)
}

void LsysRule::clear()
{
    clearRule();
    __definition.clear();
    __function = object();
    lineno = -1;
    __codelength = 0;
    __lstringmatcher = LstringMatcherPtr();
    derivedContext_.reset();
}

std::string LsysRule::str() const {
  std::string res = name();
  if(res.empty())res += "(none)";
  res += " : \n";
  if(__definition.empty())res += "\t(none)";
  else res += __definition;
  return res;
}

std::string LsysRule::name() const { return formatHeader(); }
std::string LsysRule::uname() const { return formatHeader(true); }

std::string LsysRule::functionName() const {
  std::stringstream ss;
  ss << "__" << prefix_ << "_" << groupId_ << "_" << id_ << "_";
  std::string name = patterns_.left.str();
  std::string::const_iterator _it;
  for (_it = name.begin();_it != name.end(); ++_it){
	if (isalpha(*_it)) ss << *_it;
	else ss << '_';
  }
  name = patterns_.newLeft.str();
  for (_it = name.begin(); _it != name.end(); ++_it){
	if (isalpha(*_it)) ss << *_it;
	else ss << '_';
  }
  name = patterns_.predecessor.str();
  for (_it = name.begin(); _it != name.end(); ++_it){
	if (isalpha(*_it)) ss << *_it;
	else ss << '_';
  }
  name = patterns_.newRight.str();
  for (_it = name.begin(); _it != name.end(); ++_it){
	if (isalpha(*_it)) ss << *_it;
	else ss << '_';
  }
  name = patterns_.right.str();
  for (_it = name.begin(); _it != name.end(); ++_it){
	if (isalpha(*_it)) ss << *_it;
	else ss << '_';
  }
  return ss.str();
}

std::string LsysRule::callerFunctionName() const { return functionName()+"_caller"; }

std::string
LsysRule::getCode() {
    return getCoreCode() +getCallerCode();
}


void LsysRule::setStatic() { markStatic(); }

#ifdef USE_PYTHON_LIST_COLLECTOR
#define MAX_LRULE_DIRECT_ARITY  0
#else
#define MAX_LRULE_DIRECT_ARITY  15
#endif

std::string
LsysRule::getCallerCode() const{
  if (parameterCount_ <= MAX_LRULE_DIRECT_ARITY) return "";
  std::stringstream res;
  res << "def " << callerFunctionName() << "(args=[]) : return " << functionName() << "(*args)\n";
  return res.str();
}
void LsysRule::compile(){
	if (!isCompiled()){ recompile(); }
	else LsysWarning("Python code already imported.");
}

void LsysRule::recompile(){
	std::string fname = (parameterCount_<=MAX_LRULE_DIRECT_ARITY?functionName():callerFunctionName());
	  __function = LsysContext::currentContext()->compile(fname,getCode());
      // LsysContext::currentContext()->getObject(fname);
	  if (!isCompiled()) LsysError("Compilation failed.");
	// __function = LsysContext::currentContext()->compile(functionName(),getCode());
	  initStaticProduction();
}

void LsysRule::importPyFunction(){
	if (!isCompiled()){
      __function = LsysContext::currentContext()->getObject(parameterCount_<=MAX_LRULE_DIRECT_ARITY?functionName():callerFunctionName());
      if(!isCompiled()) LsysError("Compilation failed.");
      // __function = LsysContext::currentContext()->getObject(functionName());
	  initStaticProduction();
	}
	else LsysWarning("Python code already imported.");
}

void LsysRule::initStaticProduction()
{
    if (!isStatic()) return;
    if (nbParameters() == 0) {
        staticProduction_ = execute(nullptr).value_or(Production{}).takeString();
    } else {
        ArgList arguments;
        for (size_t index = 0; index < nbParameters(); ++index) ArgsCollector::append_arg(arguments, object());
        staticProduction_ = execute(&arguments).value_or(Production{}).takeString();
    }
}

void LsysRule::__precall_function( size_t nbargs ) const
{
  LsysContext::currentContext()->reset_nproduction();
  if (nbargs != parameterCount_) {
      std::stringstream res;
      res << name() << " takes exactly " << parameterCount_ << " argument(s) (" << nbargs << " given).\n";
      LsysError(res.str());
    }
}
void LsysRule::__precall_function( size_t nbargs, const ArgList& args ) const
{
  LsysContext::currentContext()->reset_nproduction();
  if (nbargs != parameterCount_) {
      std::stringstream res;
      res << name() << " takes exactly " << parameterCount_ << " argument(s) (" << nbargs << " given).\n"
		  << bp::extract<std::string>(bp::str(toPyList(args)))();
      LsysError(res.str());
    }
}


std::optional<core::AxialTree> LsysRule::__postcall_function(boost::python::object result) const
{
    std::optional<core::AxialTree> explicitProduction;
    if (result != object()) explicitProduction.emplace(axialTreeFromList(extract<boost::python::list>(result)()));
    return LsysContext::currentContext()->finishProduction(std::move(explicitProduction));
}


boost::python::object LsysRule::__call_function( size_t nbargs, const ArgList& args ) const
{
	switch(nbargs){
		case 0: return __function(); break;
#if MAX_LRULE_DIRECT_ARITY > 0
		case 1: return __function(args[0]); break;
		case 2: return __function(args[0],args[1]); break;
		case 3: return __function(args[0],args[1],args[2]); break;
		case 4: return __function(args[0],args[1],args[2],args[3]); break;
		case 5: return __function(args[0],args[1],args[2],args[3],args[4]); break;
		case 6: return __function(args[0],args[1],args[2],args[3],args[4],args[5]); break;
		case 7: return __function(args[0],args[1],args[2],args[3],args[4],args[5],args[6]); break;
		case 8: return __function(args[0],args[1],args[2],args[3],args[4],args[5],args[6],args[7]); break;
		case 9: return __function(args[0],args[1],args[2],args[3],args[4],args[5],args[6],args[7],args[8]); break;
		case 10: return __function(args[0],args[1],args[2],args[3],args[4],args[5],args[6],args[7],args[8],args[9]); break;
		case 11: return __function(args[0],args[1],args[2],args[3],args[4],args[5],args[6],args[7],args[8],args[9],args[10]); break;
		case 12: return __function(args[0],args[1],args[2],args[3],args[4],args[5],args[6],args[7],args[8],args[9],args[10],args[11]); break;
		case 13: return __function(args[0],args[1],args[2],args[3],args[4],args[5],args[6],args[7],args[8],args[9],args[10],args[11],args[12]); break;
		case 14: return __function(args[0],args[1],args[2],args[3],args[4],args[5],args[6],args[7],args[8],args[9],args[10],args[11],args[12],args[13]); break;
		case 15: return __function(args[0],args[1],args[2],args[3],args[4],args[5],args[6],args[7],args[8],args[9],args[10],args[11],args[12],args[13],args[14]); break;
#endif
		default: return __function(toPyList(args)); break;
	}
}

core::AxialTree LsysRule::apply(const ArgList& arguments, bool* applied) const
{ return Base::apply(arguments, applied); }

core::AxialTree LsysRule::apply(bool* applied) const
{ return Base::apply(applied); }

std::optional<LsysRule::Production> LsysRule::execute(const ArgList* arguments) const
{
#ifdef MULTICORE_ENABLED
    PyExecutionLocker pyexec;
#endif
    if (!isCompiled()) LsysError("Python code of rule not compiled");
    auto* query = currentQuery();
    // Separate match()/apply() calls still use the last standalone match.
    const auto storedMatcher = query ? LstringMatcherPtr{} : __lstringmatcher;
    const auto derivedContext = query ? nullptr : derivedContext_;
    core::ContextQueryScope<Query> matching(*LsysContext::current(),
        storedMatcher ? &storedMatcher->query() : query);
    boost::python::object result;
    if (arguments) {
        const auto count = len(*arguments);
        __precall_function(count, *arguments);
        result = __call_function(count, *arguments);
    } else {
        __precall_function();
        result = __function();
    }
    if (auto production = __postcall_function(result)) return Production(std::move(*production));
    return std::nullopt;
}

void LsysRule::parseParameters()
{
    collectFormalParameters();
    const int duplicate = redundantParameter();
    if (duplicate != -1) {
        LsysError("Ill-formed Rule Header : Multiple definition of parameter " +
                  formalParameters_[duplicate] + ": " + uname());
    }
    if (prefix_ == 'h' && LsysContext::current()->turtle_in_interpretation) ++parameterCount_;
}

int LsysRule::redundantParameter() const { return Base::redundantParameter(); }

inline bool isAlNum_(char c) { return isalnum(c) || c == '_'; }

void LsysRule::keepOnlyRelevantVariables()
{
	std::vector<PatternString*> pstrings;
	pstrings.push_back(&patterns_.left);
	pstrings.push_back(&patterns_.newLeft);
	pstrings.push_back(&patterns_.predecessor);
	pstrings.push_back(&patterns_.newRight);
	pstrings.push_back(&patterns_.right);
	for(std::vector<PatternString*>::const_iterator itS = pstrings.begin();
		itS != pstrings.end(); ++itS)
	{
		std::vector<std::string> varnames =  (*itS)->getVarNames();
		std::vector<size_t> toRemove;
		for(std::vector<std::string>::const_iterator it = varnames.begin();
			it != varnames.end(); ++it)
		{
			size_t pos = 0;
			bool found = false;
			while (pos != std::string::npos){
				if ((pos = __definition.find(*it,pos)) != std::string::npos ){
					size_t endpos = pos + it->size();
					if( (pos == 0 || !isAlNum_(__definition[pos-1])) &&
					    (endpos == __definition.size() || !isAlNum_(__definition[endpos]))){
						found = true;
						break;
					}
					else {
						pos+=1;
					}
				}
			}
			if(!found) {
				toRemove.push_back(std::distance<std::vector<std::string>::const_iterator>(varnames.begin(),it));
			}
		}
		std::vector<size_t>::const_reverse_iterator rend = toRemove.rend();
		for(std::vector<size_t>::const_reverse_iterator itR = toRemove.rbegin();
			itR != rend; ++itR){
				(*itS)->setUnnamedVariable(*itR);
		}

	}
}

/*---------------------------------------------------------------------------*/


bool LsysRule::match(const core::AxialTree& source, core::AxialTree::const_iterator position,
                     const core::AxialTree& destination, core::AxialTree::const_iterator& end,
                     ArgList& arguments, core::AxialTree::IteratorMap* map, eDirection direction) const
{
#ifdef MULTICORE_ENABLED
    QMutexLocker lock(mutex.get());
#endif
    return Base::match(source, position, destination, end, arguments, map, direction);
}

void LsysRule::prepareMatch(const MatchLocations& match) const
{
    if (isCollectingMatch()) return;
    __lstringmatcher = LstringMatcherPtr(new LstringMatcher(match.begin, match.end, match.left, match.right,
                                                           match.rightLastMatch, getConsiderFilter(), match.map));
    derivedContext_ = match.derivedContext;
}

bool LsysRule::applyTo(core::AxialTree& destination, const ArgList& arguments, size_t* length, eDirection direction) const
{ return Base::applyTo(destination, arguments, length, direction); }

core::AxialTree LsysRule::process(const core::AxialTree& source) const
{ return Base::process(source); }

/*---------------------------------------------------------------------------*/

void
LsysRule::consider(const core::ConsiderFilterPtr consider)
{
	filter_ = consider;
}

void
LsysRule::consider(const std::string& modules)
{
	filter_ = std::make_shared<core::ConsiderFilter>(python::resolveFilterModules(modules));
}

void
LsysRule::ignore(const std::string& modules)
{
	filter_ = std::make_shared<core::ConsiderFilter>(python::resolveFilterModules(modules), eIgnore);
}

/*---------------------------------------------------------------------------*/

} // namespace lpy::python
