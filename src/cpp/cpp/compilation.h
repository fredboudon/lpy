// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/lpy_config.h"
#include "../core/runtimeparameters.h"
#include <memory>
#include <string>

namespace lpy::cpp {

class Lsystem;

// Compile once, then load independent models on the constructing thread.
// Only compile(), cancel() and checks against a candidate can run on a worker.
class LPY_CPP_API Compilation {
public:
    Compilation(std::string source, std::string filename);
    ~Compilation();

    void compile();
    void cancel() noexcept;
    std::unique_ptr<Lsystem> load();
    std::unique_ptr<Lsystem> load(const core::RuntimeParameterValues& overrides);

    bool canTrackDependencies() const;
    // The no-argument overload takes a fresh snapshot on the model thread.
    bool isCurrent() const;
    bool isCurrent(const Compilation& candidate) const;

private:
    friend class Lsystem;
    void compile(bool trackDependencies);
    void install(Lsystem& system, bool keepLibrary, const core::RuntimeParameterValues& overrides = {});

    struct State;
    std::unique_ptr<State> state_;
};

} // namespace lpy::cpp
