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

#ifndef __PGL_LSYSTEM_H__
#define __PGL_LSYSTEM_H__

#include "lsysrule.h"
#include "../core/ruleexecution.h"
#include "lsyscontext.h"
#include <QtCore/QMutex>

namespace lpy::python {


#define MULTI_THREADED_LSYSTEM


/*---------------------------------------------------------------------------*/

class LPY_PYTHON_API Lsystem : public core::RuleExecution<LsysRule> {
  using Base = core::RuleExecution<LsysRule>;
public:
  /** Constructor and Destructor */
  Lsystem();
  Lsystem(const std::string& filename);
  Lsystem(const std::string& filename, const boost::python::dict& parameters);
  ~Lsystem() override;

  /** clear */
  void clear();

  /** print */
  std::string str() const ;
  inline const char * c_str() const { return str().c_str(); }
  std::string code() ;

  /** compile */
  bool isCompiled();
  void compile();

  /** Filename */
  void setFilename(const std::string& filename) override;
  std::string getFilename() const override;

  /** build from file/string */
  void read(const std::string& filename) { read(filename, boost::python::dict()); }
  void read(const std::string& filename, const boost::python::dict& parameters);
  void setCode(const std::string& source) { set(source); }

  void set( const std::string& rules ,
		    std::string * pycode = NULL,
			const boost::python::dict& parameters = boost::python::dict());

  /** set rules */
  void addRule( const LsysRule& rule, int type, size_t group );

  inline void addRule( const std::string& rule, int type, size_t group)
  { addRule(rule, type, group,  core::ConsiderFilterPtr()); }
  void addRule( const std::string& rule, int type, size_t group, const core::ConsiderFilterPtr filter);

  inline void addProductionRule( const std::string& rule, size_t group)
  { addProductionRule( rule, group, core::ConsiderFilterPtr() ); }
  void addProductionRule( const std::string& rule, size_t group, const core::ConsiderFilterPtr filter);

  inline void addDecompositionRule( const std::string& rule, size_t group )
  {  addDecompositionRule( rule, group, core::ConsiderFilterPtr() ); }
  void addDecompositionRule( const std::string& rule, size_t group, const core::ConsiderFilterPtr filter);

  inline void addInterpretationRule( const std::string& rule, size_t group )
  { addInterpretationRule( rule, group, core::ConsiderFilterPtr() ); }
  void addInterpretationRule( const std::string& rule, size_t group, const core::ConsiderFilterPtr filter);

  /** Axiom setter with resource locking. */
  void setAxiom(const core::AxialTree& axiom);

  core::AxialTree applyInterpretationRules(const core::AxialTree& source) const;
  void applyTurtleQueries(core::AxialTree& commands) const;
  PGL(ScenePtr) renderScene(const core::AxialTree& commands) const;

  /** Plot and interpret */
  void plot(core::AxialTree& workstring, bool checkLastComputedScene = false);
  void plot(const core::AxialTree& workstring, bool checkLastComputedScene = false);

  inline void turtle_interpretation( core::AxialTree& workstring)
  { turtle_interpretation(workstring,__context.envturtle); }
  void turtle_interpretation( core::AxialTree& workstring, PGL::Turtle& t );
  PGL(ScenePtr) sceneInterpretation(core::AxialTree& workstring);
  PGL(ScenePtr) sceneInterpretation(const core::AxialTree& workstring);

  core::AxialTree interpret(core::AxialTree& workstring);
  core::AxialTree interpret(const core::AxialTree& workstring)
  { auto working = workstring; return interpret(working); }

  // interpret the string and plot it module by module
  void stepInterpretation(core::AxialTree& workstring);

  /** derive */
  inline core::AxialTree derive( )
  { return derive(axiom_, 0,derivationLength_); }
  inline core::AxialTree derive( size_t nb_iter )
  { return derive(axiom_, 0, nb_iter); }

  inline core::AxialTree derive( const core::AxialTree& workstring )
  { return derive(workstring, 0,derivationLength_); }

  inline core::AxialTree derive( const core::AxialTree& workstring, size_t nb_iter )
  { return derive(workstring, 0,nb_iter ); }

  core::AxialTree derive( const core::AxialTree& workstring,
                     size_t starting_iter ,
                     size_t nb_iter ,
                     bool previouslyinterpreted);
  core::AxialTree derive(const core::AxialTree& source, std::size_t startingIteration, std::size_t iterations)
  { return derive(source, startingIteration, iterations, false); }

  core::AxialTree partial_derivation(const core::AxialTree& source, std::size_t offset, std::size_t length) const;
  core::AxialTree partial_derivation(core::AxialTree& workingstring,
                                 size_t beg,
                                 size_t size);

  core::AxialTree decompose(const core::AxialTree& source);
  core::AxialTree decompose(const core::AxialTree& source) const;

  /** Animation */
  inline core::AxialTree animate()
  { return animate(__context.get_animation_timestep(),0,derivationLength_); }
  inline core::AxialTree animate(double dt)
  { return animate(dt,0,derivationLength_); }
  inline core::AxialTree animate(double dt, size_t order)
  { return animate(dt,0,order); }
  inline core::AxialTree animate(double dt, size_t beg, size_t nb_iter)
  { return animate(axiom_,dt,beg,nb_iter); }
  core::AxialTree animate(const core::AxialTree& workstring, double, size_t beg, size_t nb_iter);

  /** Record */
  inline void record(const std::string& prefix, const std::string& suffix = "png")
  { record(prefix,axiom_,0,derivationLength_, suffix); }
  inline void record(const std::string& prefix, size_t nb_iter, const std::string& suffix = "png")
  { record(prefix,axiom_,0,nb_iter,suffix); }
  inline void record(const std::string& prefix, size_t beg, size_t nb_iter, const std::string& suffix = "png")
  { return record(prefix,axiom_,beg,nb_iter,suffix); }
  void record(const std::string& prefix, const core::AxialTree& workstring, size_t beg, size_t nb_iter, const std::string& suffix = "png");

  /** context */
  inline LsysContext * context() { return &__context; }
  inline const LsysContext * context() const { return &__context; }
  core::LsysContext& executionContext() { return __context; }
  const core::LsysContext& executionContext() const { return __context; }
  /** make current or disable the context of self */
  inline void makeCurrent() { return __context.makeCurrent(); }
  inline bool isCurrent() const { return __context.isCurrent(); }
  inline void done() { return __context.done(); }

  /** direction of iteration */
  inline eDirection getDirection() const { return __context.getDirection(); }

  /** early return */
  void enableEarlyReturn(bool val) ;
  bool isEarlyReturnEnabled() ;

  /* last computation result */
  size_t getLastIterationNb() { return __context.getIterationNb(); }
  PGL(ScenePtr) getLastComputedScene() { return lastComputedScene_.get(); }

   /** test if self is actually iterating */
   bool isRunning() const;
   /** force release of running state in case of violent ending **/
   void forceRelease();

   void addSubLsystem(const std::string& lfile);
   void addSubLsystem(const Lsystem& sublsystem);
   void importSubLsystem(const std::string& lfile);
   void importSubLsystem(const Lsystem& sublsystem);

   class LPY_PYTHON_API Debugger : public PGL_NAMESPACE_NAME::RefCountObject, public core::Debugger<LsysRule> {
       using DebugBase = core::Debugger<LsysRule>;

   public:
       ~Debugger() override;
       using DebugBase::insertLstringBreakPointAt;
       using DebugBase::removeLstringBreakPointAt;
       using DebugBase::hasLstringBreakPointAt;

       bool codeHasBreakPointAt(const LsysRule* rule) const override {
           return lineBreaksIn(rule->lineno, rule->getCodeLength());
       }
       void removeCodeBreakPointAt(uint32_t line) {
           if (!DebugBase::removeCodeBreakPointAt(line)) LsysError("Cannot remove code break point.");
       }
       void insertLstringBreakPointAt(core::AxialTree::const_iterator position)
       { DebugBase::insertLstringBreakPointAt(sourcePosition(position)); }
       void removeLstringBreakPointAt(core::AxialTree::const_iterator position) {
           if (!DebugBase::removeLstringBreakPointAt(sourcePosition(position))) LsysError("Cannot remove lstring break point.");
       }
       bool hasLstringBreakPointAt(core::AxialTree::const_iterator position) const
       { return DebugBase::hasLstringBreakPointAt(sourcePosition(position)); }
       using DebugBase::lstringHasBreakPointAt;
       bool lstringHasBreakPointAt(core::AxialTree::const_iterator position) const
       { return hasLstringBreakPointAt(position); }
   };
   typedef RCPtr<Debugger> DebuggerPtr;

   void setDebugger(DebuggerPtr debugger, boost::python::object owner = {});
   DebuggerPtr getDebugger() const { return DebuggerPtr(dynamic_cast<Debugger*>(Base::getDebugger().get())); }

   pgl_hash_map_string<std::string> get_rule_fonction_table() const;

protected:

  LsysRule& __addRule(const std::string& source, int type, size_t group, int lineno = -1,
                       const core::ConsiderFilterPtr filter = {}, const core::syntax::RuleNode* node = nullptr);

 void __clear();
 void __importPyFunctions();

 Lsystem(const Lsystem& lsys);
 Lsystem& operator=(const Lsystem& lsys);

 core::AxialTree __homomorphism(core::AxialTree& workstring);
 PGL(ScenePtr) __sceneInterpretation(core::AxialTree& source);
 void __plot(core::AxialTree& workstring, bool checkLastComputedScene =  false);
 void __turtle_interpretation(core::AxialTree& workstring, PGL::Turtle& t, boost::python::object pyturtle = boost::python::object());
 core::AxialTree __derive( size_t starting_iter ,
                      size_t nb_iter ,
                      const core::AxialTree& workstring,
                      bool previouslyinterpreted = false);

 core::AxialTree __decompose(const core::AxialTree& source);
 core::AxialTree __decompose(const core::AxialTree& source) const;

 void __recursiveStepInterpretation(core::AxialTree& workingstring,
				                const RulePtrMap& ruleset,
                                PGL::PglTurtle& turtle,
                                boost::python::object& pyturtle,
                                size_t maxdepth);

 core::AxialTree __interpretWithTurtle(core::AxialTree& source, PGL::Turtle& turtle, boost::python::object pyturtle,
                                bool collect);


 void __apply_pre_process(core::AxialTree& workstring, bool starteach = true);
 core::render::HookSceneResult __apply_post_process(core::AxialTree& workstring, bool endeach);

  mutable LocalContext __context;


  void prepareProductionQueries(core::AxialTree& source) override;
  bool parallelProductionEnabled() const override { return __context.multicoreProcessing(); }
  RewriteResult parallelProduction(core::AxialTree& source, const RulePtrMap& rules, eDirection direction) override;
  RuleAttempt recoverProductionError(Base::Debugger& debugger, Iterator first, Iterator last, core::AxialTree& output,
                                     const LsysRule& rule, const ArgList& captures, eDirection direction) override;

private:
    core::AxialTree deriveWithPythonHooks(const core::AxialTree& source, std::size_t start, std::size_t count,
                                        bool previouslyInterpreted, DerivationRun run);
    void writeRuleGroups(std::ostream& out, bool code) const;
    class SourceBuilder;
    void load(const std::string& source, const std::string& filename, std::string* pycode,
              const boost::python::dict& parameters);
    bool loadSource(const std::string& source, std::string* pycode, const boost::python::dict& parameters);
    LsysRule prepareRule(const std::string& source, int lineno, std::size_t id, std::size_t group,
                         char prefix, const core::syntax::RuleNode* node);
#ifdef MULTI_THREADED_LSYSTEM
  void acquire() const;
  void release() const;
  class LsysAcquirer {
    public:
      const Lsystem * __lsys;
      LsysAcquirer(const Lsystem * lsys) ;
      ~LsysAcquirer() ;
  };
  friend class LsysAcquirer;

  struct LsysRessource {
      LsysRessource();
      QMutex mutex;
  };
  std::unique_ptr<LsysRessource> __ressource;
#endif

};

/*---------------------------------------------------------------------------*/

} // namespace lpy::python

#endif
