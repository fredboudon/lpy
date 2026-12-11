// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "detail/runtime.h"

namespace lpy::model::detail {
class HookTree {
public:
    HookTree(void* event, const HookTreeAccess& access) : event_(event), access_(access) {}
    std::size_t size() const { return access_.size(event_); }
    bool empty() const { return size() == 0; }

    LpyModule at(std::size_t index) const {
        CaptureView view;
        if (!access_.read(event_, index, &view)) throw std::out_of_range("Cannot read module in callback");
        return capturedModule(view);
    }
    LpyModule operator[](std::size_t index) const { return at(index); }
    void erase(std::size_t index) {
        if (!access_.erase(event_, index)) throw std::out_of_range("Cannot erase module in callback");
    }
    void replace(std::size_t index, const LpyModule& module) { write(index, true, module); }
    void insert(std::size_t index, const LpyModule& module) { write(index, false, module); }
    void append(const LpyModule& module) { insert(size(), module); }
    void append(std::string name, std::initializer_list<LpyArgument> args = {}) {
        append(lpy_make_module(std::move(name), args));
    }

private:
    struct Write {
        HookTree& tree;
        std::size_t index;
        bool replace;
        bool applied = false;
    };

    void write(std::size_t index, bool replace, const LpyModule& module) {
        Write operation{*this, index, replace};
        Producer producer{&operation, [](void* output, const char* name, std::size_t length,
                const ScalarView* args, std::size_t count, const void* original, const RecordView* record) noexcept {
            auto& op = *static_cast<Write*>(output);
            op.applied = op.tree.access_.write(op.tree.event_, op.index, op.replace, name, length,
                                               args, count, original, record);
        }};
        producer(module);
        if (!operation.applied) throw std::invalid_argument("Cannot write module in callback");
    }

    void* event_;
    const HookTreeAccess& access_;
};

class HookScene {
public:
    HookScene(void* scene, const HookSceneAccess& access) : scene_(scene), access_(access) {}
    explicit operator bool() const { return scene_ != nullptr; }
    std::size_t size() const { return scene_ ? access_.size(scene_) : 0; }
    bool empty() const { return size() == 0; }
    std::uint32_t shapeId(std::size_t index) const {
        std::uint32_t id;
        if (!scene_ || !access_.shapeId(scene_, index, &id)) throw std::out_of_range("No shape at index");
        return id;
    }
    void clear() const {
        if (!scene_) throw std::logic_error("Cannot edit a missing scene");
        access_.clear(scene_);
    }
    void erase(std::size_t index) const {
        if (!scene_ || !access_.erase(scene_, index)) throw std::out_of_range("No shape at index");
    }
    void append(const HookScene& source, std::size_t index) const {
        if (!scene_ || !source.scene_ || !access_.append(scene_, source.scene_, index))
            throw std::out_of_range("Cannot append shape from callback scene");
    }
    const void* nativeHandle() const { return scene_; }

private:
    void* scene_;
    const HookSceneAccess& access_;
};

struct DerivationEvent {
    std::size_t iteration;
    std::size_t size;
    HookTree tree;
    void* context;
    const HookAccess& access;

    HookScene scene() const { return {access.scene.get(context), access.scene}; }
    HookScene makeScene() const { return createScene(false); }
    HookScene renderScene() const { return createScene(true); }
    void replaceScene(const HookScene& scene) const {
        if (!scene || !access.scene.replace(context, scene.nativeHandle()))
            throw std::logic_error("Cannot replace the callback scene");
    }
    void clearScene() const {
        if (!access.scene.replace(context, nullptr))
            throw std::logic_error("Scene invalidation requires EndEach or End");
    }
    void useGroup(std::size_t group) const { access.setGroup(context, group); }
    void forward() const { access.setForward(context, true); }
    void backward() const { access.setForward(context, false); }
    void stop() const { access.stop(context); }
    void frameDisplay(bool enabled) const { access.frameDisplay(context, enabled); }
    void requestSelection(std::string_view message) const {
        access.requestSelection(context, message.data(), message.size());
    }

private:
    HookScene createScene(bool render) const {
        auto* scene = access.scene.create(context, render);
        if (!scene) throw std::logic_error("Scene creation requires EndEach or End");
        return {scene, access.scene};
    }
};
} // namespace lpy::model::detail

namespace lpy::model {

using detail::DerivationEvent;
using detail::HookScene;
using detail::HookTree;

} // namespace lpy::model
