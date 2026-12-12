#include <lpy/cpp/lsystem.h>
#include <lpy/core/model_loader.h>
#include <lpy/core/render/text.h>

#include <cstdlib>
#include <iostream>

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::cerr << "Usage: lpy_example MODEL\n";
        return EXIT_FAILURE;
    }
    lpy::core::ModelLoaderRegistry<> loaders;
    loaders.registerBackend<lpy::cpp::Lsystem>();
    loaders.registerUnavailable("python", {".lpy"});
    const auto model = loaders.load(argv[1]);
    auto& system = dynamic_cast<lpy::cpp::Lsystem&>(*model);

    const auto result = lpy::core::render::formatTree(system.derive());
    std::cout << result << '\n';
    return result == "Result(42)" ? EXIT_SUCCESS : EXIT_FAILURE;
}
