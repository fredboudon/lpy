// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <memory>
#include <mutex>
#include <utility>

namespace lpy::cpp::detail {

// Rules and contexts copied out of an installed model can run independently
// of its execution lock. Keep their source parameter values stable while
// such copies live. Building a model itself may freely copy its callbacks.
struct RuntimeParameterLeaseState {
    std::mutex mutex;
    bool published = false;
    std::size_t copies = 0;
};

class RuntimeParameterLease {
public:
    RuntimeParameterLease() = default;
    explicit RuntimeParameterLease(std::shared_ptr<RuntimeParameterLeaseState> state)
        : state_(std::move(state)) {}

    RuntimeParameterLease(const RuntimeParameterLease& other) : state_(other.state_) {
        if (state_) {
            std::lock_guard lock(state_->mutex);
            if (state_->published) {
                ++state_->copies;
                counted_ = true;
            }
        }
    }

    RuntimeParameterLease(RuntimeParameterLease&& other) noexcept
        : state_(std::move(other.state_)), counted_(std::exchange(other.counted_, false)) {}

    RuntimeParameterLease& operator=(RuntimeParameterLease other) noexcept {
        state_.swap(other.state_);
        std::swap(counted_, other.counted_);
        return *this;
    }

    ~RuntimeParameterLease() {
        if (counted_) {
            std::lock_guard lock(state_->mutex);
            --state_->copies;
        }
    }

    const std::shared_ptr<RuntimeParameterLeaseState>& state() const { return state_; }

private:
    std::shared_ptr<RuntimeParameterLeaseState> state_;
    bool counted_ = false;
};

} // namespace lpy::cpp::detail
