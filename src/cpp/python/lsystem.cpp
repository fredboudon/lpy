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
#include "../interpretation.h"
#include "../plot.h"
#include "../tracker.h"
#include <QtCore/QThread>
#include <QtCore/QFileInfo>
#include <QtCore/QDir>
#include <plantgl/tool/sequencer.h>
#include "../debug_tool.h"

#include <boost/bind/bind.hpp>

using namespace boost::python;
TOOLS_USING_NAMESPACE
PGL_USING_NAMESPACE
LPY_USING_NAMESPACE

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
  s << "Axiom: " << axiom_.str() << '\n';

  if(!__context.__modules.empty()){
	s << "module ";
	for(ModuleClassList::const_iterator it = __context.__modules.begin();
		it != __context.__modules.end(); ++it){
		if(it != __context.__modules.begin()) s << ',';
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
  s << "Axiom: " << axiom_.str() << '\n';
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

#include <fstream>

void
Lsystem::read(const std::string& filename,
			  const boost::python::dict& parameters){
  clear();
  std::ifstream file(filename.c_str());
  if(file){
    setFilename(filename);

/* This part raise seg fault while trying to read certain lpy files.
 * It is replaced by the usage of file.rdbuf here below. TC. nov 2009
 *
 * std::string content;
#define bufsize 100000
	char text[bufsize+1];
	text[bufsize] = '\0';
	while(!file.eof()){
		file.read(text,bufsize);
	  content += std::string(text);
	}
	set(content);
*/

  std::stringstream buffer;
  buffer << file.rdbuf();
  file.close();
  //std::cout << "buffer : " << buffer.str() << '\n';
  //std::cout << "Taille du buffer : " << buffer.str().size() << '\n';
  set(buffer.str(),NULL,parameters);
  }
  else {
	LsysError('\''+filename+"': No such file or directory.");
  }
}

void Lsystem::setFilename( const std::string& filename )
{
    __context.setObject("__file__",boost::python::object(filename));
    std::string name =  QFileInfo(filename.c_str()).baseName().toStdString();
    __context.setObject("__name__",boost::python::object(name));
	// std::string path =  QFileInfo(filename.c_str()).absoluteDir().path().toStdString();
    // __context.setObject("__path__",boost::python::object(path));
}

std::string Lsystem::getFilename( ) const
{
    if(__context.hasObject("__file__"))
        return extract<std::string>(__context.getObject("__file__"));
    else return std::string();
}

std::string Lsystem::getShortFilename( ) const
{
    std::string filename = getFilename();
    if (filename.empty())return filename;
    else return QFileInfo(filename.c_str()).fileName().toStdString();
}

LsysRule& Lsystem::__addProductionRule(const std::string& code, size_t group, int lineno, const ConsiderFilterPtr filter)
{
    LsysRule rule(nbRules(eProduction, group), group, 'p', lineno);
    rule.set(code);
    rule.consider(filter);
    return registerRule(std::move(rule), eProduction, group);
}

LsysRule& Lsystem::__addDecompositionRule(const std::string& code, size_t group, int lineno, const ConsiderFilterPtr filter)
{
    LsysRule rule(nbRules(eDecomposition, group), group, 'd', lineno);
    rule.set(code);
    rule.consider(filter);
    return registerRule(std::move(rule), eDecomposition, group);
}

LsysRule& Lsystem::__addInterpretationRule(const std::string& code, size_t group, int lineno, const ConsiderFilterPtr filter)
{
    LsysRule rule(nbRules(eInterpretation, group), group, 'h', lineno);
    rule.set(code);
    rule.consider(filter);
    if (!rule.isContextFree()) LsysWarning("Interpretation rules should be context free. Contexts not supported for multiple iterations.");
    return registerRule(std::move(rule), eInterpretation, group);
}

LsysRule&
Lsystem::__addRule( const std::string& rule, int type, size_t group, int lineno, const ConsiderFilterPtr filter ){
  switch(type){
  case 1:
	return __addDecompositionRule(rule,group,lineno,filter);
	break;
  case 2:
	return __addInterpretationRule(rule,group,lineno,filter);
	break;
  default:
	return __addProductionRule(rule,group,lineno,filter);
	break;
  }
}

void
Lsystem::addProductionRule( const std::string& code, size_t group, const ConsiderFilterPtr filter ){
  // ACQUIRE_RESSOURCE
  ContextMaintainer m(&__context);
  LsysRule& r = __addProductionRule(code,group,-1,filter);
  r.compile();
  // RELEASE_RESSOURCE
}

void
Lsystem::addDecompositionRule( const std::string& code, size_t group, const ConsiderFilterPtr filter ){
  // ACQUIRE_RESSOURCE
  ContextMaintainer m(&__context);
  LsysRule& r = __addDecompositionRule(code,group,-1,filter);
  r.compile();
  // RELEASE_RESSOURCE
}

void
Lsystem::addInterpretationRule( const std::string& code, size_t group, const ConsiderFilterPtr filter ){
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

void Lsystem::addRule(const std::string& rule, int type, size_t group, const ConsiderFilterPtr filter)
{
    ContextMaintainer context(&__context);
    __addRule(rule, type, group, -1, filter).compile();
}

bool Lsystem::empty() const { return Base::empty(); }
size_t Lsystem::nbGroups() const { return Base::nbGroups(); }
size_t Lsystem::nbTotalRules() const { return Base::nbTotalRules(); }
size_t Lsystem::nbProductionRules(size_t group) const { return nbRules(eProduction, group); }
size_t Lsystem::nbDecompositionRules(size_t group) const { return nbRules(eDecomposition, group); }
size_t Lsystem::nbInterpretationRules(size_t group) const { return nbRules(eInterpretation, group); }

void Lsystem::addSubLsystem(const std::string& lfile)
{
	addSubLsystem(Lsystem(lfile));
}

void Lsystem::addSubLsystem(const Lsystem& sublsystem)
{
	printf("Add info from sublsystem '%s'\n",sublsystem.getFilename().c_str());
	context()->importContext(*sublsystem.context());
	size_t groupid = 0;
	for(std::vector<RuleGroup>::const_iterator itg = sublsystem.rules_.begin(); itg != sublsystem.rules_.end(); ++itg, ++groupid)
	{
		RuleGroup& rg = __group(groupid);
		rg.production.insert(rg.production.end(), itg->production.begin(),itg->production.end());
		rg.decomposition.insert(rg.decomposition.end(),itg->decomposition.begin(),itg->decomposition.end());
		rg.interpretation.insert(rg.interpretation.end(), itg->interpretation.begin(),itg->interpretation.end());



	}

    ++ruleRevision_;
}

void
Lsystem::setAxiom( const AxialTree& axiom ){
  ACQUIRE_RESSOURCE
  axiom_ = axiom;
  RELEASE_RESSOURCE
}


const AxialTree&
Lsystem::getAxiom( ) const {
  return axiom_;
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

AxialTree Lsystem::stepProduction(AxialTree& source, const RulePtrMap& rules, bool query, bool& matched,
                                  eDirection direction)
{
    if (hasDebugger()) return __debugStep(source, rules, query, matched, direction, *__debugger);
    return __step(source, rules, query, matched, direction);
}

AxialTree Lsystem::__debugStep(AxialTree& source, const RulePtrMap& rules, bool query, bool& matched,
                              eDirection direction, Debugger& debugger)
{
    ContextMaintainer context(&__context);
    matched = false;
    if (source.empty()) return source;
    if (query) __turtle_interpretation(source, __context.envturtle);
    debugger.begin(source, direction);
    const AxialTree& original = source;
    const auto apply = [&](const LsysRule& rule, AxialTree& destination, const ArgList& arguments,
                           AxialTree::const_iterator position, AxialTree::const_iterator next, eDirection dir) {
        const auto first = dir == eForward ? position : next == original.end() ? original.begin() : std::next(next);
        const auto last = dir == eForward ? next : std::next(position);
        size_t length = 0;
        bool applied = false;
        try {
            applied = rule.applyTo(destination, arguments, &length, dir);
        } catch (const error_already_set&) {
            if (!debugger.error_match(first, last, destination, &rule, arguments)) throw;
            PyErr_Clear();
            if (dir == eForward) return false;
        }
        if (debugger.shouldStop(first, last, &rule)) {
            if (applied) debugger.total_match(first, last, destination, length, &rule, arguments);
            else debugger.partial_match(first, last, destination, &rule, arguments);
        }
        return applied;
    };
    const auto identity = [&](AxialTree::const_iterator position, const AxialTree& destination) {
        if (debugger.shouldStop(position)) debugger.identity(position, destination);
    };
    auto result = rewriteRange(source, rules, 0, source.size(), direction, true, 1, apply, identity);
    matched = result.matched;
    debugger.end(result.output);
    return std::move(result.output);
}

AxialTree Lsystem::__step(AxialTree& source, const RulePtrMap& rules, bool query, bool& matched, eDirection direction)
{
    if (__context.multicoreProcessing()) return __parallelStep(source, rules, query, matched, direction);
    ContextMaintainer context(&__context);
    if (query && !source.empty()) __turtle_interpretation(source, __context.envturtle);
    auto result = rewriteRange(source, rules, 0, source.size(), direction, true, __context.brackectMappingOptimLevel());
    matched = result.matched;
    return std::move(result.output);
}

#include <QtGlobal>
#if QT_VERSION >= 0x050000
    #include <QtConcurrent/QtConcurrentRun>
    #include <QtConcurrent/QtConcurrentMap>
#else
    #include <QtCore/QtConcurrentRun>
    #include <QtCore/QtConcurrentMap>
#endif

namespace {
using PythonDerivation = LPY(core::Lsystem)<LsysRule>;

PythonDerivation::RewriteResult partialStep(size_t begin, size_t length, const AxialTree& source,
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

AxialTree Lsystem::partial_derivation(AxialTree& source, size_t begin, size_t length)
{
    ContextMaintainer context(&__context);
    return partialRewrite(source, begin, length, {getDirection(), __context.getGroup()});
}

AxialTree Lsystem::__parallelStep(AxialTree& source, const RulePtrMap& rules, bool query,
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

AxialTree Lsystem::__stepWithMatching(AxialTree& source, const RulePtrMap& rules, bool query, StringMatching& matching)
{
    ContextMaintainer context(&__context);
    if (source.empty()) return source;
    if (query) LPY::turtle_interpretation(source, __context.turtle);
    matching.clear();
    const auto apply = [&](const LsysRule& rule, AxialTree& destination, const ArgList& arguments,
                           AxialTree::const_iterator position, AxialTree::const_iterator next, eDirection direction) {
        size_t length = 0;
        if (!rule.applyTo(destination, arguments, &length, direction)) return false;
        matching.append(std::distance(position, next), length);
        return true;
    };
    const auto identity = [&](AxialTree::const_iterator, const AxialTree&) { matching.addIdentity(1); };
    return rewriteRange(source, rules, 0, source.size(), eForward, true, 1, apply, identity).output;
}

AxialTree Lsystem::__recursiveSteps(AxialTree& source, const RulePtrMap& rules, size_t depth, bool& matched)
{
    ContextMaintainer context(&__context);
    auto result = recursiveStep(source, rules, depth);
    matched = result.matched;
    return std::move(result.output);
}


template<class Interpreter>
AxialTree Lsystem::__gRecursiveInterpretationString(AxialTree& workingstring,
										 const RulePtrMap& ruleset,
										 Interpreter& interpreter,
										 size_t maxdepth,
										 bool withid)
{
  ContextMaintainer c(&__context);
  if( workingstring.empty()) return workingstring;
  AxialTree::iterator _itn = workingstring.begin();

  AxialTree::const_iterator _it = workingstring.begin();
  AxialTree::const_iterator _it3 = _it;
  AxialTree::const_iterator _endit = workingstring.end();
  AxialTree targetstring;
  targetstring.reserve(workingstring.size());

  size_t dist = 0;
  if (withid)  {
      AxialTree initturtle = interpreter.init(workingstring);
      for(AxialTree::iterator _itl = initturtle.begin(); _itl != initturtle.end(); ++_itl)
            interpreter.interpret(_itl);
      interpreter.start();
      targetstring += initturtle;
  }
  while ( _it != _endit && !interpreter.earlyReturn() ) {
      if ( _it->isCut() ){
	      _it3 = _it;
          _it = workingstring.endBracket(_it3);
          dist = distance(_it3,_it);
          _itn += dist;
          if(withid)interpreter.incId(dist);
      }
      else{
          AxialTree ltargetstring;
          bool match = false;
		      const RulePtrSet& mruleset = ruleset[_it->getClassId()];
          for(RulePtrSet::const_iterator _it2 = mruleset.begin();
              _it2 != mruleset.end(); _it2++){
				          ArgList args;
                  if((*_it2)->match(workingstring,_it,ltargetstring,_it3,args)){
                      interpreter.parameters(args);
                      match = (*_it2)->applyTo(ltargetstring,args);
                      if (match) {
                        dist = distance(_it,_it3);
                        _it = _it3;
                        _itn += dist;
                        break;
                      }
                  }
          }
          if (match){
              if(maxdepth > 1) targetstring += __gRecursiveInterpretationString<Interpreter>(ltargetstring,ruleset,interpreter,maxdepth-1,false);
              else {
                 for(AxialTree::iterator _itl = ltargetstring.begin();
                    _itl != ltargetstring.end(); ++_itl){
                    interpreter.interpret(_itl);
                 }
                 targetstring += ltargetstring;
              }
              if(withid)interpreter.incId(dist);
          }
          else {
              interpreter.interpret(_itn);
              if(withid) interpreter.incId();
              targetstring.push_back(_itn);
              ++_it; ++_itn;
          }
      }
  }
  if (withid)  {
      AxialTree finishturtle = interpreter.finalize(workingstring);
      for(AxialTree::iterator _itl = finishturtle.begin(); _itl != finishturtle.end(); ++_itl)
            interpreter.interpret(_itl);
      interpreter.stop();
      targetstring += finishturtle;
  }
  return targetstring;
}

template<class Interpreter>
void Lsystem::__gRecursiveInterpretation(AxialTree& workingstring,
										 const RulePtrMap& ruleset,
										 Interpreter& interpreter,
										 size_t maxdepth,
										 bool withid)
{
  ContextMaintainer c(&__context);
  if( workingstring.empty()) return ;
  AxialTree::iterator _itn = workingstring.begin();

  AxialTree::const_iterator _it = workingstring.begin();
  AxialTree::const_iterator _it3 = _it;
  AxialTree::const_iterator _endit = workingstring.end();
  size_t dist = 0;
  if (withid)  {
      AxialTree initturtle = interpreter.init(workingstring);
      for(AxialTree::iterator _itl = initturtle.begin(); _itl != initturtle.end(); ++_itl)
            interpreter.interpret(_itl);
      interpreter.start();
  }
  while ( _it != _endit && !interpreter.earlyReturn() ) {
      if ( _it->isCut() ){
	      _it3 = _it;
          _it = workingstring.endBracket(_it3);
          dist = distance(_it3,_it);
          _itn += dist;
          if(withid)interpreter.incId(dist);
      }
      else{
          AxialTree ltargetstring;
          bool match = false;
		  const RulePtrSet& mruleset = ruleset[_it->getClassId()];
          for(RulePtrSet::const_iterator _it2 = mruleset.begin();
              _it2 != mruleset.end(); _it2++){
				  ArgList args;
                  if((*_it2)->match(workingstring,_it,ltargetstring,_it3,args)){
                      interpreter.parameters(args);
                      match = (*_it2)->applyTo(ltargetstring,args);
					  if (match) {
						dist = distance(_it,_it3);
						_it = _it3;
						_itn += dist;
						break;
					  }
                  }
          }
          if (match){
              if(maxdepth > 1) __gRecursiveInterpretation<Interpreter>(ltargetstring,ruleset,interpreter,maxdepth-1,false);
              else {
                 for(AxialTree::iterator _itl = ltargetstring.begin();
					 _itl != ltargetstring.end(); ++_itl){
					 interpreter.interpret(_itl);
                 }
              }
              if(withid)interpreter.incId(dist);
          }
          else {
			  interpreter.interpret(_itn);
			  if(withid) interpreter.incId();
			  ++_it; ++_itn;
          }
      }
  }
  if (withid)  {
      AxialTree finishturtle = interpreter.finalize(workingstring);
      for(AxialTree::iterator _itl = finishturtle.begin(); _itl != finishturtle.end(); ++_itl)
            interpreter.interpret(_itl);
      interpreter.stop();
  }
}



	struct TurtleInterpreter {
		TurtleInterpreter(Turtle& t, boost::python::object& pyt, LsysContext& c) : turtle(t), pyturtle(pyt), context(c)  {}
		Turtle& turtle;
        boost::python::object pyturtle;
        LsysContext& context;

		static inline bool earlyReturn() { return false; }

        inline AxialTree init(const AxialTree& workingstring)
        {
          turtle.start();
          turtle.setNoId();
          return context.startInterpretation(pyturtle, workingstring);
        }

        inline AxialTree finalize(const AxialTree& workingstring)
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

		inline void interpret(AxialTree::iterator m){
			  m->interpret(turtle);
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
Lsystem::__recursiveInterpretation(AxialTree& workingstring,
				                const RulePtrMap& ruleset,
                                Turtle& t,
                                boost::python::object& pyturtle,
                                size_t maxdepth)
{


	TurtleInterpreter i (t, pyturtle,__context);
	__gRecursiveInterpretation<TurtleInterpreter>(workingstring,ruleset,i,maxdepth);
}

AxialTree
Lsystem::__recursiveInterpretationString(AxialTree& workingstring,
				                const RulePtrMap& ruleset,
                                Turtle& t,
                                boost::python::object& pyturtle,
                                size_t maxdepth)
{


	TurtleInterpreter i (t, pyturtle,__context);
	return __gRecursiveInterpretationString<TurtleInterpreter>(workingstring,ruleset,i,maxdepth);
}

	struct TurtleStepInterpreter {
		TurtleStepInterpreter(PglTurtle& t, boost::python::object& pyt, LsysContext& c) : turtle(t), pyturtle(pyt), context(c), timer(c.get_animation_timestep()) {}

		PglTurtle& turtle;
    boost::python::object pyturtle;
		LsysContext& context;
		PGL(Sequencer) timer;

		inline bool earlyReturn() { return context.isEarlyReturnEnabled(); }

        inline AxialTree init(const AxialTree& workingstring)
        { turtle.start(); turtle.setNoId(); return context.startInterpretation(pyturtle, workingstring); }

        inline AxialTree finalize(const AxialTree& workingstring)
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
					LPY::plot(turtle.getScene());
					LPY::displayMessage("");
				}
			}
			else { turtle.reset(); }
		}

		inline void interpret(AxialTree::iterator m){
			 m->interpret(turtle);
			 timer.touch();
			 if (m->getClass() && m->getClass()->isPredefined()){
				LPY::plot(turtle.partialView());
			 }
			 LPY::displayMessage(m->str());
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
Lsystem::__recursiveStepInterpretation(AxialTree& workingstring,
				                const RulePtrMap& ruleset,
                                PglTurtle& t,
                                boost::python::object& pyturtle,
                                size_t maxdepth)
{



	TurtleStepInterpreter i(t,pyturtle,__context);
	__gRecursiveInterpretation<TurtleStepInterpreter>(workingstring,ruleset,i,maxdepth);
}


/*
void
Lsystem::__recursiveInterpretation(AxialTree& workingstring,
				                const RulePtrMap& ruleset,
                                Turtle& t,
                                size_t maxdepth, bool withid)
{
  ContextMaintainer c(&__context);
  if( workingstring.empty()) return ;
  AxialTree::iterator _itn = workingstring.begin();
  AxialTree::const_iterator _it = workingstring.begin();
  AxialTree::const_iterator _it3 = _it;
  AxialTree::const_iterator _endit = workingstring.end();
  size_t dist = 0;
  if(withid){
      t.start();
      t.setId(0);
  }
  while ( _it != _endit ) {
      if ( _it->isCut() ){
	  _it3 = _it;
          _it = workingstring.endBracket(_it3);
          _itn += distance(_it3,_it);
      }
      else{
          AxialTree ltargetstring;
          bool match = false;
		  const RulePtrSet& mruleset = ruleset[_it->getClassId()];
          for(RulePtrSet::const_iterator _it2 = mruleset.begin();
              _it2 != mruleset.end(); _it2++){
				  ArgList args;
                  if((*_it2)->match(workingstring,_it,ltargetstring,_it3,args)){
                      match = (*_it2)->applyTo(ltargetstring,args);
					  if (match) {
						dist = distance(_it,_it3);
						_it = _it3;
						_itn += dist;
						break;
					  }
                  }
          }
          if (match){
              if(maxdepth > 1) __recursiveInterpretation(ltargetstring,ruleset,t,maxdepth-1,false);
              else {
                 for(AxialTree::iterator _itl = ltargetstring.begin();
					 _itl != ltargetstring.end(); ++_itl){
					 _itl->interpret(t);
                 }
              }
              if(withid)t.incId(dist);
          }
          else {
			  ParamModule& m = *_itn; // const_cast<ParamModule&>(*_it);
			  m.interpret(t);
			  ++_it; ++_itn;
              if(withid)t.incId();
          }
      }
  }
  if(withid){
      t.stop();
      if (!t.emptyStack()){
        printf("Turtle stack size : %i\n",t.getStack().size());
	    LsysError("Ill-formed string in interpretation: unmatched brackets");
      }
  }
}

*/

AxialTree
Lsystem::derive(  const AxialTree& wstring,
                  size_t starting_iter ,
                  size_t nb_iter ,
                  bool previouslyinterpreted ){
  ACQUIRE_RESSOURCE
  enableEarlyReturn(false);
  if ( (rules_.empty() || wstring.empty()) && __context.return_if_no_matching )return wstring;
  ContextMaintainer c(&__context);
  AxialTree res = __derive(starting_iter,nb_iter,wstring,previouslyinterpreted);
  enableEarlyReturn(false);
  return res;
  RELEASE_RESSOURCE
}




AxialTree
Lsystem::__derive( size_t starting_iter ,
                    size_t nb_iter ,
                    const AxialTree& wstring,
                    bool previouslyinterpreted){
  __context.frameDisplay(true);
  AxialTree workstring = wstring;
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
      const auto before = [&](AxialTree& source, size_t index) {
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
      const auto after = [&](AxialTree& source, size_t index) {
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

AxialTree
Lsystem::decompose( const AxialTree& workstring  )
{
  ACQUIRE_RESSOURCE
  enableEarlyReturn(false);
  ContextMaintainer c(&__context);
  AxialTree res = __decompose(workstring);
  enableEarlyReturn(false);
  return res;
  RELEASE_RESSOURCE

}

AxialTree
Lsystem::__decompose( const AxialTree& wstring){
    const auto group = __context.getGroup();
    if (!wstring.empty() && !empty() && group > nbGroups()) LsysWarning("Group not valid.");
    return decomposeString(wstring, group);
}

void
Lsystem::__apply_pre_process(AxialTree& workstring, bool starteach)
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
	    workstring = extract<AxialTree>(result)();
}

ScenePtr
Lsystem::__apply_post_process(AxialTree& workstring, bool endeach)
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
            workstring = extract<AxialTree>(result[0])();
        }
		if (result[1] == object()) rep = ScenePtr();
		else rep = extract<ScenePtr>(result[1])();
	}
	else if (result != object()){
		extract<ScenePtr> scextract(result);
		if(scextract.check())rep = scextract();
		else {
			workstring = extract<AxialTree>(result)();
			rep = ScenePtr();
		}
	}
	return rep;
}


void
Lsystem::plot( AxialTree& workstring, bool checkLastComputedScene ){
    ACQUIRE_RESSOURCE
    __plot(workstring,checkLastComputedScene);
    RELEASE_RESSOURCE
}

void
Lsystem::turtle_interpretation( AxialTree& workstring, PGL::Turtle& t )
{
  ACQUIRE_RESSOURCE
  __turtle_interpretation(workstring,t);
  RELEASE_RESSOURCE
}

ScenePtr Lsystem::sceneInterpretation( AxialTree& workstring )
{
  ACQUIRE_RESSOURCE
  __turtle_interpretation(workstring,__context.turtle,__context.pyturtle());
  return __context.turtle.getScene();
  RELEASE_RESSOURCE
}

void Lsystem::stepInterpretation(AxialTree& wstring)
{
  ACQUIRE_RESSOURCE
  if ( wstring.empty() )return;
  bool homHasQuery = false;
  RulePtrMap interpretation = __getRules(eInterpretation,__currentGroup,eForward,&homHasQuery);
  __recursiveStepInterpretation(wstring,interpretation,__context.turtle,__context.pyturtle(),interpretationDepth_);
  RELEASE_RESSOURCE
}


AxialTree
Lsystem::interpret(AxialTree& wstring){
  ACQUIRE_RESSOURCE
  return __homomorphism(wstring);
  RELEASE_RESSOURCE
}

/*
AxialTree
Lsystem::__homomorphism(AxialTree& wstring){
  if ( wstring.empty() || rules_.empty() ||
       ( __group(0).interpretation.empty() &&
        (__group(__currentGroup).interpretation.empty()||
         rules_.size() < __currentGroup)))return wstring;
  AxialTree workstring;
  bool homHasQuery = false;
  RulePtrMap interpretation = __getRules(eInterpretation,__currentGroup,eForward,&homHasQuery);
  if (!interpretation.empty()){
      bool decmatching;
      workstring = __recursiveSteps(wstring,interpretation,interpretationDepth_, decmatching);
  }
  return workstring;
}
*/
AxialTree Lsystem::__homomorphism(AxialTree& wstring){
    PGL::Turtle& t = __context.turtle;
    boost::python::object pyturtle = __context.pyturtle();
    if (pyturtle == boost::python::object()) pyturtle = boost::python::object(boost::cref(t));
    if ( wstring.empty() )return wstring;
    bool homHasQuery = false;
    RulePtrMap interpretation = __getRules(eInterpretation,__currentGroup,eForward,&homHasQuery);
    if (!interpretation.empty()){
       return __recursiveInterpretationString(wstring,interpretation,t,pyturtle,interpretationDepth_);
    }
    else {
        t.start();
        t.setNoId();
        AxialTree resultstring = __context.startInterpretation(pyturtle, wstring);
        for(AxialTree::iterator _itl = resultstring.begin(); _itl != resultstring.end(); ++_itl)
            _itl->interpret(t);

        t.setId(0);
          LPY::turtle_do_interpretation(wstring,t);
        resultstring += wstring;

        t.setNoId();
        AxialTree finalizeturtle = __context.endInterpretation(pyturtle, wstring);
        resultstring += finalizeturtle;
        for(AxialTree::iterator _itl = finalizeturtle.begin(); _itl != finalizeturtle.end(); ++_itl)
            _itl->interpret(t);

        return resultstring;
    }
}

void
Lsystem::__turtle_interpretation(AxialTree& wstring, PGL::Turtle& t, boost::python::object pyturtle){
    if (pyturtle == boost::python::object()) pyturtle = boost::python::object(boost::cref(t));
    if ( wstring.empty() )return;
    bool homHasQuery = false;
    RulePtrMap interpretation = __getRules(eInterpretation,__currentGroup,eForward,&homHasQuery);
    if (!interpretation.empty()){
      __recursiveInterpretation(wstring,interpretation,t,pyturtle,interpretationDepth_);
    }
    else {
        t.start();
        t.setNoId();
        AxialTree initturtle = __context.startInterpretation(pyturtle, wstring);
        for(AxialTree::iterator _itl = initturtle.begin(); _itl != initturtle.end(); ++_itl)
            _itl->interpret(t);

        t.setId(0);
        LPY::turtle_do_interpretation(wstring,t);

        t.setNoId();
        AxialTree finalizeturtle = __context.endInterpretation(pyturtle, wstring);
        for(AxialTree::iterator _itl = finalizeturtle.begin(); _itl != finalizeturtle.end(); ++_itl)
            _itl->interpret(t);
    }
}

void
Lsystem::__plot( AxialTree& workstring, bool checkLastComputedScene){
	ScenePtr result;
	if (checkLastComputedScene) {
		result = __lastcomputedscene;
	}
	if (is_null_ptr(result)) {
		__turtle_interpretation(workstring,__context.turtle,__context.pyturtle());
		result = __context.turtle.getScene();
	}
    LPY::plot(result);
	__context.postDraw();
}

// #include <plantgl/gui/viewer/pglapplication.h>

AxialTree
Lsystem::animate(const AxialTree& workstring,double dt,size_t beg,size_t nb_iter){
    ACQUIRE_RESSOURCE
    ContextMaintainer c(&__context);
    enableEarlyReturn(false);
    AxialTree tree = workstring;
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

#include <plantgl/math/util_math.h>

std::string conv_number(size_t num, size_t fill){
  std::stringstream ss;
  ss.fill('0');
  ss.width(fill);
  ss << num;
  return ss.str();
}

void
Lsystem::record(const std::string& prefix,
				const AxialTree& workstring,
				size_t beg, size_t nb_iter,
                const std::string& suffix){
    ACQUIRE_RESSOURCE
    enableEarlyReturn(false);
    AxialTree tree = workstring;
    ContextMaintainer c(&__context);
	__context.setAnimationEnabled(true);
    __plot(tree);
	int fill = (int)ceil(log10((float)beg+nb_iter+1));
	LPY::saveImage(prefix+conv_number(beg,fill)+"."+suffix,suffix);
    if (nb_iter > 0){
	  for (size_t i = beg+1; i <= beg+nb_iter; i++){
		tree = __derive(i-1,1,tree,true);
		if(__context.isFrameDisplayed()) {
			__plot(tree,true);
		}
		LPY::saveImage(prefix+conv_number(i,fill)+"."+suffix,suffix);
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
