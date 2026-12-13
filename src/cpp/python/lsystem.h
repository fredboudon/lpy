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
#include "../core/systemexecution.h"
#include "lsyscontext.h"

namespace lpy::python {


/*---------------------------------------------------------------------------*/

class LPY_PYTHON_API Lsystem : public core::SystemExecution<Lsystem, LsysRule, boost::python::tuple> {
  friend class core::SystemExecution<Lsystem, LsysRule, boost::python::tuple>;
  friend class core::render::FrameExecution<Lsystem>;
  friend class core::render::InterpretationExecution<Lsystem>;
  using Base = core::SystemExecution<Lsystem, LsysRule, boost::python::tuple>;
public:
    static constexpr std::string_view modelLanguage = "python";
    static constexpr const char* modelExtensions[] = {".lpy"};
    static std::unique_ptr<Lsystem> loadModelSource(std::string source, const std::string& filename);

  /** Constructor and Destructor */
  Lsystem();
  Lsystem(const std::string& filename);
  Lsystem(const std::string& filename, const boost::python::dict& parameters);
  ~Lsystem() override;

  std::shared_ptr<LsysContext> contextHandle() const { return __context; }
  void setCyclic(bool enabled) { __context->setCyclic(enabled); }

  /** print */
  std::string str() const ;
  std::string code() ;

  /** compile */
  bool isCompiled();
  void compile();

  /** Filename */
  void setFilename(const std::string& filename) override;
  std::string getFilename() const override;

  /** build from file/string */
  using Base::read;
  void read(const std::string& filename, const boost::python::dict& parameters);

  void set( const std::string& rules ,
		    std::string * pycode = NULL,
			const boost::python::dict& parameters = boost::python::dict());

  /** set rules */
  using Base::addRule;
  void addRule( const LsysRule& rule, int type, size_t group );
  void addRule(const LsysRule& rule, eRuleType type, std::size_t group) {
      addRule(rule, static_cast<int>(type), group);
  }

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

  inline void turtle_interpretation( core::AxialTree& workstring)
  { turtle_interpretation(workstring,__context->envturtle); }
  void turtle_interpretation( core::AxialTree& workstring, PGL::Turtle& t );
  // interpret the string and plot it module by module
  void stepInterpretation(core::AxialTree& workstring);

   // Legacy stop request. The executing operation releases its own guard.
   void forceRelease();

   void addSubLsystem(const std::string& lfile);
   using Base::addSubLsystem;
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

 void __importPyFunctions();

 Lsystem(const Lsystem& lsys);
 Lsystem& operator=(const Lsystem& lsys);

 void __turtle_interpretation(core::AxialTree& workstring, PGL::Turtle& t, boost::python::object pyturtle = boost::python::object());

  std::shared_ptr<LocalContext> __context = std::make_shared<LocalContext>();
  boost::python::object selfReference_;


  std::size_t requestedProductionThreadCount() const override;
  RuleAttempt recoverProductionError(Base::Debugger& debugger, Iterator first, Iterator last, core::AxialTree& output,
                                     const LsysRule& rule, const ArgList& captures, eDirection direction) override;

private:
    bool acceptsForeignProductionRule(const core::LsysRule& rule) const override;
    bool supportsParallelSource(const core::AxialTree& source) const override;
    void clearBackendState();
    core::ParamModule makeBackendModule(const std::string& name, const boost::python::tuple& values) const;
    PGL::PglTurtle& interpretationTurtle() const { return __context->turtle; }
    PGL::Turtle& productionQueryTurtle() const { return __context->envturtle; }
    LsysContext& backendContext() const { return *__context; }
    const core::render::TurtleAdapter& turtleFallbackAdapter() const { return pythonTurtleAdapter; }
    static core::render::TreeInterpreter::Error turtleErrorHandler() { return LsysError; }
    PrepareInterpretationArguments prepareInterpretationRuleArguments() const;
    PrepareInterpretationArguments prepareInterpretationRuleArguments(PGL::Turtle& turtle) const;
    PrepareInterpretationArguments prepareTurtleArgument(boost::python::object turtle) const;
    // Keep the caller's context for Python command-only and stepped interpretation.
    bool activateContextForDirectInterpretation() const { return false; }
    void validateRuleGroup(std::size_t group) const;
    void writeRuleGroups(std::ostream& out, bool code) const;
    class SourceBuilder;
    void reportModelReadError(const std::string& filename, const std::runtime_error& error) const;
    static void restoreModelAfterLoadError(const std::function<void()>& restore);
    void reloadModel(const std::string& input, const std::string& filename, std::string* pycode = nullptr,
                     const boost::python::dict& parameters = boost::python::dict());
    void loadInContext(const std::string& source, const std::string& filename, std::string* pycode,
                       const boost::python::dict& parameters);
    bool loadSource(const std::string& source, std::string* pycode, const boost::python::dict& parameters);
    LsysRule prepareRule(const std::string& source, int lineno, std::size_t id, std::size_t group,
                         char prefix, const core::syntax::RuleNode* node);

};

/*---------------------------------------------------------------------------*/

} // namespace lpy::python

#endif
