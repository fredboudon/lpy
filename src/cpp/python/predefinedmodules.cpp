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


#include "module.h"
#include "../core/render/axialtree.h"

namespace lpy::python {
namespace {

class PythonTurtleArguments : public core::render::TurtleArguments {
public:
    explicit PythonTurtleArguments(ParamModule& module) : TurtleArguments(*module.getClass()), module_(module) {}

    std::size_t size() const override { return module_.size(); }
    real_t real(std::size_t index) const override { return module_._getReal(index); }
    int integer(std::size_t index) const override { return module_._getInt(index); }
    bool boolean(std::size_t index) const override { return module_._getBool(index); }
    std::string string(std::size_t index) const override { return module_._getString(index); }
    bool isNone(std::size_t index) const override { return module_.getAt(index) == boost::python::object(); }
    void setVector(const TOOLS(Vector3)& vector) override { module_._setValues(vector); }
    void setFrame(const TOOLS(Vector3)& position, const TOOLS(Vector3)& heading,
                  const TOOLS(Vector3)& up, const TOOLS(Vector3)& left) override {
        module_._setFrameValues(position, heading, up, left);
    }
    void warning(const std::string& message) const override { LsysWarning(message); }
    void error(const std::string& message) const override { LsysError(message); }

protected:
    bool readObject(std::size_t index, Object& value, bool checkOnly) const override {
        const auto& argument = module_.getAt(index);
        return std::visit([&](auto& result) {
            const boost::python::extract<std::decay_t<decltype(result)>> extract(argument);
            if (checkOnly) return extract.check();
            result = extract();
            return true;
        }, value);
    }

private:
    ParamModule& module_;
};

} // namespace

const core::render::TurtleAdapter pythonTurtleAdapter{
    [](core::ParamModule& stored, PGL::Turtle& turtle) {
        ParamModule module(stored);
        module.interpret(turtle);
        stored = module;
    }
};

void interpretTreeModule(core::ParamModule& module, PGL::Turtle& turtle)
{
    core::render::TreeInterpreter(turtle, pythonTurtleAdapter, LsysError).interpret(module);
}

void initializeModuleClasses()
{
    core::render::initializeModuleClasses();
    core::ModuleClassTable::get().setWarningHandler(static_cast<void (*)(const std::string&)>(&LsysWarning));
}

void clearModuleClasses() { core::render::clearModuleClasses(); }

void interpretModule(const core::ModuleClass&, ParamModule& module, PGL::Turtle& turtle)
{
    PythonTurtleArguments arguments(module);
    core::render::interpretModule(arguments, turtle);
}

} // namespace lpy::python
