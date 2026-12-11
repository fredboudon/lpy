// SPDX-License-Identifier: GPL-2.0-or-later
#include "parallelproduction.h"
#include <exception>
#include <future>
#include <vector>

namespace lpy::core {

void runProductionTasks(std::size_t count, const std::function<void(std::size_t)>& task)
{
    if (count == 0) return;
    std::vector<std::future<void>> workers;
    workers.reserve(count - 1);
    for (std::size_t index = 0; index + 1 < count; ++index)
        workers.push_back(std::async(std::launch::async, [&task, index] { task(index); }));
    std::exception_ptr callerError;
    try {
        task(count - 1);
    } catch (...) {
        callerError = std::current_exception();
    }
    for (auto& worker : workers) worker.get();
    if (callerError) std::rethrow_exception(callerError);
}

} // namespace lpy::core
