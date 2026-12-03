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


#include "patternmodule.h"
#include "../patternstring.h"
#include "../lsyscontext.h"
#include "lpy_parser.h"
#include "../matching.h"

LPY_USING_NAMESPACE
using namespace boost::python;

/*---------------------------------------------------------------------------*/


LsysVar::LsysVar(const std::string& n):
	PatternVariable(n),__conditionType(NoCondition){}

LsysVar::LsysVar(boost::python::object value):
	__conditionType(EqualValueCondition), __pyvalue(value) {}


std::string LsysVar::str() const
{ 
	if (__conditionType == FunctionalCondition) {
		std::string res(name());
		res += " if ";
		res += __textualcondition;
		return res;
	}
	else if(__conditionType == EqualValueCondition) {
		return extract<std::string>(bp::str(__pyvalue));
	}
	return name();
}


bool LsysVar::isCompatible(const boost::python::object& value) const
{
	switch(__conditionType) {
		case EqualValueCondition:
			return value == __pyvalue;
		case FunctionalCondition:
			return bp::call<bool>(__pyvalue.ptr(),value);
		default:
			return true;
	}
}

void LsysVar::setCondition(const std::string& textualcondition, int lineno)
{
	std::string txt = "lambda "+varname()+" : "+textualcondition;
	if (lineno > 0){
		std::string decal ;
		for(size_t i = 0; i < lineno-1; ++i)
			decal += '\n';
		txt = decal + txt;
	}
	__pyvalue = LsysContext::current()->evaluate(txt);
	__textualcondition = textualcondition;
	__conditionType = FunctionalCondition;
}

const PatternString* LPY::python::PatternAccess::subpattern(const LsysVar& variable)
{
    extract<const PatternString&> pattern(variable.getPyValue());
    return pattern.check() ? &pattern() : nullptr;
}

PatternString* LPY::python::PatternAccess::subpattern(LsysVar& variable)
{
    extract<PatternString&> pattern(variable.getPyValue());
    return pattern.check() ? &pattern() : nullptr;
}

std::optional<std::size_t> LPY::python::PatternAccess::capturedClassId(const LsysVar& variable)
{
    extract<const PatternModule&> pattern(variable.getPyValue());
    if (pattern.check()) return pattern().getClassId();
    return std::nullopt;
}

/*---------------------------------------------------------------------------*/
PatternModule::PatternModule(): PatternBase() { }
PatternModule::PatternModule(size_t classid): PatternBase(classid) { }

PatternModule::PatternModule(const std::string& name, int lineno): PatternBase()
{
  const auto pattern = LpyParsing::parsePattern(name, lineno);
  if (pattern.size() != 1) LsysError("Invalid query module " + name, "", lineno);
  *this = pattern[0];
}

PatternModule::PatternModule(size_t classid, const std::string& argstr, int lineno):
	PatternBase(classid) {
  __processPatternModule(argstr,lineno);
}

PatternModule::~PatternModule() { }



void PatternModule::__processPatternModule(const std::string& argstr, int lineno)
{
  LpyParsing::parsePatternArguments(*this, argstr, lineno);
}

std::vector<std::string> PatternModule::getVarNames() const
{ return PatternBase::getVarNames(); }

size_t PatternModule::getVarNb() const
{ return PatternBase::getVarNb(); }

void PatternModule::setUnnamedVariables()
{ PatternBase::setUnnamedVariables(); }

void PatternModule::setUnnamedVariable(size_t index)
{ PatternBase::setUnnamedVariable(index); }

std::vector<size_t> PatternModule::getFirstClassId() const
{ return PatternBase::getFirstClassId(); }

std::vector<size_t> PatternModule::getLastClassId() const
{ return PatternBase::getLastClassId(); }

std::vector<size_t> PatternModule::getBorderClassId(eDirection direction) const
{ return PatternBase::getBorderClassId(direction); }
