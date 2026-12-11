#include <lpy/lsystem.h>
#include <lpy/axialtree.h>
#include <lpy/lpyrun.h>
#include "cpp/lsystem.h"
#include <cstdlib>
#include <exception>
#include <iostream>
#include <type_traits>

LPY_USING_NAMESPACE

static_assert(std::is_same_v<LPY::Lsystem, lpy::python::Lsystem>);

static_assert(std::is_same_v<lpy::core::AxialTree, lpy::python::AxialTree>);
static_assert(std::is_same_v<lpy::core::AxialTree::const_iterator, lpy::python::AxialTree::const_iterator>);

static_assert(std::is_same_v<decltype(std::declval<lpy::python::Lsystem&>().derive()), lpy::core::AxialTree>);

template<class System>
constexpr bool hasCommonHostAPI()
{
    using Tree = lpy::core::AxialTree;
    [[maybe_unused]] void (System::*read)(const std::string&) = &System::read;
    [[maybe_unused]] void (System::*setCode)(const std::string&) = &System::setCode;
    [[maybe_unused]] Tree (System::*derive)(const Tree&) = &System::derive;
    [[maybe_unused]] Tree (System::*resume)(const Tree&, std::size_t, std::size_t) = &System::derive;
    [[maybe_unused]] Tree (System::*decompose)(const Tree&) const = &System::decompose;
    [[maybe_unused]] Tree (System::*partial)(const Tree&, std::size_t, std::size_t) const = &System::partial_derivation;
    [[maybe_unused]] lpy::core::LsysContext& (System::*context)() = &System::executionContext;
    [[maybe_unused]] Tree (System::*rules)(const Tree&) const = &System::applyInterpretationRules;
    [[maybe_unused]] void (System::*queries)(Tree&) const = &System::applyTurtleQueries;
    [[maybe_unused]] PGL(ScenePtr) (System::*scene)(const Tree&) const = &System::renderScene;
    [[maybe_unused]] Tree (System::*animate)(const Tree&, double, std::size_t, std::size_t) = &System::animate;
    [[maybe_unused]] void (System::*record)(const std::string&, const Tree&, std::size_t, std::size_t,
                                            const std::string&) = &System::record;
    return true;
}

static_assert(hasCommonHostAPI<lpy::python::Lsystem>());
static_assert(hasCommonHostAPI<lpy::cpp::Lsystem>());

int main(int argc, char* argv[])
{
    if (argc != 2) {
        std::cerr << "Usage: embeddedlpy FILE.lpy\n";
        return EXIT_FAILURE;
    }

    try {
        Lpy_Initialize();
        Lsystem system(argv[1]);
        LPY::AxialTree result = system.derive();
        std::cout << "'" << result.str() << "'\n";
    } catch (const boost::python::error_already_set&) {
        PyErr_Print();
        Lpy_Finalize();
        return EXIT_FAILURE;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        Lpy_Finalize();
        return EXIT_FAILURE;
    }
    Lpy_Finalize();
    return EXIT_SUCCESS;
}
