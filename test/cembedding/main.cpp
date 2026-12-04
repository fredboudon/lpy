#include <lpy/lsystem.h>
#include <lpy/lpyrun.h>
#include <cstdlib>
#include <exception>
#include <iostream>

LPY_USING_NAMESPACE

int main(int argc, char* argv[])
{
    if (argc != 2) {
        std::cerr << "Usage: embeddedlpy FILE.lpy\n";
        return EXIT_FAILURE;
    }

    try {
        Lpy_Initialize();
        Lsystem system(argv[1]);
        std::cout << "'" << system.derive().str() << "'\n";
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
