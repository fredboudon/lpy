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

#ifndef __lpy_lsysrule_h__
#define __lpy_lsysrule_h__

#include "axialtree.h"
#include "patternstring.h"
#include "matching.h"
#include "../core/lsysrule.h"
#include "../core/rulemap.h"
#include "argcollector.h"
#include "paramproduction.h"
#include "lstringmatcher.h"
#include "consider.h"

/*---------------------------------------------------------------------------*/

class PglMutex;

LPY_BEGIN_NAMESPACE

namespace core::syntax { struct RuleNode; struct RulePatternSpans; struct CodeBody; enum class RuleBody; }


namespace python {

struct RuleBackend {
    using String = AxialTree;
    using Pattern = PatternString;
    using Matching = MatchingEngine;
    using Arguments = ArgList;
    using Filter = ConsiderFilterPtr;
    using IteratorMap = AxialTree::IteratorMap;

    static LPY_API void append_captures(Arguments& destination, const Arguments& captures);
    static LPY_API void append_captures(Arguments& destination, Arguments&& captures);
    static void insert_module(String& destination, const ParamModule& module, eDirection direction) {
        if (direction == eForward) destination.append(module);
        else destination.prepend(module);
    }
    static void insert_production(String& destination, const String& production, eDirection direction) {
        if (direction == eForward) destination.append(production);
        else destination.prepend(production);
    }
};

} // namespace python

class LPY_API LsysRule : public core::LsysRule<python::RuleBackend> {
    using Base = core::LsysRule<python::RuleBackend>;

public:

	// LsysRule();
	LsysRule(const LsysRule&);
	LsysRule(size_t = 0, size_t = 0, char prefix = 'p', int lineno = -1);
	~LsysRule() override;

	void set( const std::string& code );
    void setFromSyntax(const core::syntax::RuleNode& node, const std::string& source);

	void consider(const ConsiderFilterPtr consider);
	void consider(const std::string& modules);
	void ignore(const std::string& modules);
	AxialTree apply(bool * isApplied = NULL) const;
	AxialTree apply( const ArgList& args, bool * isApplied = NULL ) const ;
//	boost::python::object apply( const boost::python::tuple& args ) const;

	inline bool isCompiled() const {  return __function != boost::python::object(); }
	void compile();
	void recompile();
	void importPyFunction();

	void clear();

	inline const std::string& definition() const
	{ return __definition; }

	inline const boost::python::object& function() const
	{ return __function; }

	bool match(const AxialTree& src,
			   AxialTree::const_iterator pos,
			   const AxialTree& dest,
			   AxialTree::const_iterator& endpos,
			   ArgList& args,
               AxialTree::IteratorMap* itermap = NULL,
               eDirection direction = eForward) const override;

    inline bool reverse_match(const AxialTree& src,
			   AxialTree::const_iterator pos,
			   const AxialTree& dest,
			   AxialTree::const_iterator& endpos,
               ArgList& args,
               AxialTree::IteratorMap* itermap = NULL) const
    { return match(src,pos,dest,endpos,args, itermap, eBackward); }

	bool applyTo( AxialTree& dest,
				  const ArgList& args,
				  size_t * length = NULL,
				  eDirection direction = eForward) const;

	inline bool reverseApplyTo( AxialTree& dest,
				  const ArgList& args,
				  size_t * length = NULL,
				  eDirection direction = eForward) const
	{ return applyTo(dest,args,length,eBackward); }

	AxialTree process( const AxialTree& src ) const;

	std::string str() const ;
    inline const char * c_str() const { return str().c_str(); }

	std::string functionName() const ;
	std::string callerFunctionName() const ;
	std::string name() const ;
	std::string uname() const ;

	std::string getCode() ;
	std::string getCoreCode() ;
    std::string getCoreCode(const core::syntax::RuleNode& node, const std::string& source);
	std::string getCallerCode() const;

	void setStatic();
	void keepOnlyRelevantVariables();

	int redundantParameter() const;

	int lineno;
	uint32_t getCodeLength() const { return __codelength; }

protected:

	void parseParameters();
	void initStaticProduction();

    std::string __definition;
    boost::python::object __function;
    uint32_t __codelength;
    mutable LstringMatcherPtr __lstringmatcher;
    mutable std::shared_ptr<const AxialTree> derivedContext_;

    void prepareMatch(const MatchLocations& locations) const override;
    std::optional<AxialTree> execute(const ArgList* arguments) const override;

private:
    void setParsed(const std::string& source, const core::syntax::RulePatternSpans& patterns,
                   std::string definition, core::syntax::RuleBody bodyKind, bool isStatic, std::size_t newlines);
    std::string getCoreCode(const core::syntax::CodeBody& body, const std::string& source, bool successorPrefix);
    void __precall_function( size_t nbargs = 0 ) const;
    void __precall_function( size_t nbargs,  const ArgList& obj ) const;
    boost::python::object __call_function( size_t nbargs,  const ArgList& obj ) const;
    std::optional<AxialTree> __postcall_function(boost::python::object result) const;

    std::shared_ptr<PglMutex> mutex;

};

/*---------------------------------------------------------------------------*/

typedef std::vector<LsysRule> RuleSet;
typedef std::vector<const LsysRule *> RulePtrSet;

/*---------------------------------------------------------------------------*/

using RulePtrMap = core::RulePtrMap<LsysRule>;

/*---------------------------------------------------------------------------*/

namespace python {
using LPY(LsysRule);
} // namespace python
LPY_END_NAMESPACE

#endif
