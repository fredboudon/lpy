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

class TurtleArgumentAdapter : public core::render::TurtleArguments {
public:
    explicit TurtleArgumentAdapter(ParamModule& module) : TurtleArguments(*module.getClass()), module_(module) {}

    std::size_t size() const override { return module_.size(); }
    bool isNone(std::size_t index) const override { return module_.getAt(index) == boost::python::object(); }
    // Retain the Python module's virtual write hooks for existing extensions.
    void setVector(const TOOLS(Vector3)& vector) override { module_._setValues(vector); }
    void setFrame(const TOOLS(Vector3)& position, const TOOLS(Vector3)& heading,
                  const TOOLS(Vector3)& up, const TOOLS(Vector3)& left) override {
        module_._setFrameValues(position, heading, up, left);
    }
    void warning(const std::string& message) const override { LsysWarning(message); }
    void error(const std::string& message) const override { LsysError(message); }

protected:
    void appendQueryVector(const TOOLS(Vector3)& vector) override { module_.append(boost::python::object(vector)); }

    bool tryWriteQueryVector(std::size_t index, const TOOLS(Vector3)& vector) override {
        auto& argument = module_.getAt(index);
        if (boost::python::extract<float>(argument).check()) return false;
        const auto count = boost::python::len(argument);
        for (std::size_t i = 0; i < 3 && i < count; ++i)
            argument.attr("__setitem__")(i, vector[i]);
        return true;
    }

    void writeQueryScalar(std::size_t index, real_t value) override {
        module_.setAt(index, boost::python::object(value));
    }

    void replaceQueryVector(std::size_t index, const TOOLS(Vector3)& vector) override {
        module_.setAt(index, boost::python::object(vector));
    }

    bool readObject(std::size_t index, Object& value, bool checkOnly) const override {
        const auto& argument = std::as_const(module_).getAt(index);
        return std::visit([&](auto& result) {
            using T = std::decay_t<decltype(result)>;
            if constexpr (std::is_same_v<T, std::string>) {
                const boost::python::extract<const char*> extract(argument);
                if (!extract.check()) return false;
                if (!checkOnly) {
                    const auto* text = extract();
                    result = text ? text : "";
                }
            } else {
                const boost::python::extract<T> extract(argument);
                if (checkOnly) return extract.check();
                if constexpr (std::is_arithmetic_v<T> || std::is_same_v<T, TOOLS(Vector2)> ||
                              std::is_same_v<T, TOOLS(Vector3)>) {
                    if (!extract.check()) return false;
                }
                result = extract();
            }
            return true;
        }, value);
    }

private:
    ParamModule& module_;
};

} // namespace

const core::render::TurtleAdapter pythonTurtleAdapter =
    core::render::TurtleAdapter::fromArguments<TurtleArgumentAdapter, ParamModule>();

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
    TurtleArgumentAdapter arguments(module);
    core::render::interpretModule(arguments, turtle);
}

void ParamModule::_setValues(real_t x, real_t y, real_t z)
{
    TurtleArgumentAdapter arguments(*this);
    arguments.TurtleArguments::setVector(TOOLS(Vector3)(x, y, z));
}

void ParamModule::_setFrameValues(const TOOLS(Vector3)& position, const TOOLS(Vector3)& heading,
                                  const TOOLS(Vector3)& up, const TOOLS(Vector3)& left)
{
    TurtleArgumentAdapter arguments(*this);
    arguments.TurtleArguments::setFrame(position, heading, up, left);
}

} // namespace lpy::python

namespace lpy::core {

const render::TurtleAdapter* const ArgumentPresentation<python::ModuleParameterList<boost::python::object>>::turtle =
    &python::pythonTurtleAdapter;

} // namespace lpy::core
