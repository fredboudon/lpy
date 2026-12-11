#include <lpy/cpp/lsystem.h>
#include <lpy/core/render/text.h>

#include <cstdlib>
#include <iostream>

int main()
{
    lpy::cpp::Lsystem system;
    system.setCode(R"lcpp(module Seed(int value), Result(int value)
Axiom: Seed(41)
production:
Seed(value) --> Result(value + 1)
)lcpp");

    const auto result = lpy::core::render::formatTree(system.derive());
    std::cout << result << '\n';
    return result == "Result(42)" ? EXIT_SUCCESS : EXIT_FAILURE;
}
