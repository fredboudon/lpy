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
#include "../core/lsystembuilder.h"
#include "../core/parsing/syntax_tree.h"
#include "plot/interpretation.h"
#include "plot/plot.h"
#include "../core/tracker.h"
#include <QtCore/QThread>
#include <QtCore/QDir>
#include <plantgl/tool/sequencer.h>
#include "../core/debug_tool.h"

#include <boost/bind/bind.hpp>
#include <QtGlobal>
#if QT_VERSION >= 0x050000
    #include <QtConcurrent/QtConcurrentRun>
    #include <QtConcurrent/QtConcurrentMap>
#else
    #include <QtCore/QtConcurrentRun>
    #include <QtCore/QtConcurrentMap>
#endif


#include <plantgl/math/util_math.h>
namespace lpy::python {

using namespace boost::python;
TOOLS_USING_NAMESPACE
PGL_USING_NAMESPACE

/*---------------------------------------------------------------------------*/

#ifdef MULTI_THREADED_LSYSTEM
#define ACQUIRE_RESSOURCE  LsysAcquirer ressource(this);
#define RELEASE_RESSOURCE

#define PRINT_RESSOURCE(msg)
// printf(msg": %i : %i %i %i; %s %i\n",__LINE__,(int)__ressource,(int)this,(int)QThread::currentThread(),(isRunning()?"True":"False"),__ressource->count);
#else
#define ACQUIRE_RESSOURCE
#define PRINT_RESSOURCE(msg)
#define RELEASE_RESSOURCE
#endif

/*---------------------------------------------------------------------------*/

#ifdef MULTI_THREADED_LSYSTEM
Lsystem::LsysRessource::LsysRessource() : mutex() {}
Lsystem::LsysAcquirer::LsysAcquirer(const Lsystem * lsys) : __lsys(lsys) { lsys->acquire(); }
Lsystem::LsysAcquirer::~LsysAcquirer() { __lsys->release(); }
#endif

/*---------------------------------------------------------------------------*/

Lsystem::Lsystem()
#ifdef MULTI_THREADED_LSYSTEM
    : __ressource(std::make_unique<LsysRessource>())
#endif
{
    IncTracker(Lsystem)
    PRINT_RESSOURCE("create")
}

Lsystem::Lsystem(const std::string& filename)
#ifdef MULTI_THREADED_LSYSTEM
    : __ressource(std::make_unique<LsysRessource>())
#endif
{
    read(filename);
    IncTracker(Lsystem)
    PRINT_RESSOURCE("create")
}

Lsystem::Lsystem(const std::string& filename, const boost::python::dict& parameters)
#ifdef MULTI_THREADED_LSYSTEM
    : __ressource(std::make_unique<LsysRessource>())
#endif
{
    read(filename, parameters);
    IncTracker(Lsystem)
    PRINT_RESSOURCE("create")
}

Lsystem::Lsystem(const Lsystem& other)
    : Base(other), __context(other.__context)
#ifdef MULTI_THREADED_LSYSTEM
    , __ressource(std::make_unique<LsysRessource>())
#endif
{
    IncTracker(Lsystem)
    PRINT_RESSOURCE("create")
}

Lsystem& Lsystem::operator=(const Lsystem& other)
{
    Base::operator=(other);
    __context = other.__context;
    return *this;
}

Lsystem::RuleGroup& Lsystem::__group(size_t group)
{ return ensureGroup(group); }

const Lsystem::RuleGroup& Lsystem::__group(size_t group) const
{
    return rules_[group];
}

Lsystem::~Lsystem()
{
 DecTracker(Lsystem)
 clear();
 if(isCurrent())done();
 PRINT_RESSOURCE("delete")
}

void
Lsystem::clear(){
  ACQUIRE_RESSOURCE
  __clear();
  RELEASE_RESSOURCE
}
void
Lsystem::__clear(){
  clearDerivation();
  __context.clear();
  reference_existing_object::apply<Lsystem*>::type converter;
  PyObject* obj = converter( this );
  object real_obj = object( handle<>( obj ) );
  __context.setObject("__lsystem__",real_obj);

}



std::string
Lsystem::str() const {
  ACQUIRE_RESSOURCE
  std::stringstream s;
  // s << "Lsystem:\n";
  s << "Axiom: " << axialTreeString(axiom_) << '\n';

  const auto modules = __context.declaredModules();
  if (!modules.empty()) {
    s << "module ";
    for (auto it = modules.begin(); it != modules.end(); ++it) {
        if (it != modules.begin()) s << ',';
        s << (*it)->name;
    }
    s << '\n';
  }

  s << "derivation length: " << derivationLength_ << '\n';
  s << "production:\n";
  size_t gid = 0;
  for (RuleGroupList::const_iterator g = rules_.begin(); g != rules_.end(); ++g){
          if (gid != 0){
            s << "group: " << gid << std::endl;
            s << "production:\n";
          }
          for (RuleSet::const_iterator   i = g->production.begin();
              i != g->production.end(); i++){
                  s << i->str() << '\n';
          }
          if(!g->decomposition.empty()){
              s << "decomposition:\n";
              if (gid == 0)
                s << "maximum depth:"  << decompositionDepth_ << '\n';
              for (RuleSet::const_iterator i = g->decomposition.begin();
                  i != g->decomposition.end(); i++){
                      s << i->str()+'\n';
              }
          }
          if(!g->interpretation.empty()){
              s << "interpretation:\n";
              if (gid == 0)
                s << "maximum depth:"  << interpretationDepth_ << '\n';
              for (RuleSet::const_iterator i = g->interpretation.begin();
                  i != g->interpretation.end(); i++){
                      s << i->str()+'\n';
              }
          }
          ++gid;
  }
  s << "endlsystem";
  return s.str();
  RELEASE_RESSOURCE
}

std::string
Lsystem::code()  {
  ACQUIRE_RESSOURCE
  std::stringstream s;
  s << "Lsystem:\n";
  s << "Axiom: " << axialTreeString(axiom_) << '\n';
  s << "derivation length: " << derivationLength_ << '\n';
  s << "production:\n";
  size_t gid = 0;
  for (Lsystem::RuleGroupList::iterator g = rules_.begin(); g != rules_.end(); ++g){
          if (gid != 0){
            s << "group: " << gid << std::endl;
            s << "production:\n";
          }
          for (RuleSet::iterator   i = g->production.begin(); i != g->production.end(); ++i){
                  s << i->getCode() << '\n';
          }
          if(!g->decomposition.empty()){
              s << "decomposition:\n";
              if (gid == 0)
                s << "maximum depth:"  << decompositionDepth_ << '\n';
              for (RuleSet::iterator i = g->decomposition.begin(); i != g->decomposition.end(); ++i){
                      s << i->getCode()+'\n';
              }
          }
          if(!g->interpretation.empty()){
              s << "interpretation:\n";
              if (gid == 0)
                s << "maximum depth:"  << interpretationDepth_ << '\n';
              for (RuleSet::iterator i = g->interpretation.begin(); i != g->interpretation.end(); ++i){
                      s << i->getCode()+'\n';
              }
          }
          ++gid;
  }
  s << "endlsystem";
  return s.str();
  RELEASE_RESSOURCE
}

bool
Lsystem::isCompiled(){
  ACQUIRE_RESSOURCE
  RuleSet::const_iterator i;
  for (RuleGroupList::const_iterator g = rules_.begin(); g != rules_.end(); ++g)
  {
      for ( i = g->production.begin();    i != g->production.end(); ++i)
          if(!i->isCompiled())return false;
      for ( i = g->decomposition.begin(); i != g->decomposition.end(); ++i)
          if(!i->isCompiled())return false;
      for ( i = g->interpretation.begin();  i != g->interpretation.end(); ++i)
          if(!i->isCompiled())return false;
  }
  return true;
  RELEASE_RESSOURCE
}

void
Lsystem::compile(){
  ACQUIRE_RESSOURCE
  ContextMaintainer m(&__context);
  RuleSet::iterator i;
  for (RuleGroupList::iterator g = rules_.begin();
      g != rules_.end(); ++g)
  {
      for (i = g->production.begin();    i != g->production.end(); ++i)
          i->compile();
      for (i = g->decomposition.begin(); i != g->decomposition.end(); ++i)
          i->compile();
      for (i = g->interpretation.begin();  i != g->interpretation.end(); ++i)
          i->compile();
  }
  RELEASE_RESSOURCE
}

void
Lsystem::__importPyFunctions(){
  ContextMaintainer m(&__context);
  RuleSet::iterator i;
  for (RuleGroupList::iterator g = rules_.begin(); g != rules_.end(); ++g)
  {
      for ( i = g->production.begin();    i != g->production.end(); ++i)
          i->importPyFunction();
      for ( i = g->decomposition.begin(); i != g->decomposition.end(); ++i)
          i->importPyFunction();
      for ( i = g->interpretation.begin();  i != g->interpretation.end(); ++i)
          i->importPyFunction();
  }
}

void Lsystem::read(const std::string& filename, const boost::python::dict& parameters)
{
    clear();
    std::string source;
    try {
        source = core::syntax::readSourceFile(filename);
    } catch (const std::runtime_error& error) {
        const auto message = std::string(error.what()) == "cannot open file"
            ? "No such file or directory." : error.what();
        LsysError("'" + filename + "': " + message);
        return;
    }
    setFilename(filename);
    set(source, nullptr, parameters);
}

void Lsystem::setFilename(const std::string& filename)
{
    __context.setObject("__file__", boost::python::object(filename));
    __context.setObject("__name__", boost::python::object(sourceModuleName(filename)));
}

std::string Lsystem::getFilename() const
{
    if (!__context.hasObject("__file__")) return {};
    return extract<std::string>(__context.getObject("__file__"));
}

LsysRule& Lsystem::__addProductionRule(const std::string& code, size_t group, int lineno, const core::ConsiderFilterPtr filter)
{
    return __addRule(code, eProduction, group, lineno, filter);
}

LsysRule& Lsystem::__addDecompositionRule(const std::string& code, size_t group, int lineno, const core::ConsiderFilterPtr filter)
{
    return __addRule(code, eDecomposition, group, lineno, filter);
}

LsysRule& Lsystem::__addInterpretationRule(const std::string& code, size_t group, int lineno, const core::ConsiderFilterPtr filter)
{
    return __addRule(code, eInterpretation, group, lineno, filter);
}

LsysRule& Lsystem::__addRule(const std::string& source, int type, size_t group, int lineno,
                            const core::ConsiderFilterPtr filter, const core::syntax::RuleNode* node)
{
    const auto kind = type == eDecomposition ? eDecomposition : type == eInterpretation ? eInterpretation : eProduction;
    core::LsystemBuilder<LsysRule, core::ConsiderFilterPtr> builder(*this);
    return builder.addRule(kind, group, filter, [&](std::size_t id, std::size_t groupId, char prefix) {
        return prepareRule(source, lineno, id, groupId, prefix, node);
    });
}

LsysRule Lsystem::prepareRule(const std::string& source, int lineno, std::size_t id, std::size_t group,
                             char prefix, const core::syntax::RuleNode* node)
{
    LsysRule rule(id, group, prefix, lineno);
    if (node) rule.setFromSyntax(*node, source);
    else rule.set(source);
    if (prefix == 'h' && !rule.isContextFree())
        LsysWarning("Interpretation rules should be context free. Contexts not supported for multiple iterations.");
    return rule;
}

void
Lsystem::addProductionRule( const std::string& code, size_t group, const core::ConsiderFilterPtr filter ){
  // ACQUIRE_RESSOURCE
  ContextMaintainer m(&__context);
  LsysRule& r = __addProductionRule(code,group,-1,filter);
  r.compile();
  // RELEASE_RESSOURCE
}

void
Lsystem::addDecompositionRule( const std::string& code, size_t group, const core::ConsiderFilterPtr filter ){
  // ACQUIRE_RESSOURCE
  ContextMaintainer m(&__context);
  LsysRule& r = __addDecompositionRule(code,group,-1,filter);
  r.compile();
  // RELEASE_RESSOURCE
}

void
Lsystem::addInterpretationRule( const std::string& code, size_t group, const core::ConsiderFilterPtr filter ){
  // ACQUIRE_RESSOURCE
  ContextMaintainer m(&__context);
  LsysRule& r = __addInterpretationRule(code,group,-1,filter);
  r.compile();
  // RELEASE_RESSOURCE
}

void Lsystem::addRule(const LsysRule& rule, int type, size_t group)
{
    const auto kind = type == eDecomposition ? eDecomposition : type == eInterpretation ? eInterpretation : eProduction;
    if (kind == eInterpretation && !rule.isContextFree())
        LsysWarning("Interpretation rules should be context free. Contexts not supported for multiple iterations.");
    registerRule(rule, kind, group);
}

void Lsystem::addRule(const std::string& rule, int type, size_t group, const core::ConsiderFilterPtr filter)
{
    ContextMaintainer context(&__context);
    __addRule(rule, type, group, -1, filter).compile();
}

void Lsystem::addSubLsystem(const std::string& lfile)
{
	addSubLsystem(Lsystem(lfile));
}

void Lsystem::addSubLsystem(const Lsystem& subsystem)
{
    printf("Add info from sublsystem '%s'\n", subsystem.getFilename().c_str());
    if (this != &subsystem) context()->importContext(*subsystem.context());
    appendRules(subsystem);
}

void Lsystem::setAxiom(const core::AxialTree& axiom)
{
    ACQUIRE_RESSOURCE
    Base::setAxiom(axiom);
}

pgl_hash_map_string<std::string> Lsystem::get_rule_fonction_table() const
{
  pgl_hash_map_string<std::string> result;
  for(RuleGroupList::const_iterator it = rules_.begin(); it != rules_.end(); ++it)
	{
		for(RuleSet::const_iterator itr = it->production.begin(); itr != it->production.end(); ++itr)
		{ result[itr->functionName()] = itr->name(); }
		for(RuleSet::const_iterator itr = it->decomposition.begin(); itr != it->decomposition.end(); ++itr)
		{ result[itr->functionName()] = itr->name(); }
		for(RuleSet::const_iterator itr = it->interpretation.begin(); itr != it->interpretation.end(); ++itr)
		{ result[itr->functionName()] = itr->name(); }
	}
  return result;
}

RulePtrMap Lsystem::__getRules(eRuleType type, size_t group, eDirection direction, bool* hasQuery)
{ return selectRules(type, group, direction, hasQuery); }

core::AxialTree Lsystem::stepProduction(core::AxialTree& source, const RulePtrMap& rules, bool query, bool& matched,
                                  eDirection direction)
{
    if (auto debugger = getDebugger()) {
        const auto owner = debuggerOwner_;
        return __debugStep(source, rules, query, matched, direction, *debugger);
    }
    return __step(source, rules, query, matched, direction);
}

core::AxialTree Lsystem::__debugStep(core::AxialTree& source, const RulePtrMap& rules, bool query, bool& matched,
                              eDirection direction, Debugger& debugger)
{
    ContextMaintainer context(&__context);
    matched = false;
    if (source.empty()) return source;
    if (query) __turtle_interpretation(source, __context.envturtle);
    const auto execute = [&](const LsysRule& rule, core::AxialTree& destination, const ArgList& arguments,
                             core::AxialTree::const_iterator first, core::AxialTree::const_iterator last,
                             size_t* length, eDirection dir) {
        try {
            return rule.applyTo(destination, arguments, length, dir) ? RuleAttempt::Applied : RuleAttempt::Declined;
        } catch (const error_already_set&) {
            if (!debugger.error_match(first, last, destination, &rule, arguments)) throw;
            PyErr_Clear();
            return dir == eForward ? RuleAttempt::IgnoredError : RuleAttempt::Declined;
        }
    };
    auto result = debugRewrite(source, rules, direction, debugger, execute);
    matched = result.matched;
    return std::move(result.output);
}

core::AxialTree Lsystem::__step(core::AxialTree& source, const RulePtrMap& rules, bool query, bool& matched, eDirection direction)
{
    if (__context.multicoreProcessing()) return __parallelStep(source, rules, query, matched, direction);
    ContextMaintainer context(&__context);
    if (query && !source.empty()) __turtle_interpretation(source, __context.envturtle);
    auto result = rewriteRange(source, rules, 0, source.size(), direction, true, __context.brackectMappingOptimLevel());
    matched = result.matched;
    return std::move(result.output);
}

namespace {
using PythonDerivation = LPY(core::Lsystem)<LsysRule>;

PythonDerivation::RewriteResult partialStep(size_t begin, size_t length, const core::AxialTree& source,
                                            const RulePtrMap& rules, eDirection direction)
{
    return PythonDerivation::rewriteRange(source, rules, begin, length, direction, false, 1);
}

void assemble(PythonDerivation::RewriteResult& result, const PythonDerivation::RewriteResult& piece)
{
    result.output += piece.output;
    result.matched = result.matched || piece.matched;
}
} // namespace

core::AxialTree Lsystem::partial_derivation(core::AxialTree& source, size_t begin, size_t length)
{
    ContextMaintainer context(&__context);
    return partialRewrite(source, begin, length, {getDirection(), __context.getGroup()});
}

core::AxialTree Lsystem::__parallelStep(core::AxialTree& source, const RulePtrMap& rules, bool query,
                                  bool& matched, eDirection direction)
{
    ContextMaintainer context(&__context);
    matched = false;
    if (source.empty()) return source;
    if (query) __turtle_interpretation(source, __context.envturtle);

    const auto workers = static_cast<size_t>(std::max(1, QThreadPool::globalInstance()->maxThreadCount() - 1));
    const auto chunk = 1 + (source.size() - 1) / workers;
    QList<size_t> positions;
    for (size_t start = 0; start < source.size(); start += chunk) positions.push_back(start);
    QFuture<PythonDerivation::RewriteResult> future = QtConcurrent::mappedReduced(positions,
        boost::bind(partialStep, boost::placeholders::_1, chunk, source, rules, direction),
        assemble, QtConcurrent::OrderedReduce | QtConcurrent::SequentialReduce);
    future.waitForFinished();
    auto result = future.result();
    matched = result.matched;
    return std::move(result.output);
}

core::AxialTree Lsystem::__stepWithMatching(core::AxialTree& source, const RulePtrMap& rules, bool query, core::StringMatching& matching)
{
    ContextMaintainer context(&__context);
    if (source.empty()) return source;
    if (query) lpy::python::turtle_interpretation(source, __context.turtle);
    matching.clear();
    const auto apply = [&](const LsysRule& rule, core::AxialTree& destination, const ArgList& arguments,
                           core::AxialTree::const_iterator position, core::AxialTree::const_iterator next, eDirection direction) {
        size_t length = 0;
        if (!rule.applyTo(destination, arguments, &length, direction)) return false;
        matching.append(std::distance(position, next), length);
        return true;
    };
    const auto identity = [&](core::AxialTree::const_iterator, const core::AxialTree&) { matching.addIdentity(1); };
    return rewriteRange(source, rules, 0, source.size(), eForward, true, 1, apply, identity).output;
}

core::AxialTree Lsystem::__recursiveSteps(core::AxialTree& source, const RulePtrMap& rules, size_t depth, bool& matched)
{
    ContextMaintainer context(&__context);
    auto result = recursiveStep(source, rules, depth);
    matched = result.matched;
    return std::move(result.output);
}


template<class Interpreter>
core::AxialTree Lsystem::__interpretWithRules(core::AxialTree& source, const RulePtrMap& rules, Interpreter& interpreter,
                                       size_t depth, bool collect)
{
    core::AxialTree output;
    if (source.empty()) return output;
    auto initial = interpreter.init(source);
    for (auto& module : initial) interpreter.interpret(module);
    if (collect) output += initial;
    interpreter.start();
    traverseInterpretation(source, rules, depth, interpreter, collect ? &output : nullptr);
    auto final = interpreter.finalize(source);
    for (auto& module : final) interpreter.interpret(module);
    interpreter.stop();
    if (collect) output += final;
    return output;
}

struct TurtleInterpreter {
		TurtleInterpreter(Turtle& t, boost::python::object& pyt, LsysContext& c) : turtle(t), pyturtle(pyt), context(c)  {}
		Turtle& turtle;
        boost::python::object pyturtle;
        LsysContext& context;

		static inline bool earlyReturn() { return false; }

        inline core::AxialTree init(const core::AxialTree& workingstring)
        {
          turtle.start();
          turtle.setNoId();
          return context.startInterpretation(pyturtle, workingstring);
        }

        inline core::AxialTree finalize(const core::AxialTree& workingstring)
        {
          turtle.setNoId();
          return context.endInterpretation(pyturtle, workingstring);
        }


        inline void start()
        { turtle.setId(0); }

		inline void stop()
		{ turtle.stop();
		  if (!turtle.emptyStack()){
			printf("Turtle stack size : %lu\n",turtle.getStack().size());
			LsysError("Ill-formed string in interpretation: unmatched brackets");
			}
		}

		inline void interpret(core::ParamModule& module){
			  interpretTreeModule(module, turtle);
		}
		inline void incId(size_t nb = 1){
              turtle.incId(nb);
		}

        inline void parameters(ArgList& args) {
            if (context.turtle_in_interpretation)
                args.push_front(pyturtle);
        }
	};

struct TurtleStepInterpreter {
		TurtleStepInterpreter(PglTurtle& t, boost::python::object& pyt, LsysContext& c) : turtle(t), pyturtle(pyt), context(c), timer(c.get_animation_timestep()) {}

		PglTurtle& turtle;
    boost::python::object pyturtle;
		LsysContext& context;
		PGL(Sequencer) timer;

		inline bool earlyReturn() { return context.isEarlyReturnEnabled(); }

        inline core::AxialTree init(const core::AxialTree& workingstring)
        { turtle.start(); turtle.setNoId(); return context.startInterpretation(pyturtle, workingstring); }

        inline core::AxialTree finalize(const core::AxialTree& workingstring)
        { turtle.setNoId(); return context.endInterpretation(pyturtle, workingstring); }

		inline void start()
		{ turtle.setId(0); context.enableEarlyReturn(false); }

		inline void stop()
		{
			if(!context.isEarlyReturnEnabled()){
				turtle.stop();
				if (!turtle.emptyStack()){
					printf("Turtle stack size : %lu\n",turtle.getStack().size());
					LsysError("Ill-formed string in interpretation: unmatched brackets");
				}
				else {
					timer.touch();
					lpy::python::plot(turtle.getScene());
					displayMessage("");
				}
			}
			else { turtle.reset(); }
		}

		inline void interpret(core::ParamModule& module){
			 interpretTreeModule(module, turtle);
			 timer.touch();
			 if (module.getClass() && module.getClass()->isPredefined()){
				lpy::python::plot(turtle.partialView());
			 }
			 displayMessage(ParamModule(module).str());
			 timer.setTimeStep(context.get_animation_timestep());
		}

		inline void incId(size_t nb = 1){
              turtle.incId(nb);
		}

        inline void parameters(ArgList& args) {
            if (context.turtle_in_interpretation)
                args.push_front(pyturtle);
        }
	};
void
Lsystem::__recursiveStepInterpretation(core::AxialTree& workingstring,
				                const RulePtrMap& ruleset,
                                PglTurtle& t,
                                boost::python::object& pyturtle,
                                size_t maxdepth)
{



	TurtleStepInterpreter i(t,pyturtle,__context);
    __interpretWithRules(workingstring, ruleset, i, maxdepth, false);
}


core::AxialTree
Lsystem::derive(  const core::AxialTree& wstring,
                  size_t starting_iter ,
                  size_t nb_iter ,
                  bool previouslyinterpreted ){
  ACQUIRE_RESSOURCE
  enableEarlyReturn(false);
  if ( (rules_.empty() || wstring.empty()) && __context.return_if_no_matching )return wstring;
  ContextMaintainer c(&__context);
  core::AxialTree res = __derive(starting_iter,nb_iter,wstring,previouslyinterpreted);
  enableEarlyReturn(false);
  return res;
  RELEASE_RESSOURCE
}




core::AxialTree
Lsystem::__derive( size_t starting_iter ,
                    size_t nb_iter ,
                    const core::AxialTree& wstring,
                    bool previouslyinterpreted){
  __context.frameDisplay(true);
  core::AxialTree workstring = wstring;
  if(starting_iter == 0) {
	__context.setIterationNb(1);
    __apply_pre_process(workstring,false);
  }
  if ( (rules_.empty() || workstring.empty()) && __context.return_if_no_matching ){
	  if(starting_iter+nb_iter == derivationLength_) {
		__context.setIterationNb(derivationLength_);
        __apply_post_process(workstring,false);
	  }
	  return workstring;
  }
  if (!workstring.empty() && nb_iter > 0 && (!empty() || !__context.return_if_no_matching)) {
      if (isEarlyReturnEnabled()) return workstring;
      const auto before = [&](core::AxialTree& source, size_t index) {
          if (__context.isSelectionAlwaysRequired() || __context.isSelectionRequested()) {
              std::vector<uint_t> selected;
              if (__context.isSelectionRequested()) {
                  selected.push_back(waitSelection(__context.getSelectionMessage()));
                  __context.selectionAquired();
              } else selected = getSelection();
              const auto size = source.size();
              std::sort(selected.begin(), selected.end());
              size_t added = 0;
              for (const auto position : selected) {
                  if (position < size) source.insertAt(position + added++, ParamModule("X"));
              }
          }
          __lastcomputedscene = ScenePtr();
          __context.frameDisplay(index == nb_iter - 1);
          __context.setIterationNb(starting_iter + index + 1);
          __apply_pre_process(source, true);
          const auto direction = getDirection();
          const auto group = __context.getGroup();
          if (group > nbGroups()) LsysWarning("Group not valid.");
          __currentGroup = group;
          return IterationControl{direction, group};
      };
      const auto after = [&](core::AxialTree& source, size_t index) {
          if (__context.hasEndEachFunction()) __lastcomputedscene = __apply_post_process(source);
          if (isEarlyReturnEnabled()) return false;
          if (index + 1 < nb_iter && __context.isSelectionRequested()) __plot(source, true);
          return true;
      };
      const auto completed = deriveSteps(workstring, nb_iter, __context.return_if_no_matching, previouslyinterpreted,
                                         before, after);
      if (starting_iter + completed == derivationLength_ && __context.hasEndFunction())
          __lastcomputedscene = __apply_post_process(workstring, false);
  }
  return workstring;
}

core::AxialTree
Lsystem::decompose( const core::AxialTree& workstring  )
{
  ACQUIRE_RESSOURCE
  enableEarlyReturn(false);
  ContextMaintainer c(&__context);
  core::AxialTree res = __decompose(workstring);
  enableEarlyReturn(false);
  return res;
  RELEASE_RESSOURCE

}

core::AxialTree
Lsystem::__decompose( const core::AxialTree& wstring){
    const auto group = __context.getGroup();
    if (!wstring.empty() && !empty() && group > nbGroups()) LsysWarning("Group not valid.");
    return decomposeString(wstring, group);
}

void
Lsystem::__apply_pre_process(core::AxialTree& workstring, bool starteach)
{
	// Call endeach function
	object result;
	switch (starteach?__context.getStartEachNbArgs():__context.getStartNbArgs()){
		default:
		case 0:
			result = starteach ? __context.startEach() : __context.start();
			break;
		case 1:
			result = starteach ? __context.startEach(workstring) : __context.start(workstring);
			break;
	}
	// Check result of starteach function
    if (result != object())
	    workstring = extract<core::AxialTree>(result)();
}

ScenePtr
Lsystem::__apply_post_process(core::AxialTree& workstring, bool endeach)
{
	// Call endeach function
	object result;
	ScenePtr rep;
	switch (endeach?__context.getEndEachNbArgs():__context.getEndNbArgs()){
		default:
		case 0:
			result = endeach ? __context.endEach() : __context.end();
				break;
		case 1:
			result = endeach ? __context.endEach(workstring) : __context.end(workstring);
				break;
		case 2:
				// if a frame should be displayed, representation is computed
				if(__context.isFrameDisplayed()) {
					__turtle_interpretation(workstring,__context.turtle,__context.pyturtle());
					rep = __context.turtle.getScene();
				}
				result = endeach ? __context.endEach(workstring,rep) : __context.end(workstring,rep);
				break;
	}
	// Check result of endeach function
	if(PyTuple_Check(result.ptr()) && len(result) >= 2){
		if (result[0] != object()) {
            workstring = extract<core::AxialTree>(result[0])();
        }
		if (result[1] == object()) rep = ScenePtr();
		else rep = extract<ScenePtr>(result[1])();
	}
	else if (result != object()){
		extract<ScenePtr> scextract(result);
		if(scextract.check())rep = scextract();
		else {
			workstring = extract<core::AxialTree>(result)();
			rep = ScenePtr();
		}
	}
	return rep;
}


void
Lsystem::plot( core::AxialTree& workstring, bool checkLastComputedScene ){
    ACQUIRE_RESSOURCE
    __plot(workstring,checkLastComputedScene);
    RELEASE_RESSOURCE
}

void
Lsystem::turtle_interpretation( core::AxialTree& workstring, PGL::Turtle& t )
{
  ACQUIRE_RESSOURCE
  __turtle_interpretation(workstring,t);
  RELEASE_RESSOURCE
}

ScenePtr Lsystem::sceneInterpretation( core::AxialTree& workstring )
{
  ACQUIRE_RESSOURCE
  __turtle_interpretation(workstring,__context.turtle,__context.pyturtle());
  return __context.turtle.getScene();
  RELEASE_RESSOURCE
}

void Lsystem::stepInterpretation(core::AxialTree& wstring)
{
  ACQUIRE_RESSOURCE
  if ( wstring.empty() )return;
  bool homHasQuery = false;
  RulePtrMap interpretation = __getRules(eInterpretation,__currentGroup,eForward,&homHasQuery);
  __recursiveStepInterpretation(wstring,interpretation,__context.turtle,__context.pyturtle(),interpretationDepth_);
  RELEASE_RESSOURCE
}


core::AxialTree
Lsystem::interpret(core::AxialTree& wstring){
  ACQUIRE_RESSOURCE
  return __homomorphism(wstring);
  RELEASE_RESSOURCE
}

core::AxialTree Lsystem::__homomorphism(core::AxialTree& source)
{ return __interpretWithTurtle(source, __context.turtle, __context.pyturtle(), true); }

void Lsystem::__turtle_interpretation(core::AxialTree& source, PGL::Turtle& turtle, boost::python::object pyturtle)
{ __interpretWithTurtle(source, turtle, std::move(pyturtle), false); }

core::AxialTree Lsystem::__interpretWithTurtle(core::AxialTree& source, PGL::Turtle& turtle, boost::python::object pyturtle,
                                       bool collect)
{
    if (source.empty()) return {};
    if (pyturtle == boost::python::object()) pyturtle = boost::python::object(boost::cref(turtle));
    const auto rules = __getRules(eInterpretation, __currentGroup, eForward);
    if (!rules.empty()) {
        ContextMaintainer context(&__context);
        TurtleInterpreter interpreter(turtle, pyturtle, __context);
        return __interpretWithRules(source, rules, interpreter, interpretationDepth_, collect);
    }

    // Direct turtle interpretation finishes the turtle before EndInterpretation.
    turtle.start();
    turtle.setNoId();
    auto initial = __context.startInterpretation(pyturtle, source);
    for (auto& module : initial) interpretTreeModule(module, turtle);
    turtle.setId(0);
    turtle_do_interpretation(source, turtle);
    turtle.setNoId();
    auto final = __context.endInterpretation(pyturtle, source);
    if (collect) {
        initial += source;
        initial += final;
    }
    for (auto& module : final) interpretTreeModule(module, turtle);
    return collect ? initial : core::AxialTree{};
}

void
Lsystem::__plot( core::AxialTree& workstring, bool checkLastComputedScene){
	ScenePtr result;
	if (checkLastComputedScene) {
		result = __lastcomputedscene;
	}
	if (is_null_ptr(result)) {
		__turtle_interpretation(workstring,__context.turtle,__context.pyturtle());
		result = __context.turtle.getScene();
	}
    lpy::python::plot(result);
	__context.postDraw();
}

// #include <plantgl/gui/viewer/pglapplication.h>

core::AxialTree
Lsystem::animate(const core::AxialTree& workstring,double dt,size_t beg,size_t nb_iter){
    ACQUIRE_RESSOURCE
    ContextMaintainer c(&__context);
    enableEarlyReturn(false);
    core::AxialTree tree = workstring;
    __context.set_animation_timestep(dt);
	__context.setAnimationEnabled(true);
    Sequencer timer(dt);
    timer.touch();
    __plot(tree);
    if (nb_iter > 0 && !isEarlyReturnEnabled()){
	  for (size_t i = beg; i < beg+nb_iter; i++){
	    tree = __derive(i,1,tree,true);
		if(__context.isFrameDisplayed()) {
			timer.touch();
			__plot(tree,true);
		}
        timer.setTimeStep(__context.get_animation_timestep());
        if(isEarlyReturnEnabled()) break;
	  }
	}
	__context.setAnimationEnabled(false);
    enableEarlyReturn(false);
    return tree;
    RELEASE_RESSOURCE
}


std::string conv_number(size_t num, size_t fill){
  std::stringstream ss;
  ss.fill('0');
  ss.width(fill);
  ss << num;
  return ss.str();
}

void
Lsystem::record(const std::string& prefix,
				const core::AxialTree& workstring,
				size_t beg, size_t nb_iter,
                const std::string& suffix){
    ACQUIRE_RESSOURCE
    enableEarlyReturn(false);
    core::AxialTree tree = workstring;
    ContextMaintainer c(&__context);
	__context.setAnimationEnabled(true);
    __plot(tree);
	int fill = (int)ceil(log10((float)beg+nb_iter+1));
	saveImage(prefix+conv_number(beg,fill)+"."+suffix,suffix);
    if (nb_iter > 0){
	  for (size_t i = beg+1; i <= beg+nb_iter; i++){
		tree = __derive(i-1,1,tree,true);
		if(__context.isFrameDisplayed()) {
			__plot(tree,true);
		}
		saveImage(prefix+conv_number(i,fill)+"."+suffix,suffix);
        if(isEarlyReturnEnabled()) break;
	  }
	}
	__context.setAnimationEnabled(false);
    enableEarlyReturn(false);
    RELEASE_RESSOURCE
}


void Lsystem::enableEarlyReturn(bool val)
{
	__context.enableEarlyReturn(val);
}

bool Lsystem::isEarlyReturnEnabled()
{
	return __context.isEarlyReturnEnabled();
}


#ifdef MULTI_THREADED_LSYSTEM
void Lsystem::acquire() const
{
   if (!__ressource->mutex.tryLock()){
       // std::cerr << "Concurrent Access of the Lsystem" << std::endl;
	   LsysError("Concurrent Access of the Lsystem");
   }
}

void Lsystem::release() const
{
   __ressource->mutex.unlock();
}
#endif

bool Lsystem::isRunning() const
{
#ifdef MULTI_THREADED_LSYSTEM
   if (!__ressource->mutex.tryLock()) return true;
   __ressource->mutex.unlock();
   return false;
#else
   return false;
#endif
}

void
Lsystem::forceRelease(){
#ifdef MULTI_THREADED_LSYSTEM
	if(isRunning()) release();
#endif
}
/*---------------------------------------------------------------------------*/

Lsystem::Debugger::~Debugger()  { }

/*---------------------------------------------------------------------------*/

} // namespace lpy::python
