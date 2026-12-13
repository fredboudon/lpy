// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <memory>
#include <stdexcept>
#include <utility>

namespace lpy::core {

// The descriptor and the value's destructor may live in a loadable model.
// Aliasing shared_ptrs to individual fields keep both alive.
template<class Descriptor>
class ParameterRecord {
public:
    ParameterRecord() = default;
    ParameterRecord(const Descriptor& descriptor, std::shared_ptr<void> value,
                    std::shared_ptr<const void> library)
        : descriptor_(&descriptor), library_(std::move(library)),
          value_(own(std::move(value), library_)), external_(true) {}

    // Adopt a fresh allocation from a model without introducing another owner.
    static ParameterRecord adopt(const Descriptor& descriptor, void* value, std::shared_ptr<const void> library) {
        ParameterRecord result;
        result.descriptor_ = &descriptor;
        result.library_ = library;
        result.value_ = std::shared_ptr<void>(value, [destroy = descriptor.destroy, library = std::move(library)](void* p) {
            destroy(p);
        });
        return result;
    }

    explicit operator bool() const { return bool(value_); }
    const std::shared_ptr<const void>& library() const { return library_; }
    const Descriptor& descriptor() const { return *descriptor_; }
    const void* data() const { return value_.get(); }
    const std::shared_ptr<void>& owner() const { return value_; }

    void* writable() {
        if (external_ || !value_.unique()) {
            auto copy = descriptor().clone(data());
            value_ = own(std::move(copy), library_);
            external_ = false;
        }
        return value_.get();
    }

private:
    struct Owner {
        std::shared_ptr<const void> library;
        std::shared_ptr<void> value;
    };

    static std::shared_ptr<void> own(std::shared_ptr<void> value,
                                     const std::shared_ptr<const void>& library) {
        if (!value) throw std::invalid_argument("Empty parameter record");
        auto* address = value.get();
        return std::shared_ptr<void>(std::make_shared<Owner>(Owner{library, std::move(value)}), address);
    }

    const Descriptor* descriptor_ = nullptr;
    std::shared_ptr<const void> library_;
    std::shared_ptr<void> value_;
    bool external_ = false;
};

} // namespace lpy::core
