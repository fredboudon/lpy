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
#include "../core/consider.h"

/*---------------------------------------------------------------------------*/

class PglMutex;

namespace lpy::core::syntax { struct RuleNode; struct RulePatternSpans; struct CodeBody; enum class RuleBody; }

namespace lpy::python {





struct RuleBackend {
    using Pattern = PatternString;
    using Matching = MatchingEngine;
    using Arguments = ArgList;
    using Filter = core::ConsiderFilterPtr;
    using IteratorMap = core::AxialTree::IteratorMap;

    static LPY_PYTHON_API void append_captures(Arguments& destination, const Arguments& captures);
    static LPY_PYTHON_API void append_captures(Arguments& destination, Arguments&& captures);
};


class LPY_PYTHON_API LsysRule : public core::MatchingRule<python::RuleBackend> {
    using Base = core::MatchingRule<python::RuleBackend>;

public:

    std::unique_ptr<core::LsysRule> clone() const override {
        return std::make_unique<LsysRule>(*this);
    }

	// LsysRule();
	LsysRule(const LsysRule&);
	LsysRule(size_t = 0, size_t = 0, char prefix = 'p', int lineno = -1);
	~LsysRule() override;

	void set( const std::string& code );
    void setFromSyntax(const core::syntax::RuleNode& node, const std::string& source);

	void consider(const core::ConsiderFilterPtr consider);
	void consider(const std::string& modules);
	void ignore(const std::string& modules);
	core::AxialTree apply(bool * isApplied = NULL) const;
	core::AxialTree apply( const ArgList& args, bool * isApplied = NULL ) const ;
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

	bool match(const core::AxialTree& src,
			   core::AxialTree::const_iterator pos,
			   const core::AxialTree& dest,
			   core::AxialTree::const_iterator& endpos,
			   ArgList& args,
               core::AxialTree::IteratorMap* itermap = NULL,
               eDirection direction = eForward) const override;

    inline bool reverse_match(const core::AxialTree& src,
			   core::AxialTree::const_iterator pos,
			   const core::AxialTree& dest,
			   core::AxialTree::const_iterator& endpos,
               ArgList& args,
               core::AxialTree::IteratorMap* itermap = NULL) const
    { return match(src,pos,dest,endpos,args, itermap, eBackward); }

	bool applyTo( core::AxialTree& dest,
				  const ArgList& args,
				  size_t * length = NULL,
				  eDirection direction = eForward) const;

	inline bool reverseApplyTo( core::AxialTree& dest,
				  const ArgList& args,
				  size_t * length = NULL,
				  eDirection direction = eForward) const
	{ return applyTo(dest,args,length,eBackward); }

	core::AxialTree process( const core::AxialTree& src ) const;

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
    mutable std::shared_ptr<const core::AxialTree> derivedContext_;

    void prepareMatch(const MatchLocations& locations) const override;
    std::optional<Production> execute(const ArgList* arguments) const override;

private:
    void setParsed(const std::string& source, const core::syntax::RulePatternSpans& patterns,
                   std::string definition, core::syntax::RuleBody bodyKind, bool isStatic, std::size_t newlines);
    std::string getCoreCode(const core::syntax::CodeBody& body, const std::string& source, bool successorPrefix);
    void __precall_function( size_t nbargs = 0 ) const;
    void __precall_function( size_t nbargs,  const ArgList& obj ) const;
    boost::python::object __call_function( size_t nbargs,  const ArgList& obj ) const;
    std::optional<core::AxialTree> __postcall_function(boost::python::object result) const;

    std::shared_ptr<PglMutex> mutex;

};

/*---------------------------------------------------------------------------*/

typedef std::vector<LsysRule> RuleSet;
typedef std::vector<const LsysRule *> RulePtrSet;

/*---------------------------------------------------------------------------*/

using RulePtrMap = core::RulePtrMap<LsysRule>;

/*---------------------------------------------------------------------------*/

} // namespace lpy::python

#endif
